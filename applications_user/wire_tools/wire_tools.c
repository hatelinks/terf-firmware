// Wire Tools: bench tools for your own hardware.
//
//   I2C Scan     address scan and register read on the board bus or the serial header pins
//   SPI Probe    reads the CC1101 and nRF24 ID registers over the shared SPI bus
//   UART         terminal on the serial header (RX IO44, TX IO43)
//   Logic        edge counter and frequency meter on up to two pins
//
// Everything here is receive/measure only. The tools never transmit on a radio.
// Controls: wheel = Up/Down, press = OK, Back + wheel = Left/Right, Back = exit.

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <furi_hal_spi.h>
#include <furi_hal_spi_types.h>

#include <driver/gpio.h>
#include <driver/i2c.h>
#include <driver/uart.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <stdio.h>
#include <string.h>

#include "wire_tools_core.h"

#define TAG "WireTools"

// Pins. The serial header shares its two pins with the nRF24 CE/CSN lines.
#define WT_PIN_BOARD_SDA 8
#define WT_PIN_BOARD_SCL 18
#define WT_PIN_SER_RX    44
#define WT_PIN_SER_TX    43
#define WT_PIN_IR_RX     1

#define WT_I2C_BOARD_PORT I2C_NUM_0
#define WT_I2C_ALT_PORT   I2C_NUM_1
#define WT_UART_PORT      UART_NUM_1

typedef enum {
    WtViewMenu,
    WtViewI2c,
    WtViewSpi,
    WtViewUart,
    WtViewLogic,
    WtViewText,
} WtViewId;

typedef enum {
    WtMenuI2c,
    WtMenuSpi,
    WtMenuUart,
    WtMenuLogic,
} WtMenuItem;

// ---------------------------------------------------------------------------
// I2C
// ---------------------------------------------------------------------------

#define WT_I2C_MAX_FOUND 32
#define WT_I2C_BUS_COUNT 3

typedef struct {
    uint8_t bus; // 0 = board bus (IO8/IO18), 1 = IO43 SDA / IO44 SCL, 2 = IO44 SDA / IO43 SCL
    uint8_t found[WT_I2C_MAX_FOUND];
    uint8_t found_count;
    uint8_t selected;
    bool scanned;
    bool regs_open;
    uint8_t reg_start;
    uint8_t reg_data[16];
    bool reg_ok;
    char status[32];
    bool alt_installed;
} WtI2c;

// ---------------------------------------------------------------------------
// SPI
// ---------------------------------------------------------------------------

typedef struct {
    bool done;
    char cc1101[40];
    char nrf24[40];
} WtSpi;

// ---------------------------------------------------------------------------
// UART
// ---------------------------------------------------------------------------

typedef struct {
    size_t baud_index;
    bool open;
    volatile bool running;
    volatile bool worker_alive;
    WtLog log;
    uint32_t tx_total;
    char status[24];
} WtUart;

// ---------------------------------------------------------------------------
// Logic monitor
// ---------------------------------------------------------------------------

#define WT_LOGIC_SETS      3
#define WT_LOGIC_MAX_PINS  2

typedef struct {
    uint8_t pin_count;
    int8_t pins[WT_LOGIC_MAX_PINS];
    const char* name;
} WtLogicSet;

static const WtLogicSet wt_logic_sets[WT_LOGIC_SETS] = {
    {2, {WT_PIN_SER_RX, WT_PIN_SER_TX}, "Serial IO44 IO43"},
    {2, {WT_PIN_BOARD_SDA, WT_PIN_BOARD_SCL}, "Qwiic IO8 IO18"},
    {1, {WT_PIN_IR_RX, -1}, "IR RX IO1"},
};

typedef struct {
    uint8_t set;
    bool armed;
    bool paused;
    uint32_t window_start_ms;
    uint32_t edges[WT_LOGIC_MAX_PINS];
    uint32_t hz[WT_LOGIC_MAX_PINS];
    uint8_t level[WT_LOGIC_MAX_PINS];
    uint32_t seen[WT_LOGIC_MAX_PINS]; // total edges since start
} WtLogic;

static volatile uint32_t wt_isr_edges[WT_LOGIC_MAX_PINS];

static void IRAM_ATTR wt_logic_isr(void* arg) {
    uint32_t i = (uint32_t)(uintptr_t)arg;
    if(i < WT_LOGIC_MAX_PINS) wt_isr_edges[i]++;
}

