// Renders the native screens to PPM files and checks partial redraw on them.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <canvas_i.h>

#include <boot_console.h>

#include <assets_icons.h>
#include <modules/dialog_ex.h>
#include <modules/popup.h>
#include <modules/submenu.h>
#include <modules/text_input.h>
#include <modules/variable_item_list.h>

#include "preview_host.h"
#include "preview_icons.h"
#include "modules/menu_native.h"
#include "preview_view.h"
#include "views/desktop_home_draw.h"
#include "views/desktop_quick_draw.h"

static char path[512];

static const char* out(const char* dir, const char* name) {
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    return path;
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    Canvas* canvas = canvas_init();

    DesktopMainStatus status = {
        .hour = 23,
        .minute = 16,
        .date = "Sun 06.12.2026",
        .battery = 87,
        .charging = false,
        .sd_ok = true,
        .wifi_on = false,
        .bt_on = true,
    };

    preview_begin(canvas, true);
    desktop_home_draw(canvas, &status);
    canvas_commit(canvas);
    preview_save(out(dir, "home"));
    assert(preview_last_sent_pixels() == CANVAS_NATIVE_WIDTH * CANVAS_NATIVE_HEIGHT);

    // The same frame again sends nothing.
    preview_begin(canvas, true);
    desktop_home_draw(canvas, &status);
    canvas_commit(canvas);
    assert(preview_last_sent_pixels() == 0);

    // A minute later only the clock rows are sent.
    status.minute = 17;
    preview_begin(canvas, true);
    desktop_home_draw(canvas, &status);
    canvas_commit(canvas);
    assert(preview_last_sent_pixels() > 0);
    assert(preview_last_sent_pixels() < CANVAS_NATIVE_WIDTH * 70);

    status.battery = 12;
    status.sd_ok = false;
    status.wifi_on = true;
    preview_begin(canvas, true);
    desktop_home_draw(canvas, &status);
    canvas_commit(canvas);
    preview_save(out(dir, "home_low_battery"));

    preview_set_theme(0x101418, 0xE6E6E6);
    status.battery = 64;
    status.charging = true;
    status.sd_ok = true;
    preview_begin(canvas, true);
    desktop_home_draw(canvas, &status);
    canvas_commit(canvas);
    preview_save(out(dir, "home_dark_theme"));
    preview_set_theme(0xFFA000, 0x000000);

    // Quick settings: moving the selection redraws two rows only.
    DesktopQuickRow rows[] = {
        {"Brightness", DesktopQuickRowSlider, 70, false},
        {"Volume", DesktopQuickRowSlider, 35, false},
        {"Bluetooth", DesktopQuickRowToggle, 0, true},
        {"WiFi", DesktopQuickRowToggle, 0, false},
        {"Web files", DesktopQuickRowAction, 0, false},
        {"Wake", DesktopQuickRowToggle, 0, true},
        {"Display 80 MHz", DesktopQuickRowToggle, 0, false},
    };
    preview_begin(canvas, true);
    desktop_quick_draw(canvas, rows, COUNT_OF(rows), 0, 0, false);
    canvas_commit(canvas);
    preview_save(out(dir, "quick"));

    preview_begin(canvas, true);
    desktop_quick_draw(canvas, rows, COUNT_OF(rows), 0, 1, false);
    canvas_commit(canvas);
    assert(preview_last_sent_pixels() > 0);
    assert(preview_last_sent_pixels() <= CANVAS_NATIVE_WIDTH * 68);

    rows[0].value = 85;
    preview_begin(canvas, true);
    desktop_quick_draw(canvas, rows, COUNT_OF(rows), 0, 0, true);
    canvas_commit(canvas);
    preview_save(out(dir, "quick_adjust"));

    preview_begin(canvas, true);
    desktop_quick_draw(canvas, rows, COUNT_OF(rows), 3, 6, false);
    canvas_commit(canvas);
    preview_save(out(dir, "quick_end"));

    preview_begin(canvas, true);
    desktop_quick_draw_spi_test(canvas, 8);
    canvas_commit(canvas);
    preview_save(out(dir, "spi_test"));

    // Main menu: the color list.
    const Icon* menu_icons[] = {
        &preview_I_Apps_10px,
        &preview_A_Sub1ghz_14,
        &preview_A_NFC_14,
        &preview_A_Infrared_14,
        &preview_A_GPIO_14,
        &preview_A_BadUsb_14,
        &preview_A_FileManager_14,
        &preview_A_Plugins_14,
        &preview_A_Settings_14,
    };
    const char* menu_labels[] = {
        "Applications",
        "Sub-GHz",
        "NFC",
        "Infrared",
        "GPIO",
        "Bad USB",
        "Archive",
        "A very long application name that does not fit",
        "Settings",
    };
    const size_t menu_count = COUNT_OF(menu_labels);
    MenuNativeRow menu_all[COUNT_OF(menu_labels)];
    for(size_t i = 0; i < menu_count; i++) {
        menu_all[i].label = menu_labels[i];
        menu_all[i].icon = preview_icon_animation(menu_icons[i]);
    }

    size_t menu_top = menu_native_top(0, 0, menu_count);
    preview_begin(canvas, true);
    menu_native_draw(canvas, "TERF", &preview_I_TerfMark_16x16, menu_all, MENU_NATIVE_VISIBLE, menu_top, 0, menu_count, 0);
    canvas_commit(canvas);
    preview_save(out(dir, "menu"));

    // One wheel step inside the window: two rows and the counter are sent.
    preview_begin(canvas, true);
    menu_native_draw(canvas, "TERF", &preview_I_TerfMark_16x16, menu_all, MENU_NATIVE_VISIBLE, menu_top, 1, menu_count, 0);
    canvas_commit(canvas);
    preview_save(out(dir, "menu_step"));
    assert(preview_last_sent_pixels() > 0);
    assert(preview_last_sent_pixels() <= CANVAS_NATIVE_WIDTH * (2 * 36 + 26));

    // Past the window the list scrolls by one row.
    menu_top = menu_native_top(menu_top, 4, menu_count);
    assert(menu_top == 1);
    menu_top = menu_native_top(menu_top, 7, menu_count);
    assert(menu_top == 4);
    preview_begin(canvas, true);
    const size_t overflow = menu_native_draw(
        canvas,
        "TERF",
        &preview_I_TerfMark_16x16,
        &menu_all[menu_top],
        MENU_NATIVE_VISIBLE,
        menu_top,
        7,
        menu_count,
        0);
    canvas_commit(canvas);
    preview_save(out(dir, "menu_long_label"));
    assert(overflow > 0);

    // The long selected label scrolls after a pause; only its row is sent.
    assert(menu_native_scroll_offset(MENU_NATIVE_SCROLL_PAUSE - 1, overflow) == 0);
    const uint32_t ticks = MENU_NATIVE_SCROLL_PAUSE + 40;
    preview_begin(canvas, true);
    menu_native_draw(
        canvas,
        "TERF",
        &preview_I_TerfMark_16x16,
        &menu_all[menu_top],
        MENU_NATIVE_VISIBLE,
        menu_top,
        7,
        menu_count,
        ticks);
    canvas_commit(canvas);
    preview_save(out(dir, "menu_scroll"));
    assert(preview_last_sent_pixels() > 0);
    assert(preview_last_sent_pixels() <= CANVAS_NATIVE_WIDTH * 36);

    // It stops with its end in view, then starts over.
    const uint32_t moving = (overflow + MENU_NATIVE_SCROLL_STEP - 1) / MENU_NATIVE_SCROLL_STEP;
    assert(menu_native_scroll_offset(MENU_NATIVE_SCROLL_PAUSE + moving, overflow) == overflow);
    assert(
        menu_native_scroll_offset(MENU_NATIVE_SCROLL_PAUSE * 2 + moving, overflow) == 0);
    assert(menu_native_scroll_offset(1000, 0) == 0);
    preview_begin(canvas, true);
    menu_native_draw(
        canvas,
        "TERF",
        &preview_I_TerfMark_16x16,
        &menu_all[menu_top],
        MENU_NATIVE_VISIBLE,
        menu_top,
        7,
        menu_count,
        MENU_NATIVE_SCROLL_PAUSE + moving);
    canvas_commit(canvas);
    preview_save(out(dir, "menu_scroll_end"));

    // Other themes: the colors come from the settings, text stays readable.
    for(size_t i = 0; i < terf_theme_preset_count; i++) {
        const char* name = terf_theme_presets[i].name;
        if(strcmp(name, "Cyan") && strcmp(name, "Paper")) continue;
        menu_native_set_theme(&terf_theme_presets[i].theme);
        preview_begin(canvas, true);
        menu_native_draw(
            canvas, "TERF", &preview_I_TerfMark_16x16, menu_all, MENU_NATIVE_VISIBLE, 0, 0, menu_count, 0);
        canvas_commit(canvas);
        char file[32];
        snprintf(file, sizeof(file), "menu_theme_%s", name);
        preview_save(out(dir, file));
    }
    menu_native_set_theme(&terf_theme_presets[0].theme);

    // Wrapping from the last row to the first jumps back to the top.
    assert(menu_native_top(menu_top, 0, menu_count) == 0);
    assert(menu_native_top(0, 8, menu_count) == 5);
    assert(menu_native_top(3, 1, 3) == 0);

    // Compatibility layer: a 128x64 frame scaled to the panel.
    preview_begin(canvas, false);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 12, "Compatibility 128x64");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 26, "Flipper apps draw here");
    canvas_draw_rframe(canvas, 0, 0, 128, 64, 3);
    canvas_commit(canvas);
    preview_save(out(dir, "compat"));

    // Shared list modules on the native canvas.
    Submenu* submenu = submenu_alloc();
    submenu_set_header(submenu, "Sub-GHz");
    static const char* const submenu_items[] = {
        "Read", "Read RAW", "Saved", "Add manually", "Frequency analyzer", "Radio settings",
        "A name far too long to fit on one row of the list, cut at the end"};
    for(uint32_t i = 0; i < COUNT_OF(submenu_items); i++) {
        submenu_add_item(submenu, submenu_items[i], i, NULL, NULL);
    }
    preview_view_draw(canvas, submenu_get_view(submenu));
    preview_save(out(dir, "submenu"));
    preview_view_key(submenu_get_view(submenu), InputKeyDown);
    preview_view_draw(canvas, submenu_get_view(submenu));
    assert(preview_last_sent_pixels() > 0);
    assert(preview_last_sent_pixels() < CANVAS_NATIVE_WIDTH * CANVAS_NATIVE_HEIGHT * 2 / 5);
    for(int i = 0; i < 5; i++) preview_view_key(submenu_get_view(submenu), InputKeyDown);
    preview_view_draw(canvas, submenu_get_view(submenu));
    preview_save(out(dir, "submenu_end"));
    submenu_free(submenu);

    VariableItemList* list = variable_item_list_alloc();
    variable_item_list_set_header(list, "Radio settings");
    static const char* const list_labels[] = {
        "Frequency", "Modulation", "Hopping", "Bin RAW", "RSSI threshold", "Sound", "Lock keyboard"};
    static const char* const list_values[] = {
        "433.92", "AM650", "OFF", "ON", "-72.0", "ON", ""};
    for(uint32_t i = 0; i < COUNT_OF(list_labels); i++) {
        VariableItem* item = variable_item_list_add(list, list_labels[i], 3, NULL, NULL);
        variable_item_set_current_value_index(item, i == 0 ? 0 : 1);
        variable_item_set_current_value_text(item, list_values[i]);
    }
    preview_view_draw(canvas, variable_item_list_get_view(list));
    preview_save(out(dir, "settings_list"));
    variable_item_list_free(list);

    // Dialogs keep the positions applications give in 128x64 coordinates.
    DialogEx* dialog = dialog_ex_alloc();
    dialog_ex_set_header(dialog, "Delete the file?", 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(
        dialog, "garage_door.sub\nThis cannot be undone", 64, 32, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(dialog, "Cancel");
    dialog_ex_set_center_button_text(dialog, "Info");
    dialog_ex_set_right_button_text(dialog, "Delete");
    preview_view_draw(canvas, dialog_ex_get_view(dialog));
    preview_save(out(dir, "dialog"));
    dialog_ex_free(dialog);

    Popup* popup = popup_alloc();
    popup_set_icon(popup, 4, 20, &I_Lock_7x8);
    popup_set_header(popup, "Saved", 64, 20, AlignCenter, AlignBottom);
    popup_set_text(popup, "The signal is stored\non the SD card", 64, 40, AlignCenter, AlignCenter);
    preview_view_draw(canvas, popup_get_view(popup));
    preview_save(out(dir, "popup"));
    popup_free(popup);

    static char text_buffer[32] = "garage_door";
    TextInput* text_input = text_input_alloc();
    text_input_set_header_text(text_input, "Name the signal");
    text_input_set_result_callback(
        text_input, NULL, NULL, text_buffer, sizeof(text_buffer), false);
    preview_view_draw(canvas, text_input_get_view(text_input));
    preview_save(out(dir, "keyboard"));
    preview_view_key(text_input_get_view(text_input), InputKeyDown);
    preview_view_draw(canvas, text_input_get_view(text_input));
    assert(preview_last_sent_pixels() < CANVAS_NATIVE_WIDTH * CANVAS_NATIVE_HEIGHT / 3);
    text_input_free(text_input);

    // Boot console: brief shows milestones, full scrolls through every line.
    boot_console_start(NULL);
    assert(boot_console_is_active());
    boot_console_print(BootConsoleLevelInfo, "terf 0.1.0");
    preview_tick = 212;
    boot_console_print(BootConsoleLevelOk, "hal ready");
    boot_console_print(BootConsoleLevelDetail, "start input");
    preview_tick = 655;
    boot_console_print(BootConsoleLevelOk, "storage ready");
    preview_tick = 1340;
    boot_console_print(BootConsoleLevelOk, "24 services ready");
    preview_save(out(dir, "boot_brief"));
    assert(boot_console_line_count() == 5);
    assert(strcmp(boot_console_get_line(2)->text, "start input") == 0);
    boot_console_free();
    assert(!boot_console_is_active());

    BootConsoleConfig config;
    boot_console_config_default(&config);
    config.mode = BootConsoleModeFull;
    preview_tick = 0;
    boot_console_start(&config);
    for(int i = 0; i < 20; i++) {
        preview_tick += 37;
        boot_console_print(
            i == 11 ? BootConsoleLevelWarn : i == 17 ? BootConsoleLevelError : BootConsoleLevelDetail,
            i == 11 ? "sd card not found" : i == 17 ? "nrf24 no answer" : "start service %d",
            i);
    }
    boot_console_print(BootConsoleLevelOk, "20 services ready");
    preview_save(out(dir, "boot_full"));
    boot_console_free();

    config.mode = BootConsoleModeOff;
    boot_console_start(&config);
    boot_console_print(BootConsoleLevelInfo, "recorded only");
    assert(!boot_console_is_active());
    assert(boot_console_line_count() == 1);
    boot_console_free();

    printf("gui preview rendered to %s\n", dir);
    return 0;
}
