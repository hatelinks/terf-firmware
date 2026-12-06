#include <gui/gui_i.h>
#include <gui/view.h>
#include <gui/elements.h>
#include <gui/canvas.h>
#include <furi.h>
#include <input/input.h>
#include <dolphin/dolphin.h>
#include <u8g2.h>
#include <stdio.h>
#include <string.h>

#include "desktop_view_main.h"

struct DesktopMainView {
    View* view;
    DesktopMainViewCallback callback;
    void* context;
    FuriTimer* poweroff_timer;
    bool dummy_mode;
    uint32_t back_last_press;
};

#define DESKTOP_MAIN_VIEW_POWEROFF_TIMEOUT 1300
/* Two Back presses inside this window open the Passport. Long enough to be
 * comfortable on the encoder's side key, short enough that two unrelated
 * presses do not trigger it. */
#define DESKTOP_MAIN_VIEW_DOUBLE_BACK_MS   400

static void desktop_main_poweroff_timer_callback(void* context) {
    DesktopMainView* main_view = context;
    main_view->callback(DesktopMainEventOpenPowerOff, main_view->context);
}

void desktop_main_set_callback(
    DesktopMainView* main_view,
    DesktopMainViewCallback callback,
    void* context) {
    furi_assert(main_view);
    furi_assert(callback);
    main_view->callback = callback;
    main_view->context = context;
}

View* desktop_main_get_view(DesktopMainView* main_view) {
    furi_assert(main_view);
    return main_view->view;
}

void desktop_main_set_status(DesktopMainView* main_view, const DesktopMainStatus* status) {
    furi_assert(main_view);
    furi_assert(status);
    bool changed = false;
    with_view_model(
        main_view->view,
        DesktopMainStatus * model,
        {
            changed = memcmp(model, status, sizeof(DesktopMainStatus)) != 0;
            if(changed) *model = *status;
        },
        changed);
}

/* Home screen palette. The background and the clock follow the UI theme;
 * the status chips keep their own colors so the states read the same on any
 * theme. */
#define HOME_COLOR_CHIP 0x15181C
#define HOME_COLOR_OFF  0x6B7280
#define HOME_COLOR_INFO 0x60A5FA
#define HOME_COLOR_GOOD 0x34D399
#define HOME_COLOR_WARN 0xFBBF24
#define HOME_COLOR_BAD  0xF87171

#define HOME_CHIP_Y      8
#define HOME_CHIP_HEIGHT 22
#define HOME_CHIP_GAP    6

static void desktop_main_draw_chip_box(Canvas* canvas, int32_t x, size_t width) {
    canvas_set_color_rgb(canvas, HOME_COLOR_CHIP);
    canvas_draw_rbox(canvas, x, HOME_CHIP_Y, width, HOME_CHIP_HEIGHT, 6);
}

/* Draws a labelled chip at x and returns the x of the next one. */
static int32_t desktop_main_draw_chip(Canvas* canvas, int32_t x, const char* label, uint32_t color) {
    const size_t width = canvas_string_width(canvas, label) + 16;
    desktop_main_draw_chip_box(canvas, x, width);
    canvas_set_color_rgb(canvas, color);
    canvas_draw_str(canvas, x + 8, HOME_CHIP_Y + 16, label);
    return x + width + HOME_CHIP_GAP;
}

static void desktop_main_draw_battery(Canvas* canvas, const DesktopMainStatus* status) {
    char text[8];
    snprintf(text, sizeof(text), "%u%%", status->battery > 100 ? 100 : status->battery);

    const uint32_t color = status->charging      ? HOME_COLOR_INFO :
                           status->battery > 50  ? HOME_COLOR_GOOD :
                           status->battery > 20  ? HOME_COLOR_WARN :
                                                   HOME_COLOR_BAD;
    const size_t text_width = canvas_string_width(canvas, text);
    const size_t width = 8 + 26 + 6 + text_width + 8;
    const int32_t x = CANVAS_NATIVE_WIDTH - 8 - width;

    desktop_main_draw_chip_box(canvas, x, width);
    canvas_set_color_rgb(canvas, color);
    /* Cell outline with the terminal on the right, filled to the charge. */
    canvas_draw_frame(canvas, x + 8, HOME_CHIP_Y + 5, 24, 12);
    canvas_draw_box(canvas, x + 32, HOME_CHIP_Y + 8, 2, 6);
    const size_t level = (size_t)(status->battery > 100 ? 100 : status->battery) * 20 / 100;
    if(level) canvas_draw_box(canvas, x + 10, HOME_CHIP_Y + 7, level, 8);
    canvas_draw_str(canvas, x + 8 + 26 + 6, HOME_CHIP_Y + 16, text);
}