// ---------------------------------------------------------------------------
// App
// ---------------------------------------------------------------------------

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* menu;
    TextInput* text;
    View* v_i2c;
    View* v_spi;
    View* v_uart;
    View* v_logic;
    FuriMutex* mutex;

    WtI2c i2c;
    WtSpi spi;
    WtUart uart;
    WtLogic logic;

    char text_buf[32];
    uint32_t active_view;
} WtApp;

// ===========================================================================
// I2C
// ===========================================================================

static i2c_port_t wt_i2c_port(const WtI2c* s) {
    return s->bus == 0 ? WT_I2C_BOARD_PORT : WT_I2C_ALT_PORT;
}

static bool wt_i2c_probe(i2c_port_t port, uint8_t addr) {
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if(!cmd) return false;
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr << 1) | I2C_MASTER_WRITE), true);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(port, cmd, pdMS_TO_TICKS(15));
    i2c_cmd_link_delete(cmd);
    return err == ESP_OK;
}

// The board bus is owned by the power and NFC drivers and is never touched
// beyond address probes and register reads. The alternate bus is installed here
// only when nothing else installed it, and removed again on exit.
static bool wt_i2c_prepare(WtI2c* s) {
    if(s->bus == 0) return true;
    if(s->alt_installed) return true;
    // The serial header carries no fixed I2C meaning: both pin orders are offered.
    const bool sda_is_43 = (s->bus == 1);
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda_is_43 ? WT_PIN_SER_TX : WT_PIN_SER_RX,
        .scl_io_num = sda_is_43 ? WT_PIN_SER_RX : WT_PIN_SER_TX,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };
    esp_err_t err = i2c_driver_install(WT_I2C_ALT_PORT, I2C_MODE_MASTER, 0, 0, 0);
    if(err == ESP_OK) {
        i2c_param_config(WT_I2C_ALT_PORT, &conf);
        s->alt_installed = true;
        return true;
    }
    // Already installed by the NFC "Qwiic" source on the same pins: reuse it.
    return err == ESP_FAIL || err == ESP_ERR_INVALID_STATE;
}

static void wt_i2c_release(WtI2c* s) {
    if(s->alt_installed) {
        i2c_driver_delete(WT_I2C_ALT_PORT);
        gpio_reset_pin((gpio_num_t)WT_PIN_SER_RX);
        gpio_reset_pin((gpio_num_t)WT_PIN_SER_TX);
        s->alt_installed = false;
    }
}

static void wt_i2c_scan(WtI2c* s) {
    s->found_count = 0;
    s->selected = 0;
    s->regs_open = false;
    s->scanned = true;
    if(!wt_i2c_prepare(s)) {
        snprintf(s->status, sizeof(s->status), "bus not available");
        return;
    }
    i2c_port_t port = wt_i2c_port(s);
    for(uint8_t addr = 0x08; addr <= 0x77 && s->found_count < WT_I2C_MAX_FOUND; addr++) {
        if(wt_i2c_probe(port, addr)) s->found[s->found_count++] = addr;
    }
    snprintf(s->status, sizeof(s->status), "%u found", (unsigned)s->found_count);
}

static void wt_i2c_read_regs(WtI2c* s) {
    i2c_port_t port = wt_i2c_port(s);
    uint8_t addr = s->found[s->selected];
    uint8_t reg = s->reg_start;
    memset(s->reg_data, 0, sizeof(s->reg_data));
    esp_err_t err = i2c_master_write_read_device(
        port, addr, &reg, 1, s->reg_data, sizeof(s->reg_data), pdMS_TO_TICKS(100));
    s->reg_ok = (err == ESP_OK);
}

