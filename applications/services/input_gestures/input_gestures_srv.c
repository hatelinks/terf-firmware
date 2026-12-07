/**
 * @file input_gestures_srv.c
 * Performs system gestures reported by the input driver and draws their hints.
 *
 *   Home ........ sends Back until no app, menu or app browser is open;
 *                 if an app still refuses to close, a second Home within a
 *                 few seconds restarts the device to the desktop
 *   Lock/Unlock . the driver already blocks input; this only shows a notice
 *   Screenshot .. last frame (without the hint) -> BMP files in /ext/screenshots
 *   Power off ... power service shutdown
 *
 * Hints are drawn by a GUI overlay as a banner at the bottom of the screen.
 */

#include <furi.h>
#include <furi_hal_rtc.h>
#include <furi_hal_power.h>
#include <gui/gui.h>
#include <input/input.h>
#include <input/input_gestures.h>
#include <loader/loader.h>
#include <momentum/settings.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

#include <stdio.h>
#include <string.h>

#define TAG "InputGestures"

#define SCREENSHOT_DIR       EXT_PATH("screenshots")
#define NOTICE_MS            1200U
#define LOOP_TIMEOUT_MS      100U
#define HOME_MAX_BACKS       12U
#define HOME_BACK_SPACING_MS 80U
#define HOME_SETTLE_MS       500U
#define HOME_CONFIRM_MS      6000U

#define FRAME_W 128U
#define FRAME_H 64U

typedef struct {
    FuriMutex* mutex;
    Gui* gui;
    FuriMessageQueue* queue;

    /* overlay state, guarded by mutex */
    InputGestureHint hint;
    uint32_t hint_arg;
    const char* notice;
    uint32_t notice_until;

    /* loader state, written from the loader pubsub callback */
    volatile bool menu_open;
    volatile bool browser_open;

    bool scroll_accel;

    /* tick of the last Home that left an app open, 0 = none */
    uint32_t home_stuck_at;
} InputGestures;

/* ---- overlay ------------------------------------------------------------- */

static void banner(Canvas* canvas, uint8_t height, const char* text) {
    uint8_t y = FRAME_H - height;
    canvas_set_font(canvas, FontSecondary);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 0, y, FRAME_W, height, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 0, y, FRAME_W, height, 3);
    canvas_draw_str_aligned(canvas, FRAME_W / 2, y + 7, AlignCenter, AlignCenter, text);
}

static void overlay_draw(Canvas* canvas, void* context) {
    InputGestures* app = context;
    if(furi_mutex_acquire(app->mutex, 0) != FuriStatusOk) return;

    if(app->notice) {
        banner(canvas, 14, app->notice);
    } else {
        switch(app->hint) {
        case InputGestureHintBackHeld:
            banner(canvas, 14, "Release=Long  Turn=L/R");
            break;
        case InputGestureHintLeftRight:
            banner(canvas, 14, "Turn wheel: Left/Right");
            break;
        case InputGestureHintChord:
            banner(canvas, 14, "Release: screenshot");
            break;
        case InputGestureHintPowerOff: {
            char text[24];
            uint32_t left_ms = app->hint_arg;
            uint32_t seconds = (left_ms + 999) / 1000;
            if(seconds > 3) seconds = 3;
            snprintf(text, sizeof(text), "Power off in %lu", (unsigned long)seconds);
            banner(canvas, 20, text);
            /* progress bar fills up as the hold continues */
            uint32_t total = 5000 - 1500;
            uint32_t done = total > left_ms ? total - left_ms : 0;
            uint8_t width = (uint8_t)((FRAME_W - 12) * done / total);
            canvas_draw_frame(canvas, 6, FRAME_H - 7, FRAME_W - 12, 4);
            canvas_draw_box(canvas, 6, FRAME_H - 7, width, 4);
            break;
        }
        case InputGestureHintNone:
        default:
            break;
        }
    }

    furi_mutex_release(app->mutex);
}

