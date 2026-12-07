#include <furi.h>
#include <gui.h>
#include <view_dispatcher.h>
#include <variable_item_list.h>
#include <menu.h>
#include <lib/toolbox/value_index.h>
#include <desktop/desktop.h>
#include <desktop/desktop_settings.h>
#include <power/power_service/power.h>
#include <dialogs/dialogs.h>
#include <notification/notification_app.h>
#include <storage/storage.h>
#include <momentum/momentum.h>
#include <momentum/theme.h>
#include <stdio.h>

#define INTERFACE_SETTINGS_VIEW_LIST (0)

#define BATTERY_VIEW_COUNT 5
#define CLOCK_ENABLE_COUNT 2

#define THEMES_PATH        EXT_PATH("themes")
#define THEME_FILE_MAX     (16 * 1024)
#define THEME_ITEM_LOAD    3
#define THEME_ITEM_SYSTEM  4

typedef struct {
    ViewDispatcher* view_dispatcher;
    VariableItemList* variable_item_list;
    VariableItem* theme_item;
    VariableItem* accent_item;
    VariableItem* background_item;
    char accent_text[8];
} InterfaceSettingsApp;

static const char* const battery_view_count_text[BATTERY_VIEW_COUNT] =
    {"OFF", "Bar", "%", "Inv. %", "Bar %"};

static const uint32_t battery_view_value[BATTERY_VIEW_COUNT] = {
    DISPLAY_BATTERY_OFF,
    DISPLAY_BATTERY_BAR,
    DISPLAY_BATTERY_PERCENT,
    DISPLAY_BATTERY_INVERTED_PERCENT,
    DISPLAY_BATTERY_BAR_PERCENT};

static const char* const clock_enable_text[CLOCK_ENABLE_COUNT] = {"OFF", "ON"};
static const uint32_t clock_enable_value[CLOCK_ENABLE_COUNT] = {0, 1};

static void battery_view_changed(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, battery_view_count_text[index]);

    DesktopSettings* settings = malloc(sizeof(DesktopSettings));
    desktop_settings_load(settings);
    settings->displayBatteryPercentage = (uint8_t)battery_view_value[index];
    desktop_settings_save(settings);
    free(settings);

    Power* power = furi_record_open(RECORD_POWER);
    power_trigger_ui_update(power);
    furi_record_close(RECORD_POWER);
}

static void clock_enable_changed(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, clock_enable_text[index]);

    Desktop* desktop = furi_record_open(RECORD_DESKTOP);
    DesktopSettings* settings = malloc(sizeof(DesktopSettings));
    desktop_api_get_settings(desktop, settings);
    settings->display_clock = (uint8_t)clock_enable_value[index];
    desktop_api_set_settings(desktop, settings);
    free(settings);
    furi_record_close(RECORD_DESKTOP);
}

static const char* const menu_style_text[MenuStyleCount] = {
    "List",
    "Wii",
    "DSi",
    "PS4",
    "Vertical",
    "C64",
    "Compact",
    "Momentum",
    "Cover Flow",
};

static void menu_style_changed(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, menu_style_text[index]);
    menu_set_style((MenuStyle)index);
}

static const char* const lock_screen_style_text[LockScreenStyleCount] = {
    "Default",
    "Momentum",
};

static void lock_screen_style_changed(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, lock_screen_style_text[index]);
    lock_screen_set_style((LockScreenStyle)index);
}

static TerfTheme theme_current(void) {
    return (TerfTheme){
        momentum_settings.theme_primary,
        momentum_settings.theme_secondary,
        momentum_settings.theme_background,
    };
}

static void theme_store(const TerfTheme* theme) {
    momentum_settings.theme_primary = theme->primary;
    momentum_settings.theme_secondary = theme->secondary;
    momentum_settings.theme_background = theme->background;
    momentum_settings_save();
}