static void wt_i2c_draw(Canvas* canvas, WtApp* app) {
    WtI2c* s = &app->i2c;
    char buf[48];
    canvas_set_font(canvas, FontPrimary);
    static const char* const bus_names[WT_I2C_BUS_COUNT] = {
        "board IO8 IO18", "SDA43 SCL44", "SDA44 SCL43"};
    snprintf(buf, sizeof(buf), "I2C %s", bus_names[s->bus % WT_I2C_BUS_COUNT]);
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_set_font(canvas, FontSecondary);

    if(!s->scanned) {
        canvas_draw_str(canvas, 2, 26, "Hold OK: scan");
        canvas_draw_str(canvas, 2, 38, "Left/Right: pick bus");
        canvas_draw_str(canvas, 2, 62, "Back: menu");
        return;
    }

    if(s->regs_open && s->found_count) {
        uint8_t addr = s->found[s->selected];
        snprintf(buf, sizeof(buf), "0x%02X %s", addr, wt_i2c_name(addr));
        canvas_draw_str(canvas, 2, 22, buf);
        if(!s->reg_ok) {
            canvas_draw_str(canvas, 2, 36, "read failed");
        } else {
            for(uint8_t row = 0; row < 2; row++) {
                char hex[32];
                wt_hex_line(hex, sizeof(hex), &s->reg_data[row * 8], 8);
                snprintf(buf, sizeof(buf), "%02X: %s", (unsigned)(s->reg_start + row * 8), hex);
                canvas_draw_str(canvas, 2, (int32_t)(34 + row * 11), buf);
            }
        }
        canvas_draw_str(canvas, 2, 62, "Up/Down: page  Back: list");
        return;
    }

    canvas_draw_str(canvas, 80, 10, s->status);
    if(!s->found_count) {
        canvas_draw_str(canvas, 2, 30, "nothing answered");
        canvas_draw_str(canvas, 2, 62, "Hold OK: rescan");
        return;
    }
    // Three rows around the selection.
    int first = s->selected > 0 ? s->selected - 1 : 0;
    for(int i = 0; i < 3 && first + i < s->found_count; i++) {
        uint8_t addr = s->found[first + i];
        snprintf(
            buf,
            sizeof(buf),
            "%c 0x%02X %s",
            (first + i == s->selected) ? '>' : ' ',
            addr,
            wt_i2c_name(addr));
        canvas_draw_str(canvas, 2, (int32_t)(24 + i * 11), buf);
    }
    canvas_draw_str(canvas, 2, 62, "OK: regs  hold OK: rescan");
}

static bool wt_i2c_input(WtApp* app, InputEvent* event) {
    WtI2c* s = &app->i2c;
    bool consumed = true;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool press = (event->type == InputTypeShort || event->type == InputTypeRepeat);

    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        wt_i2c_scan(s);
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        if(!s->scanned) {
            wt_i2c_scan(s);
        } else if(s->found_count && !s->regs_open) {
            s->regs_open = true;
            s->reg_start = 0;
            wt_i2c_read_regs(s);
        }
    } else if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        if(!s->regs_open) {
            wt_i2c_release(s);
            s->bus = (uint8_t)((s->bus + (event->key == InputKeyRight ? 1 : WT_I2C_BUS_COUNT - 1)) %
                               WT_I2C_BUS_COUNT);
            s->scanned = false;
            s->found_count = 0;
        }
    } else if(press && event->key == InputKeyUp) {
        if(s->regs_open) {
            s->reg_start = (uint8_t)(s->reg_start >= 16 ? s->reg_start - 16 : 0);
            wt_i2c_read_regs(s);
        } else if(s->selected > 0) {
            s->selected--;
        }
    } else if(press && event->key == InputKeyDown) {
        if(s->regs_open) {
            if(s->reg_start < 0xF0) s->reg_start = (uint8_t)(s->reg_start + 16);
            wt_i2c_read_regs(s);
        } else if(s->selected + 1 < s->found_count) {
            s->selected++;
        }
    } else if(event->key == InputKeyBack && event->type == InputTypeShort && s->regs_open) {
        s->regs_open = false;
    } else {
        consumed = false;
    }
    furi_mutex_release(app->mutex);
    return consumed;
}

// ===========================================================================
// SPI probe
// ===========================================================================

static bool wt_spi_trx(FuriHalSpiBusHandle* handle, const uint8_t* tx, uint8_t* rx, size_t n) {
    // acquire() takes the shared bus lock, so the display and SD card wait.
    furi_hal_spi_acquire(handle);
    bool ok = furi_hal_spi_bus_trx(handle, tx, rx, n, 50);
    furi_hal_spi_release(handle);
    return ok;
}

