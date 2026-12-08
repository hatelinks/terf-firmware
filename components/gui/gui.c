#include "gui_i.h"
#include "boot_console.h"
#include <string.h>
#include <assets_icons.h>
#include <momentum/settings.h>
#include <furi_hal_region.h>

#define TAG "GuiSrv"

ViewPort* gui_view_port_find_enabled(ViewPortArray_t array) {
    // Iterating backward
    ViewPortArray_it_t it;
    ViewPortArray_it_last(it, array);
    while(!ViewPortArray_end_p(it)) {
        ViewPort* view_port = *ViewPortArray_ref(it);
        if(view_port_is_enabled(view_port)) {
            return view_port;
        }
        ViewPortArray_previous(it);
    }
    return NULL;
}

size_t gui_active_view_port_count(Gui* gui, GuiLayer layer) {
    furi_assert(gui);
    furi_check(layer < GuiLayerMAX);
    size_t ret = 0;

    gui_lock(gui);
    ViewPortArray_it_t it;
    ViewPortArray_it_last(it, gui->layers[layer]);
    while(!ViewPortArray_end_p(it)) {
        ViewPort* view_port = *ViewPortArray_ref(it);
        if(view_port_is_enabled(view_port)) {
            ret++;
        }
        ViewPortArray_previous(it);
    }
    gui_unlock(gui);

    return ret;
}

void gui_boot_console_finish(void) {
    boot_console_finish();
    if(furi_record_exists(RECORD_GUI)) {
        Gui* gui = furi_record_open(RECORD_GUI);
        gui_update(gui);
        furi_record_close(RECORD_GUI);
    }
}

void gui_update(Gui* gui) {
    furi_assert(gui);
    if(!gui->direct_draw) furi_thread_flags_set(gui->thread_id, GUI_THREAD_FLAG_DRAW);
}

void gui_input_events_callback(const void* value, void* ctx) {
    furi_assert(value);
    furi_assert(ctx);

    Gui* gui = ctx;

    furi_message_queue_put(gui->input_queue, value, FuriWaitForever);
    furi_thread_flags_set(gui->thread_id, GUI_THREAD_FLAG_INPUT);
}

// Only Fullscreen supports vertical display for now
static bool gui_redraw_fs(Gui* gui) {
    canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    canvas_frame_set(gui->canvas, 0, 0, GUI_DISPLAY_WIDTH, GUI_DISPLAY_HEIGHT);
    ViewPort* view_port = gui_view_port_find_enabled(gui->layers[GuiLayerFullscreen]);
    if(view_port) {
        view_port_draw(view_port, gui->canvas);
        return true;
    } else {
        return false;
    }
}

