#include <furi.h>

#include <desktop/desktop.h>
#include <desktop/desktop_cc_tiles.h>
#include <stdio.h>
#include <gui/gui.h>
#include <gui/modules/variable_item_list.h>
#include <gui/view_dispatcher.h>

typedef struct {
    Gui* gui;
    Desktop* desktop;
    ViewDispatcher* view_dispatcher;
    VariableItemList* variable_item_list;
    DesktopSettings settings;
    DesktopCcTiles tiles;
    uint8_t tile_first_row;
    /* Row labels are kept by pointer, so they live with the app. */
    char tile_labels[CcIdCount][24];
} ShortcutSettingsApp;

/* Tile rows: "Off" or a place 1..CcIdCount in the T-Embed Control Center. */
static void cc_tile_position_text(VariableItem* item, uint8_t position) {
    char text[8];
    if(position == 0) {
        variable_item_set_current_value_text(item, "Off");
    } else {
        snprintf(text, sizeof(text), "%u", position);
        variable_item_set_current_value_text(item, text);
    }
}

static void shortcut_settings_cc_tile_changed(VariableItem* item) {
    ShortcutSettingsApp* app = variable_item_get_context(item);
    const uint8_t row = variable_item_list_get_selected_item_index(app->variable_item_list);
    if(row < app->tile_first_row) return;
    const uint8_t id = row - app->tile_first_row;
    if(id >= CcIdCount) return;
    const uint8_t position = variable_item_get_current_value_index(item);
    app->tiles.position[id] = position;
    cc_tile_position_text(item, position);
}

static const char* const hold_ok_action_text[DesktopHoldOkActionCount] = {
    "Favorite App",
    "Control Center",
};

static const char* const control_center_style_text[DesktopControlCenterStyleCount] = {
    "T-Embed",
    "TERF",
};

static void shortcut_settings_control_center_style_changed(VariableItem* item) {
    ShortcutSettingsApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    if(index >= DesktopControlCenterStyleCount) index = DesktopControlCenterStyleMomentum;
    variable_item_set_current_value_text(item, control_center_style_text[index]);
    app->settings.control_center_style = index;
}

static void shortcut_settings_hold_ok_changed(VariableItem* item) {
    ShortcutSettingsApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    if(index >= DesktopHoldOkActionCount) index = DesktopHoldOkActionFavoriteApp;
    variable_item_set_current_value_text(item, hold_ok_action_text[index]);
    app->settings.hold_ok_action = index;
}

static bool shortcut_settings_back_callback(void* context) {
    ShortcutSettingsApp* app = context;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

int32_t desktop_settings_app(void* p) {
    UNUSED(p);

    ShortcutSettingsApp* app = malloc(sizeof(ShortcutSettingsApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->desktop = furi_record_open(RECORD_DESKTOP);
    desktop_api_get_settings(app->desktop, &app->settings);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, shortcut_settings_back_callback);
    view_dispatcher_attach_to_gui(
        app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->variable_item_list = variable_item_list_alloc();
    variable_item_list_set_header(app->variable_item_list, "Desktop Settings");

    VariableItem* control_center_style_item = variable_item_list_add(
        app->variable_item_list,
        "Control Center",
        DesktopControlCenterStyleCount,
        shortcut_settings_control_center_style_changed,
        app);

    uint8_t control_center_style_index = app->settings.control_center_style;
    if(control_center_style_index >= DesktopControlCenterStyleCount) {
        control_center_style_index = DesktopControlCenterStyleMomentum;
    }
    variable_item_set_current_value_index(
        control_center_style_item, control_center_style_index);
    variable_item_set_current_value_text(
        control_center_style_item, control_center_style_text[control_center_style_index]);

    VariableItem* hold_ok_item = variable_item_list_add(
        app->variable_item_list,
        "Hold OK",
        DesktopHoldOkActionCount,
        shortcut_settings_hold_ok_changed,
        app);

    uint8_t value_index = app->settings.hold_ok_action;
    if(value_index >= DesktopHoldOkActionCount) value_index = DesktopHoldOkActionFavoriteApp;
    variable_item_set_current_value_index(hold_ok_item, value_index);
    variable_item_set_current_value_text(hold_ok_item, hold_ok_action_text[value_index]);

    /* Control Center tiles (T-Embed style): show, hide and order each one. */
    desktop_cc_tiles_load(&app->tiles);
    app->tile_first_row = 2;
    for(uint8_t id = 0; id < CcIdCount; id++) {
        snprintf(
            app->tile_labels[id],
            sizeof(app->tile_labels[id]),
            "CC: %s",
            desktop_cc_tile_name((CcId)id));
        VariableItem* item = variable_item_list_add(
            app->variable_item_list,
            app->tile_labels[id],
            CcIdCount + 1,
            shortcut_settings_cc_tile_changed,
            app);
        variable_item_set_current_value_index(item, app->tiles.position[id]);
        cc_tile_position_text(item, app->tiles.position[id]);
    }

    view_dispatcher_add_view(
        app->view_dispatcher, 0, variable_item_list_get_view(app->variable_item_list));
    view_dispatcher_switch_to_view(app->view_dispatcher, 0);
    view_dispatcher_run(app->view_dispatcher);

    desktop_api_set_settings(app->desktop, &app->settings);
    desktop_cc_tiles_save(&app->tiles);

    view_dispatcher_remove_view(app->view_dispatcher, 0);
    variable_item_list_free(app->variable_item_list);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_DESKTOP);
    furi_record_close(RECORD_GUI);
    free(app);

    return 0;
}