static void wt_spi_run(WtSpi* s) {
    uint8_t rx[2];

    // CC1101: wake with SIDLE, then read PARTNUM (0x30) and VERSION (0x31) as
    // burst/status reads (address | 0xC0).
    const uint8_t idle = 0x36;
    uint8_t dummy;
    wt_spi_trx(&furi_hal_spi_bus_handle_subghz, &idle, &dummy, 1);
    furi_delay_ms(2);
    const uint8_t part_cmd[2] = {0xF0, 0x00};
    const uint8_t ver_cmd[2] = {0xF1, 0x00};
    uint8_t part = 0xFF;
    uint8_t ver = 0xFF;
    if(wt_spi_trx(&furi_hal_spi_bus_handle_subghz, part_cmd, rx, 2)) part = rx[1];
    if(wt_spi_trx(&furi_hal_spi_bus_handle_subghz, ver_cmd, rx, 2)) ver = rx[1];
    wt_cc1101_describe(part, ver, s->cc1101, sizeof(s->cc1101));

    // nRF24L01: R_REGISTER SETUP_AW (0x03); the first returned byte is STATUS.
    const uint8_t aw_cmd[2] = {0x03, 0xFF};
    uint8_t status = 0xFF;
    uint8_t aw = 0xFF;
    if(wt_spi_trx(&furi_hal_spi_bus_handle_nrf24, aw_cmd, rx, 2)) {
        status = rx[0];
        aw = rx[1];
    }
    wt_nrf24_describe(aw, status, s->nrf24, sizeof(s->nrf24));
    s->done = true;
}

static void wt_spi_draw(Canvas* canvas, WtApp* app) {
    WtSpi* s = &app->spi;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "SPI chip probe");
    canvas_set_font(canvas, FontSecondary);
    if(!s->done) {
        canvas_draw_str(canvas, 2, 26, "Reads CC1101 and nRF24");
        canvas_draw_str(canvas, 2, 38, "ID registers (read only)");
        canvas_draw_str(canvas, 2, 62, "OK: run  Back: menu");
        return;
    }
    canvas_draw_str(canvas, 2, 28, s->cc1101);
    canvas_draw_str(canvas, 2, 42, s->nrf24);
    canvas_draw_str(canvas, 2, 62, "OK: again  Back: menu");
}

static bool wt_spi_input(WtApp* app, InputEvent* event) {
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        wt_spi_run(&app->spi);
        furi_mutex_release(app->mutex);
        return true;
    }
    return false;
}

// ===========================================================================
// UART terminal
// ===========================================================================

static void wt_uart_worker(void* ctx) {
    WtApp* app = ctx;
    uint8_t buf[64];
    while(app->uart.running) {
        int n = uart_read_bytes(WT_UART_PORT, buf, sizeof(buf), pdMS_TO_TICKS(30));
        if(n > 0) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            wt_log_add(&app->uart.log, buf, (size_t)n);
            furi_mutex_release(app->mutex);
        }
    }
    app->uart.worker_alive = false;
    vTaskDelete(NULL);
}

static void wt_uart_close(WtApp* app) {
    WtUart* u = &app->uart;
    if(!u->open) return;
    u->running = false;
    while(u->worker_alive) furi_delay_ms(10);
    uart_driver_delete(WT_UART_PORT);
    gpio_reset_pin((gpio_num_t)WT_PIN_SER_RX);
    gpio_reset_pin((gpio_num_t)WT_PIN_SER_TX);
    u->open = false;
}

static bool wt_uart_open(WtApp* app) {
    WtUart* u = &app->uart;
    if(u->open) wt_uart_close(app);
    uart_config_t cfg = {
        .baud_rate = (int)wt_baud_at(u->baud_index),
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if(uart_driver_install(WT_UART_PORT, 1024, 0, 0, NULL, 0) != ESP_OK) {
        snprintf(u->status, sizeof(u->status), "driver busy");
        return false;
    }
    if(uart_param_config(WT_UART_PORT, &cfg) != ESP_OK ||
       uart_set_pin(WT_UART_PORT, WT_PIN_SER_TX, WT_PIN_SER_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) !=
           ESP_OK) {
        uart_driver_delete(WT_UART_PORT);
        snprintf(u->status, sizeof(u->status), "pin setup failed");
        return false;
    }
    u->running = true;
    u->worker_alive = true;
    if(xTaskCreate(wt_uart_worker, "wt_uart", 3072, app, tskIDLE_PRIORITY + 3, NULL) != pdPASS) {
        u->worker_alive = false;
        u->running = false;
        uart_driver_delete(WT_UART_PORT);
        snprintf(u->status, sizeof(u->status), "no task memory");
        return false;
    }
    u->open = true;
    snprintf(u->status, sizeof(u->status), "open");
    return true;
}

static void wt_uart_send(WtApp* app, const char* text, bool newline) {
    if(!app->uart.open) return;
    size_t n = strlen(text);
    if(n) uart_write_bytes(WT_UART_PORT, text, n);
    if(newline) uart_write_bytes(WT_UART_PORT, "\r\n", 2);
    app->uart.tx_total += (uint32_t)(n + (newline ? 2 : 0));
}

static void wt_uart_draw(Canvas* canvas, WtApp* app) {
    WtUart* u = &app->uart;
    char buf[40];
    canvas_set_font(canvas, FontPrimary);
    snprintf(
        buf,
        sizeof(buf),
        "UART %lu %s",
        (unsigned long)wt_baud_at(u->baud_index),
        u->log.hex ? "hex" : "txt");
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "rx %lu", (unsigned long)u->log.total);
    canvas_draw_str(canvas, 88, 10, buf);
    for(size_t i = 0; i < 4; i++) {
        canvas_draw_str(canvas, 2, (int32_t)(40 - i * 10 + 0), wt_log_line(&u->log, i));
    }
    canvas_draw_str(canvas, 2, 62, "OK send  hold OK hex  Up clr");
}

