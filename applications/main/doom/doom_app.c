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

#include "lib/doomgeneric/doomgeneric.h"
#include "lib/doomgeneric/doomkeys.h"
#include "lib/doomgeneric/doomtype.h"
#include "lib/doomgeneric/doom_i2s.h"
#include "../game_common/game_data.h"

/* Splash image (320x170 RGB565, byte-swapped for ST7789). */
extern const uint16_t doom_splash_rgb565[320 * 170];
#define DOOM_SPLASH_W 320
#define DOOM_SPLASH_H 170

/* Defined in m_menu.c. menuactive is true while Doom's in-game menu is
 * visible; messageToPrint is non-zero while a Y/N message box is shown
 * (e.g. the Quit Game confirmation). */
extern boolean menuactive;
extern int     messageToPrint;
boolean M_MenuHasParent(void);

/* IWADs live here. The engine identifies the game by the file name, so keep
 * the original names: doom1.wad, doom.wad, doom2.wad, plutonia.wad, tnt.wad,
 * freedoom1.wad, freedoom2.wad, chex.wad. */
#define DOOM_WAD_DIR "/ext/apps_data/doom"

#define TAG "Doom"

void doom_flipper_runtime_init(void* panel, uint16_t w, uint16_t h);
void doom_flipper_push_key(int pressed, unsigned char doom_key);
bool doom_flipper_alloc_stripe(void);
void doom_flipper_free_stripe(void);

typedef struct {
    FuriPubSub* input;
    FuriPubSubSubscription* input_sub;
    Gui* gui;
    Canvas* canvas;
    volatile bool quit;
    FuriTimer* release_left;
    FuriTimer* release_right;
    FuriTimer* release_fire;
    FuriTimer* release_use;
} DoomApp;

static void doom_release_left_cb(void* ctx) {
    UNUSED(ctx);
    doom_flipper_push_key(0, KEY_LEFTARROW);
}

static void doom_release_right_cb(void* ctx) {
    UNUSED(ctx);
    doom_flipper_push_key(0, KEY_RIGHTARROW);
}

static void doom_release_fire_cb(void* ctx) {
    UNUSED(ctx);
    doom_flipper_push_key(0, KEY_FIRE);
}

static void doom_release_use_cb(void* ctx) {
    UNUSED(ctx);
    doom_flipper_push_key(0, KEY_USE);
}

/* Input mapping for T-Embed (2 buttons + rotary encoder):
 *   Side key short       → USE in gameplay; in a menu: previous menu,
 *                          or close the menu at the top level
 *   Side key long        → ESCAPE (opens/closes the Doom menu)
 *   Encoder click short  → FIRE in gameplay, ENTER in the menu
 *   Encoder click long   → walk FORWARD (held)
 *   Encoder rotate       → gameplay: LEFT/RIGHT arrow held ~130 ms
 *                          menu:      UP/DOWN pulse (navigate items)
 *                          Y/N box:   CCW=N, CW=Y (e.g. "Quit Game?")
 * Exiting the app goes through Doom's own Quit dialog: side-long → menu,
 * select "Quit Game" (encoder click), then encoder-right to confirm Y.
 */
