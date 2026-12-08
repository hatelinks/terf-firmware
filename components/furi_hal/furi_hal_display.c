/**
 * @file furi_hal_display.c
 * Display HAL — board-driven configuration via boards/board.h
 *
 * Two kinds of frames reach the panel:
 *  - compatibility frames: 128x64 mono, aspect-fit scaled and centered;
 *  - native frames: 320x170 RGB565 drawn by the color canvas.
 *
 * Both go through one flush task. A commit hands the frame over and returns,
 * so the GUI thread renders the next frame while this one is on the wire.
 * Only the changed area is sent.
 */

#include "furi_hal_display.h"
#include "furi_hal_display_mono.h"
#include "furi_hal_light.h"
#include "furi_hal_resources.h"
#include "furi_hal_spi_bus.h"
#include "boards/board.h"

#include <stdatomic.h>
#include <string.h>
#include <esp_log.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_lcd_panel_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <nvs.h>
#include <perf_probe.h>

static const char* TAG = "HalDisplay";

/* Display dimensions from board config */
#define LCD_H_RES BOARD_LCD_H_RES
#define LCD_V_RES BOARD_LCD_V_RES

/* Flipper framebuffer dimensions */
#define FB_WIDTH  DISPLAY_MONO_WIDTH
#define FB_HEIGHT DISPLAY_MONO_HEIGHT

/* Always-on left/right inset (in physical LCD pixels) kept as plain background
 * color so the UI never sits flush against the screen's left/right edges. A
 * board may override this in its board.h; otherwise this default applies
 * everywhere. Set to 0 to disable. */
#ifndef BOARD_LCD_SIDE_MARGIN
#define BOARD_LCD_SIDE_MARGIN 4
#endif
#define DISPLAY_SIDE_MARGIN BOARD_LCD_SIDE_MARGIN

/* Horizontal resolution actually available to the UI after reserving the
 * left/right margins. The aspect-fit below scales into this, then the result
 * is centered across the full LCD resolution — so the leftover on each side
 * is always >= the margin and is painted with the background color. */
#define USABLE_H_RES (LCD_H_RES - 2 * DISPLAY_SIDE_MARGIN)

/* Scale the 128x64 framebuffer to the largest centered size that keeps aspect ratio. */
#if (USABLE_H_RES * FB_HEIGHT) <= (LCD_V_RES * FB_WIDTH)
#define SCALED_WIDTH  USABLE_H_RES
#define SCALED_HEIGHT ((USABLE_H_RES * FB_HEIGHT) / FB_WIDTH)
#else
#define SCALED_HEIGHT LCD_V_RES
#define SCALED_WIDTH  ((LCD_V_RES * FB_WIDTH) / FB_HEIGHT)
#endif

/* Centering margins */
#define MARGIN_X ((LCD_H_RES - SCALED_WIDTH) / 2)
#define MARGIN_Y ((LCD_V_RES - SCALED_HEIGHT) / 2)

/* Colors from board config — both are set at runtime so the user can pick
 * UI Background (fg_color, the field that fills "unset" mono pixels) and
 * UI Foreground (bg_color, what fills "set" pixels = drawn UI elements). */
static uint16_t fg_color;
static uint16_t bg_color;

/* Background gradient. The LUT spans the FULL panel height, not just the
 * scaled canvas, so the centering margins continue the same ramp instead
 * of showing a flat band at top and bottom. Rebuilt only when the setting
 * changes, so rendering costs one array read per row. */
#define GRAD_LUT_SIZE ((LCD_H_RES) > (LCD_V_RES) ? (LCD_H_RES) : (LCD_V_RES))
/* RGB565 gives red/blue only 32 levels, so a ramp across ~156 rows lands on
 * the same packed value for several rows in a row and the steps read as hard
 * lines. Each ramp position therefore stores 4 ordered-dither variants; the
 * render picks one by pixel coordinate, which scatters each step boundary
 * across neighbouring pixels and reads as a smooth blend. Costs one extra
 * index in the inner loop and 2.5 KB of table. */
#define GRAD_DITHER 4
static uint16_t grad_lut[GRAD_LUT_SIZE][GRAD_DITHER];
static bool grad_enabled = false;
/* false = ramp runs down the panel (indexed by y), true = across it (by x). */
static bool grad_horizontal = false;