/* Shows the current theme in the three theme rows. */
static void theme_items_update(InterfaceSettingsApp* app) {
    const TerfTheme theme = theme_current();

    const size_t preset = terf_theme_preset_find(&theme);
    variable_item_set_current_value_index(app->theme_item, (uint8_t)preset);
    variable_item_set_current_value_text(
        app->theme_item,
        preset < terf_theme_preset_count ? terf_theme_presets[preset].name : "Custom");

    snprintf(
        app->accent_text,
        sizeof(app->accent_text),
        "#%06lX",
        (unsigned long)terf_theme_rgb565_to_rgb888(theme.primary));
    variable_item_set_current_value_index(app->accent_item, terf_theme_hue_step(theme.primary));
    variable_item_set_current_value_text(app->accent_item, app->accent_text);

    const size_t background = terf_theme_background_find(theme.background);
    variable_item_set_current_value_index(app->background_item, (uint8_t)background);
    variable_item_set_current_value_text(
        app->background_item,
        background < terf_theme_background_count ? terf_theme_backgrounds[background].name :
                                                   "Custom");
}

static void theme_changed(VariableItem* item) {
    InterfaceSettingsApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(index < terf_theme_preset_count) theme_store(&terf_theme_presets[index].theme);
    theme_items_update(app);
}

static void accent_changed(VariableItem* item) {
    InterfaceSettingsApp* app = variable_item_get_context(item);
    TerfTheme theme = theme_current();
    theme.primary = terf_theme_hue_color(variable_item_get_current_value_index(item));
    theme.secondary = terf_theme_secondary_for(theme.primary);
    theme_store(&theme);
    theme_items_update(app);
}

static void background_changed(VariableItem* item) {
    InterfaceSettingsApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(index < terf_theme_background_count) {
        TerfTheme theme = theme_current();
        theme.background = terf_theme_backgrounds[index].color;
        theme_store(&theme);
    }
    theme_items_update(app);
}

static void theme_show_message(const char* header, const char* text) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 6, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 34, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(dialogs, message);
    dialog_message_free(message);
    furi_record_close(RECORD_DIALOGS);
}

static bool theme_read_file(const char* path, TerfTheme* theme) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool parsed = false;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size > THEME_FILE_MAX) size = THEME_FILE_MAX;
        char* text = malloc((size_t)size + 1);
        const size_t read = storage_file_read(file, text, (size_t)size);
        text[read] = '\0';
        parsed = terf_theme_parse(text, theme);
        free(text);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return parsed;
}

/* Bruce theme files, bruce.conf and theme.json from an asset pack. */
static void theme_load_file(InterfaceSettingsApp* app) {
    FuriString* path = furi_string_alloc_set_str(THEMES_PATH);
    if(momentum_settings.asset_pack[0]) {
        FuriString* pack = furi_string_alloc_printf(
            "%s/%s/theme.json", ASSET_PACKS_PATH, momentum_settings.asset_pack);
        Storage* storage = furi_record_open(RECORD_STORAGE);
        if(storage_common_stat(storage, furi_string_get_cstr(pack), NULL) == FSE_OK) {
            furi_string_set(path, pack);
        }
        furi_record_close(RECORD_STORAGE);
        furi_string_free(pack);
    }

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, "*", NULL);
    options.hide_dot_files = true;

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    const bool picked = dialog_file_browser_show(dialogs, path, path, &options);
    furi_record_close(RECORD_DIALOGS);

    if(picked) {
        TerfTheme theme;
        if(theme_read_file(furi_string_get_cstr(path), &theme)) {
            theme_store(&theme);
            theme_items_update(app);
            theme_show_message("Theme loaded", "Colors applied");
        } else {
            theme_show_message("Not a theme", "No priColor in this file");
        }
    }
    furi_string_free(path);
}

/* Paints the classic screens with the theme: primary as the field,
 * readable text on it. */
static void theme_apply_system(void) {
    const TerfTheme theme = theme_current();
    TerfThemePalette palette;
    terf_theme_palette(&theme, &palette);

    NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
    notification->settings.ui_color_index = UI_COLOR_CUSTOM_INDEX;
    notification->settings.ui_custom_color = palette.primary;
    notification->settings.ui_custom_color_set = true;
    /* Palette indexes: 0 is Black, 8 is White. */
    notification->settings.ui_fg_color_index = palette.text_sel ? 8 : 0;
    notification->settings.ui_bg_color_count = 1;
    notification_apply_ui_color(notification);
    notification_message_save_settings(notification);
    furi_record_close(RECORD_NOTIFICATION);

    theme_show_message("System UI", "Uses the theme color");
}