static void set_notice_for(InputGestures* app, const char* text, uint32_t ms) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->notice = text;
    app->notice_until = furi_get_tick() + furi_ms_to_ticks(ms);
    furi_mutex_release(app->mutex);
    gui_request_redraw(app->gui);
}

static void set_notice(InputGestures* app, const char* text) {
    set_notice_for(app, text, NOTICE_MS);
}

static void expire_notice(InputGestures* app) {
    bool changed = false;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->notice && (int32_t)(furi_get_tick() - app->notice_until) >= 0) {
        app->notice = NULL;
        changed = true;
    }
    furi_mutex_release(app->mutex);
    if(changed) gui_request_redraw(app->gui);
}

/* ---- actions ------------------------------------------------------------- */

static void inject_back(FuriPubSub* input, uint32_t sequence) {
    InputEvent event = {
        .sequence_source = INPUT_SEQUENCE_SOURCE_SOFTWARE,
        .sequence_counter = sequence,
        .key = InputKeyBack,
    };
    event.type = InputTypePress;
    furi_pubsub_publish(input, &event);
    event.type = InputTypeShort;
    furi_pubsub_publish(input, &event);
    event.type = InputTypeRelease;
    furi_pubsub_publish(input, &event);
}

/* Flipper apps cannot be closed from outside, so "home" walks back the way a
 * user would: Back until the loader reports nothing open. An app that still
 * holds the loader after that ignores Back. The only exit no app can block is
 * a restart, which lands on the desktop; it needs a second Home so that an
 * app showing an exit prompt is not restarted by one stray double tap. */
static void go_home(InputGestures* app) {
    Loader* loader = furi_record_open(RECORD_LOADER);
    const uint32_t now = furi_get_tick();
    const bool confirmed = app->home_stuck_at &&
                           (now - app->home_stuck_at) < furi_ms_to_ticks(HOME_CONFIRM_MS) &&
                           loader_is_locked(loader);
    if(confirmed) {
        furi_record_close(RECORD_LOADER);
        FURI_LOG_W(TAG, "App ignores Back, restarting to the desktop");
        set_notice(app, "Restarting...");
        furi_delay_ms(400);
        furi_hal_power_reset();
    }

    FuriPubSub* input = furi_record_open(RECORD_INPUT_EVENTS);
    for(uint32_t i = 0; i < HOME_MAX_BACKS; i++) {
        if(!loader_is_locked(loader) && !app->menu_open && !app->browser_open) break;
        inject_back(input, 0x3FFF0000u + i);
        furi_delay_ms(HOME_BACK_SPACING_MS);
    }
    furi_delay_ms(HOME_SETTLE_MS);
    const bool stuck = loader_is_locked(loader);
    furi_record_close(RECORD_INPUT_EVENTS);
    furi_record_close(RECORD_LOADER);

    if(stuck) {
        app->home_stuck_at = furi_get_tick();
        if(!app->home_stuck_at) app->home_stuck_at = 1;
        set_notice_for(app, "Stuck? Back x2 = restart", HOME_CONFIRM_MS);
    } else {
        app->home_stuck_at = 0;
    }
}

static void put_le16(uint8_t* p, uint16_t v) {
    p[0] = v & 0xFF;
    p[1] = v >> 8;
}

static void put_le32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++) p[i] = (v >> (8 * i)) & 0xFF;
}