/* SPI configuration from board config */
#define LCD_SPI_HOST   BOARD_LCD_SPI_HOST
#define LCD_SPI_FREQ   BOARD_LCD_SPI_FREQ_HZ
#define LCD_CMD_BITS   BOARD_LCD_CMD_BITS
#define LCD_PARAM_BITS BOARD_LCD_PARAM_BITS

/* The fast bus speed is an overclock for the ST7789, so it is opt-in: the
 * user enables it from the quick settings and it is stored in NVS. */
#define LCD_SPI_FREQ_FAST (80 * 1000 * 1000)
#define LCD_NVS_NAMESPACE "furi_display"
#define LCD_NVS_KEY_FAST  "spi_fast"

/* Frames are sent as stripes through two small internal DMA buffers. While
 * one stripe is on the wire the next one is prepared in the other buffer, so
 * the bus never idles and the frame buffers themselves can live in PSRAM. */
#define STRIPE_PIXELS (LCD_H_RES * 16)
#define STRIPE_BYTES  (STRIPE_PIXELS * sizeof(uint16_t))

#define FLUSH_TASK_STACK    4096
#define FLUSH_TASK_PRIORITY 17

typedef enum {
    DisplayFrameNone,
    DisplayFrameMono,
    DisplayFrameNative,
} DisplayFrameType;

typedef struct {
    DisplayFrameType type;
    uint8_t mono[DISPLAY_MONO_SIZE];
    const uint16_t* native;
    bool native_full;
    FuriHalDisplaySpan spans[LCD_V_RES];
} DisplayJob;

typedef void (*DisplayFillCallback)(
    uint16_t* dst,
    size_t x,
    size_t y,
    size_t width,
    size_t rows,
    const void* context);

static esp_lcd_panel_io_handle_t io_handle = NULL;
static esp_lcd_panel_handle_t panel_handle = NULL;
static uint32_t spi_freq_hz = LCD_SPI_FREQ;

static uint16_t* stripe_buf[2] = {NULL, NULL};
static uint8_t stripe_next = 0;

static uint8_t x_scale_lut[SCALED_WIDTH];
static uint8_t y_scale_lut[SCALED_HEIGHT];

/* Free while no frame is being flushed. A commit takes it, the flush task
 * returns it, so a new frame can be handed over only after the previous one
 * is completely on the panel. */
static SemaphoreHandle_t frame_slot = NULL;
static TaskHandle_t flush_task = NULL;
static DisplayJob job;

/* What the panel shows now: frame type and, for mono frames, the content. */
static DisplayFrameType shown_type = DisplayFrameNone;
static uint8_t mono_shown[DISPLAY_MONO_SIZE];
static atomic_bool full_dirty = true;

/* Native frame buffers, allocated on first use. The canvas draws into one
 * while the other is being sent. */
static uint16_t* native_buf[2] = {NULL, NULL};
static uint8_t native_draw = 0;

/* Wait until every queued color transfer of the panel has finished. */
static void display_wait_transfers(void) {
    if(io_handle) esp_lcd_panel_io_tx_param(io_handle, -1, NULL, 0);
}

/* Send a rectangle as stripes. The callback fills each stripe; it runs while
 * the previous stripe is still being transferred by DMA.
 *
 * The buffer handed to the callback is always free: the draw call issued
 * after its last use waits for older transfers before sending its commands. */
static bool display_send_rect(
    size_t x,
    size_t y,
    size_t width,
    size_t height,
    DisplayFillCallback fill,
    const void* context) {
    if(!width || !height) return true;

    size_t rows_max = STRIPE_PIXELS / width;
    for(size_t row = 0; row < height; row += rows_max) {
        size_t rows = height - row;
        if(rows > rows_max) rows = rows_max;

        uint16_t* buf = stripe_buf[stripe_next];
        stripe_next ^= 1;
        fill(buf, x, y + row, width, rows, context);

        /* The bus lock is taken per stripe so SD and radio traffic can slip
         * in between stripes instead of waiting for a whole frame. */
        furi_hal_spi_bus_lock();
        esp_err_t err = esp_lcd_panel_draw_bitmap(
            panel_handle, x, y + row, x + width, y + row + rows, buf);
        furi_hal_spi_bus_unlock();

        if(err != ESP_OK) {
            ESP_LOGW(TAG, "LCD transfer failed: %s", esp_err_to_name(err));
            return false;
        }
    }
    return true;
}