static void wt_text_done(void* ctx) {
    WtApp* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    wt_uart_send(app, app->text_buf, true);
    furi_mutex_release(app->mutex);
    view_dispatcher_switch_to_view(app->dispatcher, WtViewUart);
}

static bool wt_uart_input(WtApp* app, InputEvent* event) {
    WtUart* u = &app->uart;
    bool press = (event->type == InputTypeShort || event->type == InputTypeRepeat);
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        app->text_buf[0] = 0;
        text_input_reset(app->text);
        text_input_set_header_text(app->text, "Send (adds CR LF)");
        text_input_set_result_callback(
            app->text, wt_text_done, app, app->text_buf, sizeof(app->text_buf), true);
        view_dispatcher_switch_to_view(app->dispatcher, WtViewText);
        return true;
    }
    if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        // Reopening waits for the reader task, which takes the mutex: do it unlocked.
        size_t step = (event->key == InputKeyRight) ? 1 : (WT_BAUD_COUNT - 1);
        u->baud_index = (u->baud_index + step) % WT_BAUD_COUNT;
        wt_uart_close(app);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        wt_log_reset(&u->log);
        furi_mutex_release(app->mutex);
        wt_uart_open(app);
        return true;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool consumed = true;
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        wt_log_set_hex(&u->log, !u->log.hex);
    } else if(press && event->key == InputKeyUp) {
        wt_log_reset(&u->log);
    } else if(press && event->key == InputKeyDown) {
        wt_uart_send(app, "", true);
    } else {
        consumed = false;
    }
    furi_mutex_release(app->mutex);
    return consumed;
}

// ===========================================================================
// Logic monitor
// ===========================================================================

static void wt_logic_stop(WtApp* app) {
    WtLogic* l = &app->logic;
    if(!l->armed) return;
    const WtLogicSet* set = &wt_logic_sets[l->set];
    for(uint8_t i = 0; i < set->pin_count; i++) {
        gpio_num_t pin = (gpio_num_t)set->pins[i];
        gpio_intr_disable(pin);
        gpio_isr_handler_remove(pin);
        gpio_set_intr_type(pin, GPIO_INTR_DISABLE);
    }
    l->armed = false;
}

static void wt_logic_start(WtApp* app) {
    WtLogic* l = &app->logic;
    wt_logic_stop(app);
    const WtLogicSet* set = &wt_logic_sets[l->set];
    esp_err_t err = gpio_install_isr_service(0);
    (void)err; // already installed by the GPIO HAL is fine
    for(uint8_t i = 0; i < WT_LOGIC_MAX_PINS; i++) {
        wt_isr_edges[i] = 0;
        l->edges[i] = 0;
        l->hz[i] = 0;
        l->seen[i] = 0;
    }
    for(uint8_t i = 0; i < set->pin_count; i++) {
        gpio_num_t pin = (gpio_num_t)set->pins[i];
        // Input enable only: the pin keeps whatever function it already has.
        gpio_input_enable(pin);
        gpio_set_intr_type(pin, GPIO_INTR_ANYEDGE);
        gpio_isr_handler_add(pin, wt_logic_isr, (void*)(uintptr_t)i);
        gpio_intr_enable(pin);
    }
    l->window_start_ms = furi_get_tick();
    l->paused = false;
    l->armed = true;
}