static void gui_redraw_status_bar(Gui* gui, bool need_attention) {
    if(gui->hide_statusbar_count > 0) return;

    ViewPortArray_it_t it;
    uint8_t left_used = 0;
    uint8_t right_used = 0;
    uint8_t width;

    if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient)) {
        canvas_set_orientation(gui->canvas, CanvasOrientationHorizontalFlip);
    } else {
        canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    }

    canvas_frame_set(
        gui->canvas, GUI_STATUS_BAR_X, GUI_STATUS_BAR_Y, GUI_DISPLAY_WIDTH, GUI_STATUS_BAR_HEIGHT);

    /* for support black theme - paint white area and
     * draw icon with transparent white color
     */
    if(momentum_settings.bar_background) {
        canvas_set_color(gui->canvas, ColorWhite);
        canvas_draw_box(gui->canvas, 1, 1, 9, 7);
        canvas_draw_box(gui->canvas, 7, 3, 58, 6);
        canvas_draw_box(gui->canvas, 61, 1, 32, 7);
        canvas_draw_box(gui->canvas, 89, 3, 38, 6);
        canvas_set_color(gui->canvas, ColorBlack);
        canvas_set_bitmap_mode(gui->canvas, 1);
        canvas_draw_icon(gui->canvas, 0, 0, &I_Background_128x11);
    } else {
        canvas_set_color(gui->canvas, ColorBlack);
    }
    canvas_set_bitmap_mode(gui->canvas, 0);

    // Right side
    uint8_t x = GUI_DISPLAY_WIDTH - 1;
    ViewPortArray_it(it, gui->layers[GuiLayerStatusBarRight]);
    while(!ViewPortArray_end_p(it) && right_used < GUI_STATUS_BAR_WIDTH) {
        ViewPort* view_port = *ViewPortArray_ref(it);
        if(view_port_is_enabled(view_port)) {
            width = view_port_get_width(view_port);
            if(!width) width = 8;
            // Recalculate next position
            right_used += (width + 2);
            x -= (width + 2);
            // Prepare work area background
            canvas_frame_set(
                gui->canvas,
                x - 1,
                GUI_STATUS_BAR_Y + 1,
                width + 2,
                GUI_STATUS_BAR_WORKAREA_HEIGHT + 2);
            if(momentum_settings.bar_borders) {
                canvas_set_color(gui->canvas, ColorWhite);
                canvas_draw_box(
                    gui->canvas, -1, 0, canvas_width(gui->canvas) + 1, canvas_height(gui->canvas));
            }
            canvas_set_color(gui->canvas, ColorBlack);
            // ViewPort draw
            canvas_frame_set(
                gui->canvas,
                x - momentum_settings.bar_borders,
                GUI_STATUS_BAR_Y + 2,
                width,
                GUI_STATUS_BAR_WORKAREA_HEIGHT);
            view_port_draw(view_port, gui->canvas);
        }
        ViewPortArray_next(it);
    }
    // Draw frame around icons on the right
    if(right_used) {
        canvas_frame_set(
            gui->canvas,
            GUI_DISPLAY_WIDTH - 4 - right_used,
            GUI_STATUS_BAR_Y,
            right_used + 4,
            GUI_STATUS_BAR_HEIGHT);
        if(momentum_settings.bar_borders) {
            canvas_set_color(gui->canvas, ColorBlack);
            canvas_draw_rframe(
                gui->canvas, 0, 0, canvas_width(gui->canvas), canvas_height(gui->canvas), 1);
            canvas_draw_line(
                gui->canvas,
                canvas_width(gui->canvas) - 2,
                1,
                canvas_width(gui->canvas) - 2,
                canvas_height(gui->canvas) - 2);
            canvas_draw_line(
                gui->canvas,
                1,
                canvas_height(gui->canvas) - 2,
                canvas_width(gui->canvas) - 2,
                canvas_height(gui->canvas) - 2);
        }
    }

    // Left side
    if(momentum_settings.status_icons) {
        x = 2;
        ViewPortArray_it(it, gui->layers[GuiLayerStatusBarLeft]);
        while(!ViewPortArray_end_p(it) && (right_used + left_used) < GUI_STATUS_BAR_WIDTH) {
            ViewPort* view_port = *ViewPortArray_ref(it);
            if(view_port_is_enabled(view_port)) {
                width = view_port_get_width(view_port);
                if(!width) width = 8;
                // Prepare work area background
                canvas_frame_set(
                    gui->canvas,
                    x - 1,
                    GUI_STATUS_BAR_Y + 1,
                    width + 2,
                    GUI_STATUS_BAR_WORKAREA_HEIGHT + 2);
                if(momentum_settings.bar_borders) {
                    canvas_set_color(gui->canvas, ColorWhite);
                    canvas_draw_box(
                        gui->canvas, 0, 0, canvas_width(gui->canvas), canvas_height(gui->canvas));
                }
                canvas_set_color(gui->canvas, ColorBlack);
                // ViewPort draw
                canvas_frame_set(
                    gui->canvas, x, GUI_STATUS_BAR_Y + 2, width, GUI_STATUS_BAR_WORKAREA_HEIGHT);
                view_port_draw(view_port, gui->canvas);
                // Recalculate next position
                left_used += (width + 2);
                x += (width + 2);
            }
            ViewPortArray_next(it);
        }
        // Extra notification
        if(need_attention) {
            width = icon_get_width(&I_Hidden_window_9x8);
            // Prepare work area background
            canvas_frame_set(
                gui->canvas,
                x - 1,
                GUI_STATUS_BAR_Y + 1,
                width + 2,
                GUI_STATUS_BAR_WORKAREA_HEIGHT + 2);
            if(momentum_settings.bar_borders) {
                canvas_set_color(gui->canvas, ColorWhite);
                canvas_draw_box(
                    gui->canvas, 0, 0, canvas_width(gui->canvas), canvas_height(gui->canvas));
            }
            canvas_set_color(gui->canvas, ColorBlack);
            // Draw Icon
            canvas_frame_set(
                gui->canvas, x, GUI_STATUS_BAR_Y + 2, width, GUI_STATUS_BAR_WORKAREA_HEIGHT);
            canvas_draw_icon(gui->canvas, 0, 0, &I_Hidden_window_9x8);
            // Recalculate next position
            left_used += (width + 2);
            x += (width + 2);
        }
        // Draw frame around icons on the left
        if(left_used) {
            canvas_frame_set(gui->canvas, 0, 0, left_used + 3, GUI_STATUS_BAR_HEIGHT);
            if(momentum_settings.bar_borders) {
                canvas_draw_rframe(
                    gui->canvas, 0, 0, canvas_width(gui->canvas), canvas_height(gui->canvas), 1);
                canvas_draw_line(
                    gui->canvas,
                    canvas_width(gui->canvas) - 2,
                    1,
                    canvas_width(gui->canvas) - 2,
                    canvas_height(gui->canvas) - 2);
                canvas_draw_line(
                    gui->canvas,
                    1,
                    canvas_height(gui->canvas) - 2,
                    canvas_width(gui->canvas) - 2,
                    canvas_height(gui->canvas) - 2);
            }
        }
    }
}