static void furi_hal_display_init_scale_lut(void) {
    for(size_t x = 0; x < SCALED_WIDTH; x++) {
        x_scale_lut[x] = (x * FB_WIDTH) / SCALED_WIDTH;
    }

    for(size_t y = 0; y < SCALED_HEIGHT; y++) {
        y_scale_lut[y] = (y * FB_HEIGHT) / SCALED_HEIGHT;
    }
}

/* RGB888 -> RGB565 with the ESP32-S3 SPI byte swap. Mirrors
 * ui_color_pack_swap() in components/notification/notification.c. */
static inline uint16_t display_pack_swap(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t v = ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    return ((v & 0xFF) << 8) | (v >> 8);
}

/* Background color for one panel row: the gradient when enabled, else the
 * flat UI Background. */
/* phase = the pixel coordinate along the axis the ramp does NOT run on. */
static inline uint16_t display_row_color(size_t panel_y, size_t phase) {
    if(!grad_enabled || grad_horizontal) return fg_color;
    if(panel_y >= LCD_V_RES) panel_y = LCD_V_RES - 1;
    return grad_lut[panel_y][phase & (GRAD_DITHER - 1)];
}

/* Column colour for the horizontal ramp. */
static inline uint16_t display_col_color(size_t panel_x, size_t phase) {
    if(!grad_enabled || !grad_horizontal) return fg_color;
    if(panel_x >= LCD_H_RES) panel_x = LCD_H_RES - 1;
    return grad_lut[panel_x][phase & (GRAD_DITHER - 1)];
}

void furi_hal_display_set_bg_gradient(
    const uint32_t* stops_rgb888, uint8_t count, uint8_t mode, bool horizontal) {
    /* Fewer than two stops is not a gradient -- fall back to the flat color. */
    atomic_store(&full_dirty, true);
    if(!stops_rgb888 || count < 2) {
        grad_enabled = false;
        return;
    }
    if(count > FURI_HAL_DISPLAY_GRADIENT_MAX_STOPS) {
        count = FURI_HAL_DISPLAY_GRADIENT_MAX_STOPS;
    }

    grad_horizontal = horizontal;
    const size_t extent = horizontal ? LCD_H_RES : LCD_V_RES;

    for(size_t y = 0; y < extent; y++) {
        /* t = position along the ramp axis, 0..255 fixed point. */
        uint32_t t = (extent > 1) ? (uint32_t)(y * 255U) / (extent - 1) : 0;

        if(mode == FuriHalDisplayGradientMirror) {
            /* Ramp down to the middle and back, so top and bottom edges match. */
            t = (t <= 127) ? (t * 2) : ((255 - t) * 2);
            if(t > 255) t = 255;
        }

        uint8_t r, g, b;
        if(mode == FuriHalDisplayGradientBands) {
            /* Hard steps: N equal bands, no blending at all. */
            uint32_t idx = (t * count) / 256;
            if(idx >= count) idx = count - 1;
            uint32_t c = stops_rgb888[idx];
            r = (c >> 16) & 0xFF;
            g = (c >> 8) & 0xFF;
            b = c & 0xFF;
        } else {
            uint32_t span = count - 1;    /* number of segments */
            uint32_t pos = t * span;      /* 0 .. 255*span */
            uint32_t i = pos / 256;
            if(i >= span) i = span - 1;
            uint32_t f = pos - (i * 256); /* blend factor in segment, 0..255 */
            if(f > 255) f = 255;

            if(mode == FuriHalDisplayGradientSmooth) {
                /* smoothstep f^2*(3-2f): colors linger near each stop. */
                f = (f * f * (3 * 255 - 2 * f)) / (255 * 255);
                if(f > 255) f = 255;
            }

            uint32_t c0 = stops_rgb888[i];
            uint32_t c1 = stops_rgb888[i + 1];
            r = (uint8_t)((((c0 >> 16) & 0xFF) * (255 - f) + ((c1 >> 16) & 0xFF) * f) / 255);
            g = (uint8_t)((((c0 >> 8) & 0xFF) * (255 - f) + ((c1 >> 8) & 0xFF) * f) / 255);
            b = (uint8_t)(((c0 & 0xFF) * (255 - f) + (c1 & 0xFF) * f) / 255);
        }
        /* Ordered dither: nudge each channel by a fraction of one
         * quantisation step before packing. Red/blue quantise to 8/255,
         * green to 4/255, so the offsets are scaled per channel. */
        static const uint8_t bayer[GRAD_DITHER] = {0, 2, 1, 3};
        for(size_t d = 0; d < GRAD_DITHER; d++) {
            uint32_t rd = r + bayer[d] * 2; /* 5-bit channel: step 8 -> 0,4,2,6 */
            uint32_t gd = g + bayer[d];     /* 6-bit channel: step 4 -> 0,2,1,3 */
            uint32_t bd = b + bayer[d] * 2;
            if(rd > 255) rd = 255;
            if(gd > 255) gd = 255;
            if(bd > 255) bd = 255;
            grad_lut[y][d] = display_pack_swap((uint8_t)rd, (uint8_t)gd, (uint8_t)bd);
        }
    }
    grad_enabled = true;
}

