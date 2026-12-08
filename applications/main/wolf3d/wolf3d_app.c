/* Wolf3D — Flipper frontend
 *
 * Provides the lifecycle (records, display takeover, input pubsub, asset
 * check), then calls the Wolf4SDL entry point `wolf_main()` (renamed from
 * `main()` via `#define main wolf_main` in SDL.h).
 *
 * The pattern is largely copied from applications/main/doom/doom_app.c.
 */

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_display.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>

#include <bt/bt_service/bt.h>
#include <esp_system.h>
#include <esp_bt.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <furi_hal_spi_bus.h>
#include <furi_hal_speaker.h>

#include "wolf3d_glue.h"

#define TAG "Wolf3D"

/* One source tree builds one FAP per data set (see application.fam): the
 * engine picks its graphics and sound tables at compile time. All data
 * sets share one folder, their file extensions differ. */
#ifndef WOLF3D_EXT
#define WOLF3D_EXT "WL1"
#endif
#ifndef WOLF3D_TITLE
#define WOLF3D_TITLE "Wolf3D"
#endif

#define WOLF3D_DATA_DIR "/ext/apps_data/wolf3d"
#define WOLF3D_VSWAP    WOLF3D_DATA_DIR "/VSWAP." WOLF3D_EXT

extern int wolf_main(int argc, char* argv[]); /* Wolf4SDL's main(), see SDL.h */

static bool wolf3d_assets_present(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FileInfo info;
    FS_Error err = storage_common_stat(storage, WOLF3D_VSWAP, &info);
    furi_record_close(RECORD_STORAGE);
    return err == FSE_OK && (info.flags & FSF_DIRECTORY) == 0;
}

int32_t wolf3d_app(void* p) {
    UNUSED(p);

    Gui* gui = furi_record_open(RECORD_GUI);
    FuriPubSub* input_events = furi_record_open(RECORD_INPUT_EVENTS);

    if(!wolf3d_assets_present()) {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        DialogMessage* msg = dialog_message_alloc();
        dialog_message_set_header(msg, WOLF3D_TITLE, 64, 2, AlignCenter, AlignTop);
        dialog_message_set_text(
            msg,
            "Copy *." WOLF3D_EXT " files to:\n/ext/apps_data/wolf3d/",
            64, 32, AlignCenter, AlignCenter);
        dialog_message_set_buttons(msg, NULL, NULL, "OK");
        dialog_message_show(dialogs, msg);
        dialog_message_free(msg);
        furi_record_close(RECORD_DIALOGS);

        furi_record_close(RECORD_INPUT_EVENTS);
        furi_record_close(RECORD_GUI);
        return 0;
    }

    /* Delegate display takeover and input wiring to the glue layer. */
    wolf3d_glue_setup(gui, input_events);

    /* Boot splash so the screen is not black while assets load. */
    wolf3d_glue_show_splash();

    /* Release the speaker HAL: Wolf3D owns I2S_NUM_0 itself. (TODO stage 3) */
    furi_hal_speaker_deinit();

    /* BT teardown frees ~80 KB of DRAM. Irreversible; fine because we
     * reboot via esp_restart() at the end. (Pattern from the Doom port.) */
    FURI_LOG_I(TAG, "Free DRAM pre-BT: %zu", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    Bt* bt = furi_record_open(RECORD_BT);
    bt_stop_stack(bt);
    furi_record_close(RECORD_BT);
    esp_bt_controller_mem_release(ESP_BT_MODE_BLE);

    FURI_LOG_I(TAG,
               "Free DRAM before main: %zu PSRAM: %zu",
               heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
               heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    /* Wolf4SDL entry. CheckParameters / CheckForEpisodes / InitGame / DemoLoop.
     * When DemoLoop exits, Wolf4SDL calls `Quit()` and our longjmp()
     * brings us back (see wolf3d_glue.cpp::Quit). */
    /* --res 320 200 -> scaleFactor=1, screenBuffer becomes 320x200 (instead of 640x400). */
    char arg0[] = "wolf3d";
    char arg1[] = "--res";
    char arg2[] = "320";
    char arg3[] = "200";
    char* argv[] = {arg0, arg1, arg2, arg3, NULL};
    if(wolf3d_glue_set_quit_jmp() == 0) {
        wolf_main(4, argv);
    }
    /* here after `Quit()` */

    wolf3d_glue_teardown();

    furi_record_close(RECORD_INPUT_EVENTS);
    furi_record_close(RECORD_GUI);

    FURI_LOG_I(TAG, "exit -> esp_restart()");
    esp_restart();
    return 0;
}