static bool gui_redraw_window(Gui* gui) {
    canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    canvas_frame_set(gui->canvas, GUI_WINDOW_X, GUI_WINDOW_Y, GUI_WINDOW_WIDTH, GUI_WINDOW_HEIGHT);
    ViewPort* view_port = gui_view_port_find_enabled(gui->layers[GuiLayerWindow]);
    if(view_port) {
        view_port_draw(view_port, gui->canvas);
        return true;
    }
    return false;
}

static bool gui_redraw_desktop(Gui* gui) {
    canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    canvas_frame_set(gui->canvas, 0, 0, GUI_DISPLAY_WIDTH, GUI_DISPLAY_HEIGHT);
    ViewPort* view_port = gui_view_port_find_enabled(gui->layers[GuiLayerDesktop]);
    if(view_port) {
        view_port_draw(view_port, gui->canvas);
        return true;
    }

    return false;
}

static void gui_redraw_overlay(Gui* gui) {
    size_t size = canvas_get_buffer_size(gui->canvas);
    if(!gui->snapshot) {
        gui->snapshot = malloc(size);
        gui->snapshot_size = size;
    }
    memcpy(gui->snapshot, canvas_get_buffer(gui->canvas), gui->snapshot_size);

    if(!gui->overlay_callback) return;
    canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    canvas_frame_set(gui->canvas, 0, 0, GUI_DISPLAY_WIDTH, GUI_DISPLAY_HEIGHT);
    gui->overlay_callback(gui->canvas, gui->overlay_context);
}

/* The view port that would cover the screen, if it asks for the native
 * canvas. A native view port owns the whole panel. */
static ViewPort* gui_native_view_port(Gui* gui) {
    ViewPort* view_port = NULL;
    if(gui_is_lockdown(gui)) {
        view_port = gui_view_port_find_enabled(gui->layers[GuiLayerDesktop]);
    } else {
        view_port = gui_view_port_find_enabled(gui->layers[GuiLayerFullscreen]);
        if(!view_port) view_port = gui_view_port_find_enabled(gui->layers[GuiLayerWindow]);
        if(!view_port) view_port = gui_view_port_find_enabled(gui->layers[GuiLayerDesktop]);
    }
    return (view_port && view_port_is_native(view_port)) ? view_port : NULL;
}