/* Stripe fill: background only (the margins around the scaled mono area). */
static void display_fill_bg(
    uint16_t* dst,
    size_t x,
    size_t y,
    size_t width,
    size_t rows,
    const void* context) {
    UNUSED(context);
    for(size_t row = 0; row < rows; row++) {
        const size_t panel_y = y + row;
        if(grad_enabled && grad_horizontal) {
            /* Ramp varies across the row; dither phase comes from y. */
            for(size_t i = 0; i < width; i++) dst[i] = display_col_color(x + i, panel_y);
        } else if(grad_enabled) {
            for(size_t i = 0; i < width; i++) dst[i] = display_row_color(panel_y, x + i);
        } else {
            for(size_t i = 0; i < width; i++) dst[i] = fg_color;
        }
        dst += width;
    }
}

/* Stripe fill: scaled mono frame. Coordinates are panel pixels inside the
 * scaled area. */
static void display_fill_mono(
    uint16_t* dst,
    size_t x,
    size_t y,
    size_t width,
    size_t rows,
    const void* context) {
    const uint8_t* mono = context;
    const size_t sx0 = x - MARGIN_X;

    for(size_t row = 0; row < rows; row++) {
        const size_t panel_y = y + row;
        const size_t sy = panel_y - MARGIN_Y;
        const uint8_t mono_y = y_scale_lut[sy];

        if(grad_enabled) {
            const uint8_t* page = mono + (size_t)(mono_y >> 3) * DISPLAY_MONO_WIDTH;
            const uint8_t mask = 1U << (mono_y & 0x07);
            if(grad_horizontal) {
                for(size_t i = 0; i < width; i++) {
                    const bool set = (page[x_scale_lut[sx0 + i]] & mask) != 0;
                    dst[i] = set ? bg_color : grad_lut[x + i][panel_y & (GRAD_DITHER - 1)];
                }
            } else {
                /* Row is fixed, so the dither phase is the x coordinate. */
                const uint16_t* ramp = grad_lut[panel_y];
                for(size_t i = 0; i < width; i++) {
                    const bool set = (page[x_scale_lut[sx0 + i]] & mask) != 0;
                    dst[i] = set ? bg_color : ramp[(sx0 + i) & (GRAD_DITHER - 1)];
                }
            }
        } else if(row > 0 && y_scale_lut[sy - 1] == mono_y) {
            /* Upscaling repeats source rows: copy instead of expanding again. */
            memcpy(dst, dst - width, width * sizeof(uint16_t));
        } else {
            display_mono_expand_row(
                mono, mono_y, x_scale_lut, sx0, width, bg_color, fg_color, dst);
        }
        dst += width;
    }
}