static void interface_settings_enter(void* context, uint32_t index) {
    InterfaceSettingsApp* app = context;
    if(index == THEME_ITEM_LOAD) {
        theme_load_file(app);
    } else if(index == THEME_ITEM_SYSTEM) {
        theme_apply_system();
    }
}

static uint32_t interface_settings_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static InterfaceSettingsApp* interface_settings_alloc(void) {
    InterfaceSettingsApp* app = malloc(sizeof(InterfaceSettingsApp));

    app->variable_item_list = variable_item_list_alloc();
    View* view = variable_item_list_get_view(app->variable_item_list);
    view_set_previous_callback(view, interface_settings_exit);

    /* Rows 0..4 are the theme; THEME_ITEM_* index into them. */
    app->theme_item = variable_item_list_add(
        app->variable_item_list,
        "Theme",
        (uint8_t)(terf_theme_preset_count + 1),
        theme_changed,
        app);
    app->accent_item = variable_item_list_add(
        app->variable_item_list, "Accent", TERF_THEME_HUE_STEPS, accent_changed, app);
    app->background_item = variable_item_list_add(
        app->variable_item_list,
        "Background",
        (uint8_t)(terf_theme_background_count + 1),
        background_changed,
        app);
    VariableItem* item =
        variable_item_list_add(app->variable_item_list, "Theme file", 1, NULL, app);
    variable_item_set_current_value_text(item, "Open");
    item = variable_item_list_add(app->variable_item_list, "System UI", 1, NULL, app);
    variable_item_set_current_value_text(item, "Apply");
    theme_items_update(app);
    variable_item_list_set_enter_callback(app->variable_item_list, interface_settings_enter, app);

    item = variable_item_list_add(
        app->variable_item_list, "Menu style", MenuStyleCount, menu_style_changed, app);
    uint8_t value_index = (uint8_t)menu_get_style();
    if(value_index >= MenuStyleCount) {
        value_index = 0;
    }
    variable_item_set_current_value_index(item, value_index);
    variable_item_set_current_value_text(item, menu_style_text[value_index]);

    item = variable_item_list_add(
        app->variable_item_list,
        "Lock screen",
        LockScreenStyleCount,
        lock_screen_style_changed,
        app);
    value_index = (uint8_t)lock_screen_get_style();
    if(value_index >= LockScreenStyleCount) {
        value_index = 0;
    }
    variable_item_set_current_value_index(item, value_index);
    variable_item_set_current_value_text(item, lock_screen_style_text[value_index]);

    DesktopSettings* settings = malloc(sizeof(DesktopSettings));
    desktop_settings_load(settings);

    // Battery Icon: OFF / Bar / % / Inv. % / Bar %
    item = variable_item_list_add(
        app->variable_item_list, "Battery Icon", BATTERY_VIEW_COUNT, battery_view_changed, app);
    value_index = value_index_uint32(
        settings->displayBatteryPercentage, battery_view_value, BATTERY_VIEW_COUNT);
    variable_item_set_current_value_index(item, value_index);
    variable_item_set_current_value_text(item, battery_view_count_text[value_index]);

    // Show Clock: OFF / ON
    item = variable_item_list_add(
        app->variable_item_list, "Show Clock", CLOCK_ENABLE_COUNT, clock_enable_changed, app);
    value_index =
        value_index_uint32(settings->display_clock, clock_enable_value, CLOCK_ENABLE_COUNT);
    variable_item_set_current_value_index(item, value_index);
    variable_item_set_current_value_text(item, clock_enable_text[value_index]);
    free(settings);

    Gui* gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_add_view(app->view_dispatcher, INTERFACE_SETTINGS_VIEW_LIST, view);
    view_dispatcher_switch_to_view(app->view_dispatcher, INTERFACE_SETTINGS_VIEW_LIST);
    return app;
}

static void interface_settings_free(InterfaceSettingsApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, INTERFACE_SETTINGS_VIEW_LIST);
    variable_item_list_free(app->variable_item_list);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t interface_settings_app(void* p) {
    UNUSED(p);
    InterfaceSettingsApp* app = interface_settings_alloc();
    view_dispatcher_run(app->view_dispatcher);
    interface_settings_free(app);
    return 0;
}