static void gui_redraw_native(Gui* gui, ViewPort* view_port, bool overlay) {
    canvas_reset(gui->canvas);
    canvas_frame_set(gui->canvas, 0, 0, CANVAS_NATIVE_WIDTH, CANVAS_NATIVE_HEIGHT);
    view_port_draw(view_port, gui->canvas);

    if(overlay && gui->overlay_callback) {
        /* The overlay is laid out for 128x64. */
        canvas_frame_set_compat(gui->canvas);
        canvas_set_color(gui->canvas, ColorBlack);
        canvas_set_font(gui->canvas, FontSecondary);
        gui->overlay_callback(gui->canvas, gui->overlay_context);
    }
}

/* While an app holds full transmit power, mark it in the top-right corner of
 * every frame: full-screen apps hide the status bar and its icon. */
static void gui_redraw_tx_boost(Gui* gui, bool native) {
    if(!furi_hal_region_tx_boost_active()) return;
    if(native) {
        canvas_frame_set_compat(gui->canvas);
    } else {
        canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
        canvas_frame_set(gui->canvas, 0, 0, GUI_DISPLAY_WIDTH, GUI_DISPLAY_HEIGHT);
    }
    const int32_t x = GUI_DISPLAY_WIDTH - 11;
    canvas_set_color(gui->canvas, ColorWhite);
    canvas_draw_box(gui->canvas, x - 1, 0, 12, 10);
    canvas_set_color(gui->canvas, ColorBlack);
    canvas_draw_frame(gui->canvas, x - 1, 0, 12, 10);
    /* Antenna mast with an up arrow, as in the status bar icon. */
    canvas_draw_line(gui->canvas, x + 2, 3, x + 2, 8);
    canvas_draw_line(gui->canvas, x + 0, 1, x + 2, 3);
    canvas_draw_line(gui->canvas, x + 4, 1, x + 2, 3);
    canvas_draw_line(gui->canvas, x + 7, 2, x + 7, 8);
    canvas_draw_line(gui->canvas, x + 5, 4, x + 7, 2);
    canvas_draw_line(gui->canvas, x + 7, 2, x + 9, 4);
}

static void gui_redraw(Gui* gui) {
    furi_assert(gui);
    gui_lock(gui);

    do {
        if(gui->direct_draw) break;
        /* The boot console owns the screen until the system is up. */
        if(boot_console_is_active()) break;

        ViewPort* native_view_port = gui_native_view_port(gui);
        gui->native_frame = canvas_set_native(gui->canvas, native_view_port != NULL);
        if(gui->native_frame) {
            gui_redraw_native(gui, native_view_port, true);
            gui_redraw_tx_boost(gui, true);
            canvas_commit(gui->canvas);
            break;
        }

        canvas_reset(gui->canvas);

        if(gui_is_lockdown(gui)) {
            gui_redraw_desktop(gui);
            bool need_attention =
                (gui_view_port_find_enabled(gui->layers[GuiLayerWindow]) != 0 ||
                 gui_view_port_find_enabled(gui->layers[GuiLayerFullscreen]) != 0);
            if(!gui->status_bar_hidden && momentum_settings.lockscreen_statusbar) {
                gui_redraw_status_bar(gui, need_attention);
            }
        } else {
            if(!gui_redraw_fs(gui)) {
                if(!gui_redraw_window(gui)) {
                    gui_redraw_desktop(gui);
                }
                if(!gui->status_bar_hidden) gui_redraw_status_bar(gui, false);
            }
        }

        gui_redraw_overlay(gui);
        gui_redraw_tx_boost(gui, false);
        canvas_commit(gui->canvas);
    } while(false);

    gui_unlock(gui);
}