/* Stripe fill: rows of a native frame buffer. */
static void display_fill_native(
    uint16_t* dst,
    size_t x,
    size_t y,
    size_t width,
    size_t rows,
    const void* context) {
    const uint16_t* src = (const uint16_t*)context + y * LCD_H_RES + x;
    if(width == LCD_H_RES) {
        memcpy(dst, src, rows * LCD_H_RES * sizeof(uint16_t));
        return;
    }
    for(size_t row = 0; row < rows; row++) {
        memcpy(dst, src, width * sizeof(uint16_t));
        dst += width;
        src += LCD_H_RES;
    }
}

static void display_flush_mono(bool full) {
    DisplayRect changed = {0, 0, DISPLAY_MONO_WIDTH, DISPLAY_MONO_HEIGHT};

    if(full) {
        /* Top/bottom strips span the full width; left/right strips only the
         * height of the scaled image so the corners are not painted twice. */
        if(MARGIN_Y > 0) {
            display_send_rect(0, 0, LCD_H_RES, MARGIN_Y, display_fill_bg, NULL);
            display_send_rect(
                0,
                MARGIN_Y + SCALED_HEIGHT,
                LCD_H_RES,
                LCD_V_RES - MARGIN_Y - SCALED_HEIGHT,
                display_fill_bg,
                NULL);
        }
        if(MARGIN_X > 0) {
            display_send_rect(0, MARGIN_Y, MARGIN_X, SCALED_HEIGHT, display_fill_bg, NULL);
            display_send_rect(
                MARGIN_X + SCALED_WIDTH,
                MARGIN_Y,
                LCD_H_RES - MARGIN_X - SCALED_WIDTH,
                SCALED_HEIGHT,
                display_fill_bg,
                NULL);
        }
    } else if(!display_mono_diff(mono_shown, job.mono, &changed)) {
        return;
    }

    memcpy(mono_shown, job.mono, DISPLAY_MONO_SIZE);

    DisplayRect area;
    display_mono_map_rect(&changed, SCALED_WIDTH, SCALED_HEIGHT, &area);
    display_send_rect(
        MARGIN_X + area.x0,
        MARGIN_Y + area.y0,
        area.x1 - area.x0,
        area.y1 - area.y0,
        display_fill_mono,
        mono_shown);
}

static void display_flush_native(bool full) {
    if(full || job.native_full) {
        display_send_rect(0, 0, LCD_H_RES, LCD_V_RES, display_fill_native, job.native);
        return;
    }

    /* Merge consecutive changed rows into one rectangle each. */
    size_t y = 0;
    while(y < LCD_V_RES) {
        const FuriHalDisplaySpan* span = &job.spans[y];
        if(span->x0 >= span->x1) {
            y++;
            continue;
        }
        uint16_t x0 = span->x0;
        uint16_t x1 = span->x1;
        size_t y_end = y + 1;
        while(y_end < LCD_V_RES && job.spans[y_end].x0 < job.spans[y_end].x1) {
            if(job.spans[y_end].x0 < x0) x0 = job.spans[y_end].x0;
            if(job.spans[y_end].x1 > x1) x1 = job.spans[y_end].x1;
            y_end++;
        }
        if(x1 > LCD_H_RES) x1 = LCD_H_RES;
        if(x0 < x1) {
            display_send_rect(x0, y, x1 - x0, y_end - y, display_fill_native, job.native);
        }
        y = y_end;
    }
}

static void display_flush_task(void* context) {
    UNUSED(context);
    while(true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        if(panel_handle && stripe_buf[0]) {
            const bool full = atomic_exchange(&full_dirty, false) || job.type != shown_type;
            if(job.type == DisplayFrameMono) {
                display_flush_mono(full);
            } else if(job.type == DisplayFrameNative) {
                display_flush_native(full);
            }
            display_wait_transfers();
            shown_type = job.type;
        }

        perf_frame_done();
        xSemaphoreGive(frame_slot);
    }
}