static void doom_input_callback(const void* value, void* ctx) {
    DoomApp* app = ctx;
    const InputEvent* event = value;

    /* Side key: short = USE (held ~120 ms so Doom's gamekeydown[key_use]
     * stays true when G_BuildTiccmd samples it), long = ESCAPE toggle. */
    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort && (menuactive || messageToPrint)) {
            /* In a menu Back steps out: previous menu, or close the menu
             * (and any message box) when already at the top level. */
            unsigned char dk = (!messageToPrint && M_MenuHasParent()) ? KEY_BACKSPACE :
                                                                         KEY_ESCAPE;
            doom_flipper_push_key(1, dk);
            doom_flipper_push_key(0, dk);
        } else if(event->type == InputTypeShort) {
            doom_flipper_push_key(1, KEY_USE);
            furi_timer_start(app->release_use, pdMS_TO_TICKS(120));
        } else if(event->type == InputTypeLong) {
            doom_flipper_push_key(1, KEY_ESCAPE);
            doom_flipper_push_key(0, KEY_ESCAPE);
        }
        return;
    }

    /* Encoder click:
     *   Short press (released <500 ms): ENTER in the menu, FIRE pulse in
     *     gameplay (FIRE is held for ~120 ms so one Doom tic sees it).
     *   Long press (held >=500 ms) in gameplay: walk forward — the UP
     *     arrow stays pressed until the user releases the button. */
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) {
            if(menuactive) {
                doom_flipper_push_key(1, KEY_ENTER);
                doom_flipper_push_key(0, KEY_ENTER);
            } else {
                doom_flipper_push_key(1, KEY_FIRE);
                furi_timer_start(app->release_fire, pdMS_TO_TICKS(120));
            }
        } else if(event->type == InputTypeLong && !menuactive) {
            doom_flipper_push_key(1, KEY_UPARROW);
        } else if(event->type == InputTypeRelease) {
            /* Always release UP so we don't get stuck walking if the
             * button is released outside the Long handler. */
            doom_flipper_push_key(0, KEY_UPARROW);
        }
        return;
    }

    /* Encoder rotation: the T-Embed encoder emits Up/Down events when
     * rotated without holding the encoder button, and Left/Right when it
     * is. Behaviour depends on whether Doom's menu is open:
     *   Menu open    → single Up/Down pulse (navigate menu)
     *   Gameplay     → hold Left/Right for ~130 ms (turn the player)
     * Rapid rotation re-starts the release timer so the arrow stays
     * pressed for as long as the user keeps turning. */
    if(event->type == InputTypeShort &&
       (event->key == InputKeyUp   || event->key == InputKeyDown ||
        event->key == InputKeyLeft || event->key == InputKeyRight)) {
        bool is_ccw = (event->key == InputKeyUp) || (event->key == InputKeyLeft);
        if(messageToPrint) {
            /* Y/N confirm box (quit, new-game, end-game, …): CW = Y, CCW = N. */
            unsigned char dk = is_ccw ? 'n' : 'y';
            doom_flipper_push_key(1, dk);
            doom_flipper_push_key(0, dk);
        } else if(menuactive) {
            unsigned char dk = is_ccw ? KEY_UPARROW : KEY_DOWNARROW;
            doom_flipper_push_key(1, dk);
            doom_flipper_push_key(0, dk);
        } else {
            unsigned char dk = is_ccw ? KEY_LEFTARROW : KEY_RIGHTARROW;
            doom_flipper_push_key(1, dk);
            FuriTimer* t = is_ccw ? app->release_left : app->release_right;
            furi_timer_start(t, pdMS_TO_TICKS(130));
        }
        return;
    }
}