static void gui_input(Gui* gui, InputEvent* input_event) {
    furi_assert(gui);
    furi_assert(input_event);

    // Check input complementarity
    uint8_t key_bit = (1 << input_event->key);
    if(input_event->type == InputTypeRelease) {
        gui->ongoing_input &= ~key_bit;
    } else if(input_event->type == InputTypePress) {
        gui->ongoing_input |= key_bit;
    } else if(!(gui->ongoing_input & key_bit)) {
        FURI_LOG_D(
            TAG,
            "non-complementary input, discarding key: %s type: %s, sequence: %p",
            input_get_key_name(input_event->key),
            input_get_type_name(input_event->type),
            (void*)input_event->sequence);
        return;
    }

    gui_lock(gui);

    do {
        if(gui->direct_draw && !gui->ongoing_input_view_port) {
            break;
        }

        ViewPort* view_port = NULL;

        if(gui_is_lockdown(gui)) {
            view_port = gui_view_port_find_enabled(gui->layers[GuiLayerDesktop]);
        } else {
            view_port = gui_view_port_find_enabled(gui->layers[GuiLayerFullscreen]);
            if(!view_port) view_port = gui_view_port_find_enabled(gui->layers[GuiLayerWindow]);
            if(!view_port) view_port = gui_view_port_find_enabled(gui->layers[GuiLayerDesktop]);
        }

        if(!(gui->ongoing_input & ~key_bit) && input_event->type == InputTypePress) {
            gui->ongoing_input_view_port = view_port;
        }

        if(view_port && view_port == gui->ongoing_input_view_port) {
            view_port_input(view_port, input_event);
        } else if(gui->ongoing_input_view_port && input_event->type == InputTypeRelease) {
            FURI_LOG_D(
                TAG,
                "ViewPort changed while key press %p -> %p. Sending key: %s, type: %s, sequence: %p to previous view port",
                gui->ongoing_input_view_port,
                view_port,
                input_get_key_name(input_event->key),
                input_get_type_name(input_event->type),
                (void*)input_event->sequence);
            view_port_input(gui->ongoing_input_view_port, input_event);
        } else {
            FURI_LOG_D(
                TAG,
                "ViewPort changed while key press %p -> %p. Discarding key: %s, type: %s, sequence: %p",
                gui->ongoing_input_view_port,
                view_port,
                input_get_key_name(input_event->key),
                input_get_type_name(input_event->type),
                (void*)input_event->sequence);
        }
    } while(false);

    gui_unlock(gui);
}

void gui_lock(Gui* gui) {
    furi_assert(gui);
    furi_check(furi_mutex_acquire(gui->mutex, FuriWaitForever) == FuriStatusOk);
}

void gui_unlock(Gui* gui) {
    furi_assert(gui);
    furi_check(furi_mutex_release(gui->mutex) == FuriStatusOk);
}