static bool display_load_fast_spi(void) {
    nvs_handle_t nvs;
    uint8_t fast = 0;
    if(nvs_open(LCD_NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return false;
    nvs_get_u8(nvs, LCD_NVS_KEY_FAST, &fast);
    nvs_close(nvs);
    return fast != 0;
}

/* Colour order as chosen by the user (red/blue swapped vs the board default). */
static bool rb_swap = false;

/* Write MADCTL with the board orientation bits plus the colour order.
 * MY 0x80, MX 0x40, MV 0x20, BGR 0x08 -- the same bits esp_lcd writes. */
static void display_apply_madctl(void) {
    uint8_t madctl = 0;
    if(BOARD_LCD_MIRROR_Y) madctl |= 0x80;
    if(BOARD_LCD_MIRROR_X) madctl |= 0x40;
    if(BOARD_LCD_SWAP_XY) madctl |= 0x20;
#if defined(BOARD_LCD_COLOR_ORDER_BGR) && BOARD_LCD_COLOR_ORDER_BGR
    if(!rb_swap) madctl |= 0x08;
#else
    if(rb_swap) madctl |= 0x08;
#endif
    esp_lcd_panel_io_tx_param(io_handle, 0x36 /* MADCTL */, &madctl, 1);
}

static esp_err_t display_panel_create(uint32_t freq_hz) {
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = gpio_lcd_dc.pin,
        .cs_gpio_num = gpio_lcd_cs.pin,
        .pclk_hz = freq_hz,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .spi_mode = 0,
        .trans_queue_depth = 1,
    };
    esp_err_t err = esp_lcd_new_panel_io_spi(LCD_SPI_HOST, &io_config, &io_handle);
    if(err != ESP_OK) {
        io_handle = NULL;
        return err;
    }

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = (gpio_lcd_rst.pin == UINT16_MAX) ? -1 : (int)gpio_lcd_rst.pin,
#if defined(BOARD_LCD_COLOR_ORDER_BGR) && BOARD_LCD_COLOR_ORDER_BGR
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
#else
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
#endif
        .bits_per_pixel = 16,
    };
    /* Use the driver's single reset sequence so boot does not spend extra time black. */
    err = esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_handle);
    if(err != ESP_OK) {
        panel_handle = NULL;
        esp_lcd_panel_io_del(io_handle);
        io_handle = NULL;
        return err;
    }
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));

    /* Display orientation and corrections from board config (these (re)write
     * MADCTL with our colour order + mirror/swap bits, and INVON/INVOFF). */
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_handle, BOARD_LCD_INVERT_COLOR));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_handle, BOARD_LCD_SWAP_XY));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_handle, BOARD_LCD_MIRROR_X, BOARD_LCD_MIRROR_Y));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel_handle, BOARD_LCD_GAP_X, BOARD_LCD_GAP_Y));
    if(rb_swap) display_apply_madctl();

    /* Pin down pixel format + normal display mode.
     *    COLMOD 0x55 = 16 bits/pixel (RGB565) — matches bits_per_pixel=16 above;
     *    NORON (0x13) = normal display mode (not partial/idle). Both are no-ops
     *    when the state is already right and cost nothing. */
    {
        const uint8_t colmod = 0x55;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io_handle, 0x3A /* COLMOD */, &colmod, 1));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io_handle, 0x13 /* NORON */, NULL, 0));

    spi_freq_hz = freq_hz;
    return ESP_OK;
}

static void display_panel_destroy(void) {
    if(panel_handle) {
        esp_lcd_panel_del(panel_handle);
        panel_handle = NULL;
    }
    if(io_handle) {
        esp_lcd_panel_io_del(io_handle);
        io_handle = NULL;
    }
}

