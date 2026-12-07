/* Bruce JS runtime internals shared by the module bindings. */
#pragma once

#include "bjs.h"
#include "bjs_classes.h"
#include "bjs_gfx.h"
#include "bjs_port.h"

#include <mquickjs.h>
#include <bjs_natives.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BJS_MAX_TIMERS 16
#define BJS_PATH_MAX 256
#define BJS_PRESENT_INTERVAL_MS 16

/* Bruce default theme (src/core/theme.h) */
#define BJS_PRI_COLOR 0xA80F
#define BJS_SEC_COLOR 0x880F
#define BJS_BG_COLOR 0x0000

typedef struct {
    bool used;
    bool repeat;
    bool main; /* runtime.main() loop function */
    uint32_t due;
    uint32_t interval;
    JSGCRef func;
} BjsTimer;

typedef struct {
    JSContext* ctx;
    bool gui;
    BjsSurface screen;
    uint32_t last_present;
    bool present_pending;

    /* edge flags consumed by keyboard.get*Press() */
    bool key_prev, key_next, key_sel, key_esc, key_any;
    bool long_press; /* keyboard.setLongPress(true): repeats count as presses */
    bool abort; /* long Back or exit(): unwind the script */
    bool foreground;

    BjsTimer timers[BJS_MAX_TIMERS];

    char filepath[BJS_PATH_MAX];
    char dirpath[BJS_PATH_MAX];

    /* Yellow zone acknowledgement, asked once per script run. */
    bool tx_confirmed;
    bool tx_refused;

    uint32_t subghz_frequency;
} BjsRuntime;

extern BjsRuntime bjs_rt;

/* ---- engine helpers ---- */

/* Error used to unwind the script on exit() or a long Back press. Not shown
 * to the user. */
JSValue bjs_throw_exit(JSContext* ctx);

/* Argument helpers follow Bruce: a value of the wrong type means "use the
 * default". */
int bjs_arg_int(JSContext* ctx, int argc, JSValue* argv, int i, int def);
double bjs_arg_double(JSContext* ctx, int argc, JSValue* argv, int i, double def);
bool bjs_arg_bool(JSContext* ctx, int argc, JSValue* argv, int i, bool def);
bool bjs_arg_is_string(JSContext* ctx, int argc, JSValue* argv, int i);
/* Copies a string argument into `buf` (truncating). Returns NULL if the
 * argument is not a string. The copy stays valid across allocations. */
const char* bjs_arg_str(JSContext* ctx, int argc, JSValue* argv, int i, char* buf, size_t size);
/* Converts any value to a string and copies it to the heap
 * (bjs_port_malloc_large). Returns NULL on failure. */
char* bjs_value_dup(JSContext* ctx, JSValue value, size_t* out_len);

/* Path argument: "path" or {fs: "sd"|"littlefs", path: "path"}. Writes the
 * resolved Furi path ("/ext/..." or "/int/...") to `out`. Paths keep working
 * if a script already passes "/ext/..." or "/int/...". */
bool bjs_arg_path(JSContext* ctx, JSValue arg, char* out, size_t size);
void bjs_resolve_path(const char* fs, const char* path, char* out, size_t size);

/* Property setters for objects held through a GC reference. */
void bjs_set_str(JSContext* ctx, JSValue* obj, const char* key, const char* value);
void bjs_set_int(JSContext* ctx, JSValue* obj, const char* key, int32_t value);
void bjs_set_double(JSContext* ctx, JSValue* obj, const char* key, double value);
void bjs_set_bool(JSContext* ctx, JSValue* obj, const char* key, bool value);
/* Reads obj[key] as a string into buf; returns NULL if missing or not a
 * string. */
const char* bjs_get_str(JSContext* ctx, JSValue obj, const char* key, char* buf, size_t size);
bool bjs_get_int(JSContext* ctx, JSValue obj, const char* key, int* out);

/* ---- screen and input ---- */

/* Sends the changed rows of the screen to the panel. Without `force`, at
 * most once per BJS_PRESENT_INTERVAL_MS. */
void bjs_present(bool force);
/* Drains pending input into the edge flags. A long Back sets `abort`. */
void bjs_poll_input(void);
/* Interrupt handler for the engine: polls input and presents pending frames
 * from long running loops. */
int bjs_interrupt_handler(JSContext* ctx, void* opaque);

/* Blocking wait for the next key press, used by dialogs and menus.
 * Returns BjsKeyNone if the script is being aborted. */
BjsKey bjs_wait_key(void);
void bjs_clear_keys(void);

/* ---- timers ---- */
void bjs_timers_run(JSContext* ctx, JSValue* exception);
void bjs_timers_clear(JSContext* ctx);
int bjs_timer_add(JSContext* ctx, JSValue func, uint32_t delay, bool repeat, bool main);

/* ---- built-in UI drawn on the screen surface ---- */
typedef enum {
    BjsNoticeInfo,
    BjsNoticeSuccess,
    BjsNoticeWarning,
    BjsNoticeError,
} BjsNoticeKind;

void bjs_ui_notice(BjsNoticeKind kind, const char* text, bool wait);
/* Returns the chosen button index (0 left, 1 center, 2 right) or -1. */
int bjs_ui_message(const char* text, const char* left, const char* center, const char* right);
/* Returns the selected index or -1 on Back. */
int bjs_ui_menu(const char* title, const char* const* items, int count, int selected);
/* Text entry with the wheel. `mode` 0 text, 1 numbers, 2 hex. Returns false
 * on cancel. `buf` holds the initial value and receives the result. */
bool bjs_ui_keyboard(const char* title, char* buf, size_t size, int max_len, bool mask, int mode);
/* File browser starting at `dir` (resolved path). `ext` filters by
 * extension ("*" or "js|bjs"). Writes the chosen resolved path to `out`. */
bool bjs_ui_pick_file(const char* dir, const char* ext, char* out, size_t size);
/* Scrollable read-only text, closed with Back. */
void bjs_ui_view_text(const char* title, const char* text);
void bjs_ui_status_bar(void);
void bjs_ui_error_screen(const char* title, const char* text);
/* Yellow zone notice before the first transmission of a run. Returns true
 * if the user allowed it. */
bool bjs_ui_confirm_transmit(const char* what);
/* Wi-Fi network picker with password entry. */
bool bjs_ui_wifi_connect(void);

/* Text viewer used by dialog.viewText and the TextViewer class. */
typedef struct {
    char* text; /* bjs_port_malloc_large */
    int* lines; /* start offsets of wrapped lines */
    int* lengths;
    int line_count;
    int first;
    int x, y, w, h;
    int size;
} BjsTextView;

BjsTextView* bjs_textview_alloc(int x, int y, int w, int h, int size);
void bjs_textview_free(BjsTextView* tv);
void bjs_textview_set_text(BjsTextView* tv, const char* text);
void bjs_textview_draw(BjsTextView* tv);
int bjs_textview_visible_lines(const BjsTextView* tv);

#ifdef __cplusplus
}
#endif