/* 1-bit BMP, palette = screen colors (black background, orange pixels). */
static bool write_bmp(File* file, const uint8_t* frame) {
    const uint32_t row_bytes = FRAME_W / 8; /* 16, already 4-byte aligned */
    const uint32_t data_offset = 14 + 40 + 8;
    uint8_t header[14 + 40 + 8] = {0};

    header[0] = 'B';
    header[1] = 'M';
    put_le32(header + 2, data_offset + row_bytes * FRAME_H);
    put_le32(header + 10, data_offset);
    put_le32(header + 14, 40);
    put_le32(header + 18, FRAME_W);
    put_le32(header + 22, FRAME_H); /* bottom-up rows */
    put_le16(header + 26, 1);
    put_le16(header + 28, 1);
    put_le32(header + 34, row_bytes * FRAME_H);
    put_le32(header + 46, 2);
    /* palette: B, G, R, 0 */
    header[54 + 4 + 0] = 0x00;
    header[54 + 4 + 1] = 0xB4;
    header[54 + 4 + 2] = 0xFF;

    if(storage_file_write(file, header, sizeof(header)) != sizeof(header)) return false;

    uint8_t row[FRAME_W / 8];
    for(int32_t y = FRAME_H - 1; y >= 0; y--) {
        memset(row, 0, sizeof(row));
        for(uint32_t x = 0; x < FRAME_W; x++) {
            /* canvas page layout: byte = 8 vertical pixels, LSB on top */
            bool on = frame[(y / 8) * FRAME_W + x] & (1u << (y % 8));
            if(on) row[x / 8] |= 0x80u >> (x % 8);
        }
        if(storage_file_write(file, row, sizeof(row)) != sizeof(row)) return false;
    }
    return true;
}