void furi_hal_display_init(void) {
    ESP_LOGI(TAG, "Initializing display for %s", BOARD_NAME);
    furi_hal_spi_bus_init();

    /* Initialize SPI bus */
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = gpio_lcd_din.pin,
        .miso_io_num = gpio_sdcard_miso.pin,
        .sclk_io_num = gpio_lcd_clk.pin,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = STRIPE_BYTES,
    };
    esp_err_t spi_err = spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    /* ESP_ERR_INVALID_STATE is OK — bus may already be initialized by SubGHz on shared-bus boards */
    if(spi_err != ESP_OK && spi_err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(spi_err);
    }

    const uint32_t wanted_hz = display_load_fast_spi() ? LCD_SPI_FREQ_FAST : LCD_SPI_FREQ;
    if(display_panel_create(wanted_hz) != ESP_OK) {
        ESP_LOGW(TAG, "Panel init at %lu Hz failed, using default", (unsigned long)wanted_hz);
        ESP_ERROR_CHECK(display_panel_create(LCD_SPI_FREQ));
    }

    fg_color = BOARD_LCD_FG_COLOR;
    bg_color = BOARD_LCD_BG_COLOR;

    furi_hal_display_init_scale_lut();

    for(size_t i = 0; i < 2; i++) {
        stripe_buf[i] = heap_caps_malloc(STRIPE_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if(!stripe_buf[i]) {
            ESP_LOGE(TAG, "Failed to allocate stripe buffer (%d bytes)", (int)STRIPE_BYTES);
            return;
        }
    }

    /* Clear the whole panel before it is switched on, so no stale memory
     * content flashes up. */
    display_send_rect(0, 0, LCD_H_RES, LCD_V_RES, display_fill_bg, NULL);
    display_wait_transfers();
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));

    frame_slot = xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(frame_slot ? ESP_OK : ESP_ERR_NO_MEM);
    xSemaphoreGive(frame_slot);
    xTaskCreate(
        display_flush_task, "DisplayFlush", FLUSH_TASK_STACK, NULL, FLUSH_TASK_PRIORITY,
        &flush_task);
    ESP_ERROR_CHECK(flush_task ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_LOGI(
        TAG,
        "Display initialized (%dx%d, compat %dx%d, %lu MHz, stripe %d bytes x2)",
        LCD_H_RES,
        LCD_V_RES,
        SCALED_WIDTH,
        SCALED_HEIGHT,
        (unsigned long)(spi_freq_hz / 1000000),
        (int)STRIPE_BYTES);
}

/* Take ownership of the panel: returns once no frame is being flushed. */
static bool display_acquire(void) {
    if(!frame_slot || !flush_task) return false;
    xSemaphoreTake(frame_slot, portMAX_DELAY);
    return true;
}

static void display_release(void) {
    xSemaphoreGive(frame_slot);
}

void furi_hal_display_commit(const uint8_t* data, uint32_t size) {
    if(!data || size < DISPLAY_MONO_SIZE) return;
    if(!display_acquire()) return;

    /* The frame is copied, so the caller can draw the next one right away
     * while the flush task sends this one. */
    job.type = DisplayFrameMono;
    memcpy(job.mono, data, DISPLAY_MONO_SIZE);
    xTaskNotifyGive(flush_task);
}

uint16_t* furi_hal_display_native_begin(void) {
    for(size_t i = 0; i < 2; i++) {
        if(native_buf[i]) continue;
        const size_t bytes = LCD_H_RES * LCD_V_RES * sizeof(uint16_t);
        native_buf[i] = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
        if(!native_buf[i]) native_buf[i] = heap_caps_malloc(bytes, MALLOC_CAP_DEFAULT);
        if(!native_buf[i]) {
            ESP_LOGE(TAG, "Failed to allocate native frame buffer");
            return NULL;
        }
    }
    return native_buf[native_draw];
}

void furi_hal_display_native_commit(const FuriHalDisplaySpan* spans) {
    if(!native_buf[0] || !native_buf[1]) return;
    if(!display_acquire()) return;

    job.type = DisplayFrameNative;
    job.native = native_buf[native_draw];
    job.native_full = spans == NULL;
    if(spans) memcpy(job.spans, spans, sizeof(job.spans));
    /* The previous frame is fully sent at this point, so its buffer is free
     * for the next frame. */
    native_draw ^= 1;
    xTaskNotifyGive(flush_task);
}

void furi_hal_display_invalidate(void) {
    atomic_store(&full_dirty, true);
}

void furi_hal_display_wait_idle(void) {
    if(display_acquire()) display_release();
}

uint32_t furi_hal_display_get_spi_speed(void) {
    return spi_freq_hz;
}