static void wt_logic_update(WtApp* app) {
    WtLogic* l = &app->logic;
    if(!l->armed || l->paused) return;
    uint32_t now = furi_get_tick();
    uint32_t elapsed = now - l->window_start_ms;
    if(elapsed < 500) return;
    const WtLogicSet* set = &wt_logic_sets[l->set];
    for(uint8_t i = 0; i < set->pin_count; i++) {
        uint32_t e = wt_isr_edges[i];
        wt_isr_edges[i] = 0;
        l->edges[i] = e;
        l->seen[i] += e;
        l->hz[i] = wt_edges_to_hz(e, elapsed);
    }
    l->window_start_ms = now;
}

static void wt_logic_draw(Canvas* canvas, WtApp* app) {
    WtLogic* l = &app->logic;
    const WtLogicSet* set = &wt_logic_sets[l->set];
    char buf[48];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Logic monitor");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 21, set->name);
    for(uint8_t i = 0; i < set->pin_count; i++) {
        char hz[16];
        wt_format_hz(hz, sizeof(hz), l->hz[i]);
        int level = gpio_get_level((gpio_num_t)set->pins[i]);
        snprintf(
            buf,
            sizeof(buf),
            "IO%d %c %s  n=%lu",
            set->pins[i],
            level ? 'H' : 'L',
            hz,
            (unsigned long)l->seen[i]);
        canvas_draw_str(canvas, 2, (int32_t)(33 + i * 11), buf);
    }
    canvas_draw_str(canvas, 2, 62, l->paused ? "OK: run  Left/Right: pins" : "OK: pause  Left/Right: pins");
}

static bool wt_logic_input(WtApp* app, InputEvent* event) {
    WtLogic* l = &app->logic;
    bool press = (event->type == InputTypeShort || event->type == InputTypeRepeat);
    bool consumed = true;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        l->paused = !l->paused;
        if(!l->paused) l->window_start_ms = furi_get_tick();
    } else if(press && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        size_t step = (event->key == InputKeyRight) ? 1 : (WT_LOGIC_SETS - 1);
        l->set = (uint8_t)((l->set + step) % WT_LOGIC_SETS);
        wt_logic_start(app);
    } else {
        consumed = false;
    }
    furi_mutex_release(app->mutex);
    return consumed;
}

// ===========================================================================
// Views and navigation
// ===========================================================================

static void wt_draw(Canvas* canvas, void* model) {
    WtApp* app = *(WtApp**)model;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    switch(app->active_view) {
    case WtViewI2c: wt_i2c_draw(canvas, app); break;
    case WtViewSpi: wt_spi_draw(canvas, app); break;
    case WtViewUart: wt_uart_draw(canvas, app); break;
    case WtViewLogic: wt_logic_draw(canvas, app); break;
    default: break;
    }
    furi_mutex_release(app->mutex);
}

static bool wt_input(InputEvent* event, void* ctx) {
    WtApp* app = ctx;
    switch(app->active_view) {
    case WtViewI2c: return wt_i2c_input(app, event);
    case WtViewSpi: return wt_spi_input(app, event);
    case WtViewUart: return wt_uart_input(app, event);
    case WtViewLogic: return wt_logic_input(app, event);
    default: return false;
    }
}

static void wt_leave_tool(WtApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint32_t view = app->active_view;
    furi_mutex_release(app->mutex);
    if(view == WtViewUart) wt_uart_close(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(view == WtViewI2c) wt_i2c_release(&app->i2c);
    if(view == WtViewLogic) wt_logic_stop(app);
    app->active_view = WtViewMenu;
    furi_mutex_release(app->mutex);
}

static uint32_t wt_back_to_menu(void* ctx) {
    WtApp* app = ctx;
    wt_leave_tool(app);
    return WtViewMenu;
}

static uint32_t wt_text_back(void* ctx) {
    UNUSED(ctx);
    return WtViewUart;
}

static bool wt_navigation(void* ctx) {
    UNUSED(ctx);
    return false; // Back on the menu exits the app
}

static void wt_open(WtApp* app, uint32_t view_id) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->active_view = view_id;
    furi_mutex_release(app->mutex);
}