int32_t doom_app(void* p) {
    UNUSED(p);

    DoomApp app = {0};
    app.release_left = furi_timer_alloc(doom_release_left_cb, FuriTimerTypeOnce, NULL);
    app.release_right = furi_timer_alloc(doom_release_right_cb, FuriTimerTypeOnce, NULL);
    app.release_fire = furi_timer_alloc(doom_release_fire_cb, FuriTimerTypeOnce, NULL);
    app.release_use = furi_timer_alloc(doom_release_use_cb, FuriTimerTypeOnce, NULL);
    app.gui = furi_record_open(RECORD_GUI);

    /* Pick the IWAD before taking over the display: the file browser needs
     * the GUI. */
    static char wad_path[160];
    FuriString* wad = furi_string_alloc();
    bool have_wad = game_data_pick(
        "Doom",
        DOOM_WAD_DIR,
        ".wad",
        "Copy doom1.wad or\nfreedoom1.wad to:\n/ext/apps_data/doom/",
        wad);
    strlcpy(wad_path, furi_string_get_cstr(wad), sizeof(wad_path));
    furi_string_free(wad);

    if(!have_wad) {
        furi_timer_free(app.release_left);
        furi_timer_free(app.release_right);
        furi_timer_free(app.release_fire);
        furi_timer_free(app.release_use);
        furi_record_close(RECORD_GUI);
        return 0;
    }
    FURI_LOG_I(TAG, "IWAD %s", wad_path);

    /* Subscribe only now, so keys pressed in the file browser never reach
     * Doom's key queue. */
    app.input = furi_record_open(RECORD_INPUT_EVENTS);
    app.input_sub = furi_pubsub_subscribe(app.input, doom_input_callback, &app);

    /* Take exclusive display access — GUI service suspends its own commits. */
    app.canvas = gui_direct_draw_acquire(app.gui);

    /* Doom needs all the internal DRAM it can get. Since we reboot on exit,
     * we can tear down BT and release its controller memory (~80 KB). */
    FURI_LOG_I(TAG, "Free DRAM before BT stop: %zu", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    Bt* bt = furi_record_open(RECORD_BT);
    bt_stop_stack(bt);
    furi_record_close(RECORD_BT);
    esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
    FURI_LOG_I(TAG, "Free DRAM after BT release: %zu", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

    esp_lcd_panel_handle_t panel = furi_hal_display_get_panel_handle();
    uint16_t w = furi_hal_display_get_h_res();
    uint16_t h = furi_hal_display_get_v_res();

    if(!panel) {
        FURI_LOG_E(TAG, "no panel handle");
        goto cleanup;
    }

    /* The frame stripe must live in internal DMA RAM. Take it now, before the
     * I2S driver claims its DMA buffers; without it no frame reaches the
     * panel and the splash would just stay frozen. */
    doom_flipper_runtime_init(panel, w, h);
    if(!doom_flipper_alloc_stripe()) {
        FURI_LOG_E(TAG, "not enough DMA RAM for the display, exiting");
        goto cleanup;
    }

    /* The system sound policy (volume, Stealth) scales every sample in the
     * mixer. At 0 the I2S driver is never started, so nothing can reach the
     * speaker. */
    const float volume = furi_hal_speaker_policy_volume(FuriHalSpeakerCategoryNormal);
    FURI_LOG_I(TAG, "speaker volume %d%%", (int)(volume * 100.0f + 0.5f));

    /* Release the default speaker HAL so we can own I2S_NUM_0 outright for
     * Doom's SFX + music mixer. */
    furi_hal_speaker_deinit();
    if(volume <= 0.0f) {
        FURI_LOG_I(TAG, "sound is off, Doom runs silent");
    } else {
        if(!doom_i2s_init()) {
            FURI_LOG_E(TAG, "doom_i2s_init failed — Doom will run silent");
        }
    }

    FURI_LOG_I(TAG, "takeover %ux%u, booting doomgeneric", w, h);

    /* Show the splash image straight away so the user has something to look
     * at during WAD loading and Zone init (both take a few seconds). We
     * blit the RGB565 bitmap straight to the panel; the ST7789 driver
     * copies via DMA so we don't need to allocate a staging buffer. */
    if(DOOM_SPLASH_W == w && DOOM_SPLASH_H == h) {
        furi_hal_spi_bus_lock();
        esp_lcd_panel_draw_bitmap(panel, 0, 0, w, h, doom_splash_rgb565);
        furi_hal_spi_bus_unlock();
    }

    /* Boot Doom. doomgeneric_Create() blocks until Doom has fully initialized
     * (WAD loaded, menu ready) — we then pump doomgeneric_Tick() in a loop. */
    char arg0[] = "doom";
    char arg_iwad[] = "-iwad";
    char* argv[] = {arg0, arg_iwad, wad_path, NULL};
    int argc = 3;

    doomgeneric_Create(argc, argv);

    while(!app.quit) {
        doomgeneric_Tick();
    }

cleanup:
    doom_flipper_free_stripe();
    furi_pubsub_unsubscribe(app.input, app.input_sub);
    gui_direct_draw_release(app.gui);
    furi_record_close(RECORD_INPUT_EVENTS);
    furi_record_close(RECORD_GUI);

    FURI_LOG_I(TAG, "exit -> esp_restart()");
    esp_restart();
    return 0;
}