bool furi_hal_display_set_fast_spi(bool fast) {
    const uint32_t wanted_hz = fast ? LCD_SPI_FREQ_FAST : LCD_SPI_FREQ;
    if(wanted_hz == spi_freq_hz) return true;
    if(!display_acquire()) return false;

    furi_hal_spi_bus_lock();
    display_panel_destroy();
    bool ok = display_panel_create(wanted_hz) == ESP_OK;
    if(!ok) {
        ESP_LOGW(TAG, "Panel init at %lu Hz failed, restoring", (unsigned long)wanted_hz);
        ESP_ERROR_CHECK(display_panel_create(LCD_SPI_FREQ));
    }
    furi_hal_spi_bus_unlock();

    display_send_rect(0, 0, LCD_H_RES, LCD_V_RES, display_fill_bg, NULL);
    display_wait_transfers();
    furi_hal_spi_bus_lock();
    esp_lcd_panel_disp_on_off(panel_handle, true);
    furi_hal_spi_bus_unlock();

    shown_type = DisplayFrameNone;
    atomic_store(&full_dirty, true);
    display_release();
    return ok;
}

bool furi_hal_display_store_fast_spi(bool fast) {
    nvs_handle_t nvs;
    if(nvs_open(LCD_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) return false;
    bool ok = nvs_set_u8(nvs, LCD_NVS_KEY_FAST, fast ? 1 : 0) == ESP_OK;
    ok = ok && nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    return ok;
}

void furi_hal_display_set_backlight(uint8_t brightness) {
    furi_hal_light_set(LightBacklight, brightness);
}

void furi_hal_display_sleep(void) {
    if(!panel_handle) return;
    const bool acquired = display_acquire();
    furi_hal_spi_bus_lock();
    /* SLPIN: stop the panel's internal oscillator/booster to cut idle current */
    esp_lcd_panel_disp_on_off(panel_handle, false);
    furi_hal_spi_bus_unlock();
    if(acquired) display_release();
}

uint16_t furi_hal_display_get_h_res(void) {
    return LCD_H_RES;
}

uint16_t furi_hal_display_get_v_res(void) {
    return LCD_V_RES;
}

esp_lcd_panel_handle_t furi_hal_display_get_panel_handle(void) {
    return panel_handle;
}

void furi_hal_display_blit_rgb565(
    uint16_t x,
    uint16_t y,
    uint16_t width,
    uint16_t height,
    const uint16_t* data) {
    if(!panel_handle || !stripe_buf[0] || !data || !width || !height) return;
    if(x >= LCD_H_RES || y >= LCD_V_RES) return;
    if((uint32_t)x + width > LCD_H_RES || (uint32_t)y + height > LCD_V_RES) return;
    if(!display_acquire()) return;

    /* Stripes are cut on whole source rows, so the tightly packed source can
     * be copied with one memcpy per stripe. */
    const size_t rows_max = STRIPE_PIXELS / width;
    for(size_t row = 0; row < height; row += rows_max) {
        size_t rows = height - row;
        if(rows > rows_max) rows = rows_max;

        uint16_t* buf = stripe_buf[stripe_next];
        stripe_next ^= 1;
        memcpy(buf, &data[row * width], rows * width * sizeof(uint16_t));

        furi_hal_spi_bus_lock();
        esp_err_t err =
            esp_lcd_panel_draw_bitmap(panel_handle, x, y + row, x + width, y + row + rows, buf);
        furi_hal_spi_bus_unlock();
        if(err != ESP_OK) break;
    }
    display_wait_transfers();

    /* The GUI no longer knows what the panel shows. */
    atomic_store(&full_dirty, true);
    display_release();
}

void furi_hal_display_set_rb_swap(bool swap) {
    if(swap == rb_swap) return;
    if(!display_acquire()) return;
    rb_swap = swap;
    display_wait_transfers();
    display_apply_madctl();
    atomic_store(&full_dirty, true);
    display_release();
}

void furi_hal_display_set_fg_color(uint16_t color) {
    if(fg_color != color) atomic_store(&full_dirty, true);
    fg_color = color;
}

uint16_t furi_hal_display_get_fg_color(void) {
    return fg_color;
}

void furi_hal_display_set_bg_color(uint16_t color) {
    if(bg_color != color) atomic_store(&full_dirty, true);
    bg_color = color;
}

uint16_t furi_hal_display_get_bg_color(void) {
    return bg_color;
}