static void wt_menu_cb(void* ctx, uint32_t index) {
    WtApp* app = ctx;
    switch(index) {
    case WtMenuI2c:
        wt_open(app, WtViewI2c);
        view_dispatcher_switch_to_view(app->dispatcher, WtViewI2c);
        break;
    case WtMenuSpi:
        wt_open(app, WtViewSpi);
        view_dispatcher_switch_to_view(app->dispatcher, WtViewSpi);
        break;
    case WtMenuUart:
        wt_open(app, WtViewUart);
        wt_uart_open(app);
        view_dispatcher_switch_to_view(app->dispatcher, WtViewUart);
        break;
    case WtMenuLogic:
        wt_open(app, WtViewLogic);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        wt_logic_start(app);
        furi_mutex_release(app->mutex);
        view_dispatcher_switch_to_view(app->dispatcher, WtViewLogic);
        break;
    default: break;
    }
}

static void wt_tick(void* ctx) {
    WtApp* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint32_t view = app->active_view;
    if(view == WtViewLogic) wt_logic_update(app);
    furi_mutex_release(app->mutex);

    View* v = NULL;
    switch(view) {
    case WtViewUart: v = app->v_uart; break;
    case WtViewLogic: v = app->v_logic; break;
    default: break;
    }
    if(v) with_view_model(v, WtApp * *m, { *m = app; }, true);
}

static View* wt_tool_view_alloc(WtApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLockFree, sizeof(WtApp*));
    with_view_model(view, WtApp * *m, { *m = app; }, false);
    view_set_context(view, app);
    view_set_draw_callback(view, wt_draw);
    view_set_input_callback(view, wt_input);
    view_set_previous_callback(view, wt_back_to_menu);
    return view;
}

int32_t wire_tools_app(void* p) {
    UNUSED(p);
    WtApp* app = malloc(sizeof(WtApp));
    if(!app) return 0;
    memset(app, 0, sizeof(*app));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->uart.baud_index = 4; // 115200
    app->active_view = WtViewMenu;

    app->gui = furi_record_open(RECORD_GUI);
    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_tick_event_callback(app->dispatcher, wt_tick, 250);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "Wire Tools");
    submenu_add_item(app->menu, "I2C scan", WtMenuI2c, wt_menu_cb, app);
    submenu_add_item(app->menu, "SPI chip probe", WtMenuSpi, wt_menu_cb, app);
    submenu_add_item(app->menu, "UART terminal", WtMenuUart, wt_menu_cb, app);
    submenu_add_item(app->menu, "Logic monitor", WtMenuLogic, wt_menu_cb, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, wt_navigation);
    view_dispatcher_add_view(app->dispatcher, WtViewMenu, submenu_get_view(app->menu));

    app->text = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text), wt_text_back);
    view_dispatcher_add_view(app->dispatcher, WtViewText, text_input_get_view(app->text));

    app->v_i2c = wt_tool_view_alloc(app);
    app->v_spi = wt_tool_view_alloc(app);
    app->v_uart = wt_tool_view_alloc(app);
    app->v_logic = wt_tool_view_alloc(app);
    view_dispatcher_add_view(app->dispatcher, WtViewI2c, app->v_i2c);
    view_dispatcher_add_view(app->dispatcher, WtViewSpi, app->v_spi);
    view_dispatcher_add_view(app->dispatcher, WtViewUart, app->v_uart);
    view_dispatcher_add_view(app->dispatcher, WtViewLogic, app->v_logic);

    view_dispatcher_switch_to_view(app->dispatcher, WtViewMenu);
    view_dispatcher_run(app->dispatcher);

    // Release anything a tool still holds.
    wt_leave_tool(app);
    wt_uart_close(app);

    view_dispatcher_remove_view(app->dispatcher, WtViewMenu);
    view_dispatcher_remove_view(app->dispatcher, WtViewText);
    view_dispatcher_remove_view(app->dispatcher, WtViewI2c);
    view_dispatcher_remove_view(app->dispatcher, WtViewSpi);
    view_dispatcher_remove_view(app->dispatcher, WtViewUart);
    view_dispatcher_remove_view(app->dispatcher, WtViewLogic);
    submenu_free(app->menu);
    text_input_free(app->text);
    view_free(app->v_i2c);
    view_free(app->v_spi);
    view_free(app->v_uart);
    view_free(app->v_logic);
    view_dispatcher_free(app->dispatcher);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