/* 24-bit BMP of a native color frame (RGB565, bytes swapped). */
static bool write_bmp_native(File* file, const uint16_t* frame) {
    const uint32_t row_bytes = CANVAS_NATIVE_WIDTH * 3; /* 960, 4-byte aligned */
    const uint32_t data_offset = 14 + 40;
    uint8_t header[14 + 40] = {0};

    header[0] = 'B';
    header[1] = 'M';
    put_le32(header + 2, data_offset + row_bytes * CANVAS_NATIVE_HEIGHT);
    put_le32(header + 10, data_offset);
    put_le32(header + 14, 40);
    put_le32(header + 18, CANVAS_NATIVE_WIDTH);
    put_le32(header + 22, CANVAS_NATIVE_HEIGHT); /* bottom-up rows */
    put_le16(header + 26, 1);
    put_le16(header + 28, 24);
    put_le32(header + 34, row_bytes * CANVAS_NATIVE_HEIGHT);

    if(storage_file_write(file, header, sizeof(header)) != sizeof(header)) return false;

    uint8_t* row = malloc(row_bytes);
    bool ok = true;
    for(int32_t y = CANVAS_NATIVE_HEIGHT - 1; ok && y >= 0; y--) {
        const uint16_t* src = &frame[y * CANVAS_NATIVE_WIDTH];
        for(uint32_t x = 0; x < CANVAS_NATIVE_WIDTH; x++) {
            const uint16_t v = (uint16_t)((src[x] << 8) | (src[x] >> 8));
            const uint8_t r = (v >> 11) & 0x1F;
            const uint8_t g = (v >> 5) & 0x3F;
            const uint8_t b = v & 0x1F;
            row[x * 3 + 0] = (uint8_t)((b << 3) | (b >> 2));
            row[x * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
            row[x * 3 + 2] = (uint8_t)((r << 3) | (r >> 2));
        }
        ok = storage_file_write(file, row, row_bytes) == row_bytes;
    }
    free(row);
    return ok;
}

static void take_screenshot(InputGestures* app) {
    size_t size = gui_get_framebuffer_size(app->gui);
    if(size < FRAME_W * FRAME_H / 8) {
        set_notice(app, "Screenshot failed");
        return;
    }
    uint8_t* frame = malloc(size);
    uint16_t* native_frame = NULL;
    if(!gui_get_frame_snapshot(app->gui, frame, size)) {
        /* No mono frame: the screen is drawn on the color canvas. */
        native_frame = malloc(CANVAS_NATIVE_WIDTH * CANVAS_NATIVE_HEIGHT * sizeof(uint16_t));
        if(!gui_get_native_snapshot(app->gui, native_frame)) {
            free(native_frame);
            free(frame);
            set_notice(app, "Screenshot failed");
            return;
        }
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = false;
    if(storage_sd_status(storage) == FSE_OK) {
        storage_simply_mkdir(storage, SCREENSHOT_DIR);

        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        char path[80];
        for(uint32_t n = 0; n < 100; n++) {
            snprintf(
                path,
                sizeof(path),
                SCREENSHOT_DIR "/%04u%02u%02u-%02u%02u%02u%s%.0lu.bmp",
                dt.year,
                dt.month,
                dt.day,
                dt.hour,
                dt.minute,
                dt.second,
                n ? "-" : "",
                (unsigned long)n);
            if(!storage_file_exists(storage, path)) break;
        }

        File* file = storage_file_alloc(storage);
        if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            ok = native_frame ? write_bmp_native(file, native_frame) : write_bmp(file, frame);
        }
        storage_file_close(file);
        storage_file_free(file);
        if(ok) FURI_LOG_I(TAG, "Screenshot %s", path);
    }
    furi_record_close(RECORD_STORAGE);
    free(native_frame);
    free(frame);

    set_notice(app, ok ? "Screenshot saved" : "Screenshot: no SD");
}

static void handle_action(InputGestures* app, InputGestureAction action) {
    switch(action) {
    case InputGestureActionHome:
        go_home(app);
        break;
    case InputGestureActionLock:
        set_notice(app, "Buttons locked");
        break;
    case InputGestureActionUnlock:
        set_notice(app, "Unlocked");
        break;
    case InputGestureActionLockedNotice:
        set_notice(app, "Locked: Back x3");
        break;
    case InputGestureActionScreenshot:
        take_screenshot(app);
        break;
    case InputGestureActionPowerOff: {
        Power* power = furi_record_open(RECORD_POWER);
        power_off(power);
        furi_record_close(RECORD_POWER);
        break;
    }
    }
}

/* ---- callbacks ----------------------------------------------------------- */

static void gesture_callback(const void* message, void* context) {
    InputGestures* app = context;
    const InputGestureEvent* event = message;

    if(event->type == InputGestureEventTypeHint) {
        /* Hints are applied right here: they only touch the overlay state. */
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->hint = event->hint;
        app->hint_arg = event->arg;
        furi_mutex_release(app->mutex);
        gui_request_redraw(app->gui);
    } else {
        /* Actions may block (SD, loader): run them on the service thread. */
        furi_message_queue_put(app->queue, event, 0);
    }
}

static void loader_callback(const void* message, void* context) {
    InputGestures* app = context;
    const LoaderEvent* event = message;
    switch(event->type) {
    case LoaderEventTypeMenuOpened:
        app->menu_open = true;
        break;
    case LoaderEventTypeMenuClosed:
        app->menu_open = false;
        break;
    case LoaderEventTypeApplicationsBrowserOpened:
        app->browser_open = true;
        break;
    case LoaderEventTypeApplicationsBrowserClosed:
        app->browser_open = false;
        break;
    default:
        break;
    }
}

/* ---- service ------------------------------------------------------------- */

int32_t input_gestures_srv(void* p) {
    UNUSED(p);

    InputGestures* app = malloc(sizeof(InputGestures));
    memset(app, 0, sizeof(InputGestures));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(8, sizeof(InputGestureEvent));
    app->gui = furi_record_open(RECORD_GUI);

    app->scroll_accel = momentum_settings.scroll_accel;
    input_gestures_set_scroll_accel(app->scroll_accel);

    Loader* loader = furi_record_open(RECORD_LOADER);
    furi_pubsub_subscribe(loader_get_pubsub(loader), loader_callback, app);

    FuriPubSub* gestures = furi_record_open(RECORD_INPUT_GESTURES);
    furi_pubsub_subscribe(gestures, gesture_callback, app);

    gui_set_overlay_callback(app->gui, overlay_draw, app);
    FURI_LOG_I(TAG, "Started");

    InputGestureEvent event;
    while(true) {
        if(furi_message_queue_get(app->queue, &event, LOOP_TIMEOUT_MS) == FuriStatusOk) {
            handle_action(app, event.action);
        }
        expire_notice(app);

        /* Follow the Momentum setting without needing a callback from it. */
        if(momentum_settings.scroll_accel != app->scroll_accel) {
            app->scroll_accel = momentum_settings.scroll_accel;
            input_gestures_set_scroll_accel(app->scroll_accel);
        }
    }

    return 0;
}