static void desktop_main_draw_callback(Canvas* canvas, void* model) {
    const DesktopMainStatus* status = model;
    char time[8];
    snprintf(time, sizeof(time), "%02u:%02u", status->hour, status->minute);

    if(!canvas_is_native(canvas)) {
        /* No memory for the color canvas: plain clock on the mono one. */
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, time);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, status->date);
        return;
    }

    canvas_set_font(canvas, FontBatteryPercent);
    int32_t x = 8;
    x = desktop_main_draw_chip(
        canvas, x, "SD", status->sd_ok ? HOME_COLOR_GOOD : HOME_COLOR_BAD);
    x = desktop_main_draw_chip(
        canvas, x, "WiFi", status->wifi_on ? HOME_COLOR_INFO : HOME_COLOR_OFF);
    desktop_main_draw_chip(canvas, x, "BT", status->bt_on ? HOME_COLOR_INFO : HOME_COLOR_OFF);
    desktop_main_draw_battery(canvas, status);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_custom_u8g2_font(canvas, u8g2_font_logisoso62_tn);
    canvas_draw_str_aligned(
        canvas, CANVAS_NATIVE_WIDTH / 2, 122, AlignCenter, AlignBottom, time);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, CANVAS_NATIVE_WIDTH / 2, 152, AlignCenter, AlignBottom, status->date);
}

void desktop_main_set_dummy_mode_state(DesktopMainView* main_view, bool dummy_mode) {
    furi_assert(main_view);
    main_view->dummy_mode = dummy_mode;
}

bool desktop_main_input_callback(InputEvent* event, void* context) {
    furi_assert(event);
    furi_assert(context);

    DesktopMainView* main_view = context;

    if(main_view->dummy_mode == false) {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyOk) {
                main_view->callback(DesktopMainEventOpenMenu, main_view->context);
            } else if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventOpenLockMenu, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopMainEventOpenArchive, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopMainEventOpenFavoriteLeftShort, main_view->context);
            }
            // Right key short is handled by animation manager
        } else if(event->type == InputTypeLong) {
            if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventLock, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopMainEventOpenDebug, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopMainEventOpenFavoriteLeftLong, main_view->context);
            } else if(event->key == InputKeyRight) {
                main_view->callback(DesktopMainEventOpenFavoriteRightLong, main_view->context);
            } else if(event->key == InputKeyOk) {
                /* The scene owns the configurable Hold-OK action. Keeping the
                 * view policy-free also lets Control Center override the debug
                 * animation shortcut when the user explicitly selects it. */
                main_view->callback(DesktopMainEventOpenFavoriteOkLong, main_view->context);
            }
        }
    } else {
        if(event->type == InputTypeShort) {
            if(event->key == InputKeyOk) {
                main_view->callback(DesktopDummyEventOpenOk, main_view->context);
            } else if(event->key == InputKeyUp) {
                main_view->callback(DesktopMainEventOpenLockMenu, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopDummyEventOpenDown, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopDummyEventOpenLeft, main_view->context);
            }
            // Right key short is handled by animation manager
        } else if(event->type == InputTypeLong) {
            if(event->key == InputKeyOk) {
                // Not working in DummyMode
                // if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug)) {
                //     main_view->callback(DesktopAnimationEventNewIdleAnimation, main_view->context);
                // }
                main_view->callback(DesktopDummyEventOpenOkLong, main_view->context);
            } else if(event->key == InputKeyUp) {
                main_view->callback(DesktopDummyEventOpenUpLong, main_view->context);
            } else if(event->key == InputKeyDown) {
                main_view->callback(DesktopDummyEventOpenDownLong, main_view->context);
            } else if(event->key == InputKeyLeft) {
                main_view->callback(DesktopDummyEventOpenLeftLong, main_view->context);
            } else if(event->key == InputKeyRight) {
                main_view->callback(DesktopDummyEventOpenRightLong, main_view->context);
            }
        }
    }

    if(event->key == InputKeyBack) {
        if(event->type == InputTypePress) {
            furi_timer_start(main_view->poweroff_timer, DESKTOP_MAIN_VIEW_POWEROFF_TIMEOUT);
        } else if(event->type == InputTypeRelease) {
            furi_timer_stop(main_view->poweroff_timer);
        } else if(event->type == InputTypeShort) {
            const uint32_t now = furi_get_tick();
            const uint32_t elapsed = now - main_view->back_last_press;
            if(main_view->back_last_press &&
               elapsed <= furi_ms_to_ticks(DESKTOP_MAIN_VIEW_DOUBLE_BACK_MS)) {
                main_view->back_last_press = 0;
                main_view->callback(DesktopMainEventOpenPassport, main_view->context);
            } else {
                main_view->back_last_press = now;
            }
        }
    }

    return true;
}

DesktopMainView* desktop_main_alloc(void) {
    DesktopMainView* main_view = malloc(sizeof(DesktopMainView));

    main_view->view = view_alloc();
    view_allocate_model(main_view->view, ViewModelTypeLocking, sizeof(DesktopMainStatus));
    view_set_context(main_view->view, main_view);
    view_set_draw_callback(main_view->view, desktop_main_draw_callback);
    view_set_input_callback(main_view->view, desktop_main_input_callback);
    view_set_native(main_view->view, true);

    main_view->poweroff_timer =
        furi_timer_alloc(desktop_main_poweroff_timer_callback, FuriTimerTypeOnce, main_view);

    return main_view;
}

void desktop_main_free(DesktopMainView* main_view) {
    furi_assert(main_view);
    view_free(main_view->view);
    furi_timer_free(main_view->poweroff_timer);
    free(main_view);
}