void gui_add_view_port(Gui* gui, ViewPort* view_port, GuiLayer layer) {
    furi_check(gui);
    furi_check(view_port);
    furi_check(layer < GuiLayerMAX);

    // Only fullscreen supports Vertical orientation for now
    ViewPortOrientation view_port_orientation = view_port_get_orientation(view_port);
    furi_check(
        (layer == GuiLayerFullscreen) ||
        ((view_port_orientation != ViewPortOrientationVertical) &&
         (view_port_orientation != ViewPortOrientationVerticalFlip)));

    gui_lock(gui);
    // Verify that view port is not yet added
    ViewPortArray_it_t it;
    for(size_t i = 0; i < GuiLayerMAX; i++) {
        ViewPortArray_it(it, gui->layers[i]);
        while(!ViewPortArray_end_p(it)) {
            furi_assert(*ViewPortArray_ref(it) != view_port);
            ViewPortArray_next(it);
        }
    }
    // Add view port and link with gui
    ViewPortArray_push_back(gui->layers[layer], view_port);
    view_port_gui_set(view_port, gui);
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

void gui_remove_view_port(Gui* gui, ViewPort* view_port) {
    furi_check(gui);
    furi_check(view_port);

    gui_lock(gui);
    view_port_gui_set(view_port, NULL);
    ViewPortArray_it_t it;
    for(size_t i = 0; i < GuiLayerMAX; i++) {
        ViewPortArray_it(it, gui->layers[i]);
        while(!ViewPortArray_end_p(it)) {
            if(*ViewPortArray_ref(it) == view_port) {
                ViewPortArray_remove(gui->layers[i], it);
            } else {
                ViewPortArray_next(it);
            }
        }
    }
    if(gui->ongoing_input_view_port == view_port) {
        gui->ongoing_input_view_port = NULL;
    }
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

void gui_set_status_bar_hidden(Gui* gui, bool hidden) {
    furi_check(gui);

    gui_lock(gui);
    gui->status_bar_hidden = hidden;
    gui_unlock(gui);

    gui_update(gui);
}

void gui_view_port_send_to_front(Gui* gui, ViewPort* view_port) {
    furi_check(gui);
    furi_check(view_port);

    gui_lock(gui);
    // Remove
    GuiLayer layer = GuiLayerMAX;
    ViewPortArray_it_t it;
    for(size_t i = 0; i < GuiLayerMAX; i++) {
        ViewPortArray_it(it, gui->layers[i]);
        while(!ViewPortArray_end_p(it)) {
            if(*ViewPortArray_ref(it) == view_port) {
                ViewPortArray_remove(gui->layers[i], it);
                furi_check(layer == GuiLayerMAX);
                layer = i;
            } else {
                ViewPortArray_next(it);
            }
        }
    }
    furi_check(layer != GuiLayerMAX);
    // Return to the top
    ViewPortArray_push_back(gui->layers[layer], view_port);
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

void gui_view_port_send_to_back(Gui* gui, ViewPort* view_port) {
    furi_assert(gui);
    furi_assert(view_port);

    gui_lock(gui);
    // Remove
    GuiLayer layer = GuiLayerMAX;
    ViewPortArray_it_t it;
    for(size_t i = 0; i < GuiLayerMAX; i++) {
        ViewPortArray_it(it, gui->layers[i]);
        while(!ViewPortArray_end_p(it)) {
            if(*ViewPortArray_ref(it) == view_port) {
                ViewPortArray_remove(gui->layers[i], it);
                furi_assert(layer == GuiLayerMAX);
                layer = i;
            } else {
                ViewPortArray_next(it);
            }
        }
    }
    furi_assert(layer != GuiLayerMAX);
    // Return to the top
    ViewPortArray_push_at(gui->layers[layer], 0, view_port);
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

void gui_add_framebuffer_callback(Gui* gui, GuiCanvasCommitCallback callback, void* context) {
    furi_check(gui);

    canvas_add_framebuffer_callback(gui->canvas, callback, context);

    // Request redraw
    gui_update(gui);
}

void gui_remove_framebuffer_callback(Gui* gui, GuiCanvasCommitCallback callback, void* context) {
    furi_check(gui);

    canvas_remove_framebuffer_callback(gui->canvas, callback, context);
}

size_t gui_get_framebuffer_size(const Gui* gui) {
    furi_check(gui);

    return canvas_get_buffer_size(gui->canvas);
}

void gui_set_overlay_callback(Gui* gui, GuiOverlayDrawCallback callback, void* context) {
    furi_check(gui);
    gui_lock(gui);
    gui->overlay_callback = callback;
    gui->overlay_context = context;
    gui_unlock(gui);
    gui_update(gui);
}

void gui_request_redraw(Gui* gui) {
    furi_check(gui);
    gui_update(gui);
}

bool gui_get_frame_snapshot(Gui* gui, uint8_t* buffer, size_t size) {
    furi_check(gui);
    furi_check(buffer);
    bool copied = false;
    gui_lock(gui);
    if(!gui->native_frame && gui->snapshot && size >= gui->snapshot_size) {
        memcpy(buffer, gui->snapshot, gui->snapshot_size);
        copied = true;
    }
    gui_unlock(gui);
    return copied;
}

bool gui_get_native_snapshot(Gui* gui, uint16_t* buffer) {
    furi_check(gui);
    furi_check(buffer);
    bool drawn = false;
    gui_lock(gui);
    ViewPort* view_port = gui->direct_draw ? NULL : gui_native_view_port(gui);
    if(view_port && gui->native_frame && canvas_set_native_target(gui->canvas, buffer)) {
        gui_redraw_native(gui, view_port, false);
        canvas_set_native(gui->canvas, false);
        drawn = true;
    }
    gui_unlock(gui);
    /* The canvas lost track of the panel content. */
    if(drawn) gui_update(gui);
    return drawn;
}

void gui_set_lockdown(Gui* gui, bool lockdown) {
    furi_check(gui);

    gui_lock(gui);
    gui->lockdown = lockdown;
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

void gui_set_lockdown_inhibit(Gui* gui, bool inhibit) {
    furi_check(gui);

    gui_lock(gui);
    gui->lockdown_inhibit = inhibit;
    gui_unlock(gui);

    // Request redraw
    gui_update(gui);
}

bool gui_is_lockdown(const Gui* gui) {
    furi_check(gui);

    return gui->lockdown && !gui->lockdown_inhibit;
}

void gui_set_hide_statusbar(Gui* gui, bool hidden) {
    furi_assert(gui);

    gui_lock(gui);
    if(hidden) {
        gui->hide_statusbar_count++;
    } else {
        gui->hide_statusbar_count--;
    }
    gui_unlock(gui);

    gui_update(gui);
}

Canvas* gui_direct_draw_acquire(Gui* gui) {
    furi_check(gui);

    gui_lock(gui);
    gui->direct_draw = true;
    gui->native_frame = false;
    gui_unlock(gui);

    /* Direct draw always works on the 128x64 canvas. */
    canvas_set_native(gui->canvas, false);
    canvas_set_orientation(gui->canvas, CanvasOrientationHorizontal);
    canvas_frame_set(gui->canvas, 0, 0, GUI_DISPLAY_WIDTH, GUI_DISPLAY_HEIGHT);
    canvas_reset(gui->canvas);
    canvas_commit(gui->canvas);
    /* The caller may draw to the panel itself: let the frame finish first. */
    furi_hal_display_wait_idle();

    return gui->canvas;
}

void gui_direct_draw_release(Gui* gui) {
    furi_check(gui);

    /* Whatever was drawn directly is unknown to the display pipeline. */
    furi_hal_display_invalidate();
    canvas_reset(gui->canvas);
    canvas_commit(gui->canvas);

    gui_lock(gui);
    gui->direct_draw = false;
    gui_unlock(gui);

    gui_update(gui);
}

Gui* gui_alloc(void) {
    Gui* gui = calloc(1, sizeof(Gui));
    // Thread ID
    gui->thread_id = furi_thread_get_current_id();
    // Allocate mutex
    gui->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    // Layers
    for(size_t i = 0; i < GuiLayerMAX; i++) {
        ViewPortArray_init(gui->layers[i]);
    }

    // Drawing canvas
    gui->canvas = canvas_init();

    // Input
    gui->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    gui->input_events = furi_record_open(RECORD_INPUT_EVENTS);

    furi_pubsub_subscribe(gui->input_events, gui_input_events_callback, gui);

    return gui;
}

int32_t gui_srv(void* p) {
    UNUSED(p);
    Gui* gui = gui_alloc();

    furi_record_create(RECORD_GUI, gui);

    while(1) {
        uint32_t flags =
            furi_thread_flags_wait(GUI_THREAD_FLAG_ALL, FuriFlagWaitAny, FuriWaitForever);
        // Process and dispatch input
        if(flags & GUI_THREAD_FLAG_INPUT) {
            // Process till queue become empty
            InputEvent input_event;
            while(furi_message_queue_get(gui->input_queue, &input_event, 0) == FuriStatusOk) {
                gui_input(gui, &input_event);
            }
        }
        // Process and dispatch draw call
        if(flags & GUI_THREAD_FLAG_DRAW) {
            // Clear flags that arrived on input step
            furi_thread_flags_clear(GUI_THREAD_FLAG_DRAW);
            gui_redraw(gui);
        }
    }

    return 0;
}
