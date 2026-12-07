#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The engine arena. Bruce uses 512000 bytes when PSRAM allows it. */
#define BJS_ARENA_SIZE (512 * 1024)
#define BJS_ARENA_SIZE_MIN (192 * 1024)
#define BJS_MAX_SCRIPT_SIZE (256 * 1024)
#define BJS_YIELD_INTERVAL_MS 100

extern const JSSTDLibraryDef bjs_stdlib;

BjsRuntime bjs_rt;

static uint32_t last_yield;

/* ---- argument and value helpers ---- */

JSValue bjs_throw_exit(JSContext* ctx) {
    bjs_rt.abort = true;
    return JS_ThrowInternalError(ctx, "Script exited");
}

int bjs_arg_int(JSContext* ctx, int argc, JSValue* argv, int i, int def) {
    if(i >= argc || !JS_IsNumber(ctx, argv[i])) return def;
    double d = 0;
    JS_ToNumber(ctx, &d, argv[i]);
    if(d != d) return def;
    if(d > 2147483647.0) return 2147483647;
    if(d < -2147483648.0) return (int)-2147483647 - 1;
    return (int)d;
}

double bjs_arg_double(JSContext* ctx, int argc, JSValue* argv, int i, double def) {
    if(i >= argc || !JS_IsNumber(ctx, argv[i])) return def;
    double d = def;
    JS_ToNumber(ctx, &d, argv[i]);
    return d;
}

bool bjs_arg_bool(JSContext* ctx, int argc, JSValue* argv, int i, bool def) {
    if(i >= argc || !JS_IsBool(argv[i])) return def;
    return JS_ToBool(ctx, argv[i]) != 0;
}

bool bjs_arg_is_string(JSContext* ctx, int argc, JSValue* argv, int i) {
    return i < argc && JS_IsString(ctx, argv[i]);
}

const char* bjs_arg_str(JSContext* ctx, int argc, JSValue* argv, int i, char* buf, size_t size) {
    if(i >= argc || !JS_IsString(ctx, argv[i]) || size == 0) return NULL;
    JSCStringBuf sb;
    size_t len = 0;
    const char* s = JS_ToCStringLen(ctx, &len, argv[i], &sb);
    if(!s) return NULL;
    if(len >= size) len = size - 1;
    memcpy(buf, s, len);
    buf[len] = '\0';
    return buf;
}

char* bjs_value_dup(JSContext* ctx, JSValue value, size_t* out_len) {
    JSCStringBuf sb;
    size_t len = 0;
    const char* s = JS_ToCStringLen(ctx, &len, value, &sb);
    if(!s) return NULL;
    char* copy = bjs_port_malloc_large(len + 1);
    if(!copy) return NULL;
    memcpy(copy, s, len);
    copy[len] = '\0';
    if(out_len) *out_len = len;
    return copy;
}

void bjs_resolve_path(const char* fs, const char* path, char* out, size_t size) {
    if(!path) path = "";
    if(strncmp(path, "/ext", 4) == 0 && (path[4] == '/' || path[4] == '\0')) {
        snprintf(out, size, "%s", path);
        return;
    }
    if(strncmp(path, "/int", 4) == 0 && (path[4] == '/' || path[4] == '\0')) {
        snprintf(out, size, "%s", path);
        return;
    }
    /* Bruce's "littlefs" is the internal flash. A plain path means the SD
     * card when one is mounted, else internal flash: unlike Bruce 1.17, new
     * files do not silently land in flash while a card is present. */
    const char* root = "/ext";
    if(fs) {
        if(strcmp(fs, "littlefs") == 0 || strcmp(fs, "flash") == 0 || strcmp(fs, "int") == 0) {
            root = "/int";
        }
    } else {
        BjsStat st;
        if(!bjs_port_fs_stat("/ext", &st) || !st.exists) root = "/int";
    }
    snprintf(out, size, "%s%s%s", root, path[0] == '/' ? "" : "/", path);
    /* drop a trailing slash except for the root itself */
    size_t len = strlen(out);
    if(len > 5 && out[len - 1] == '/') out[len - 1] = '\0';
}

bool bjs_arg_path(JSContext* ctx, JSValue arg, char* out, size_t size) {
    char path[BJS_PATH_MAX];
    char fs[16];
    if(JS_IsString(ctx, arg)) {
        JSValue a = arg;
        if(!bjs_arg_str(ctx, 1, &a, 0, path, sizeof(path))) return false;
        bjs_resolve_path(NULL, path, out, size);
        return true;
    }
    if(JS_IsObject(ctx, arg)) {
        JSGCRef ref;
        JSValue* obj = JS_PushGCRef(ctx, &ref);
        *obj = arg;
        const char* p = bjs_get_str(ctx, *obj, "path", path, sizeof(path));
        const char* f = bjs_get_str(ctx, *obj, "fs", fs, sizeof(fs));
        JS_PopGCRef(ctx, &ref);
        if(!p) return false;
        bjs_resolve_path(f, p, out, size);
        return true;
    }
    return false;
}

void bjs_set_str(JSContext* ctx, JSValue* obj, const char* key, const char* value) {
    JSValue v = JS_NewString(ctx, value ? value : "");
    JS_SetPropertyStr(ctx, *obj, key, v);
}

void bjs_set_int(JSContext* ctx, JSValue* obj, const char* key, int32_t value) {
    JSValue v = JS_NewInt32(ctx, value);
    JS_SetPropertyStr(ctx, *obj, key, v);
}

void bjs_set_double(JSContext* ctx, JSValue* obj, const char* key, double value) {
    JSValue v = JS_NewFloat64(ctx, value);
    JS_SetPropertyStr(ctx, *obj, key, v);
}

void bjs_set_bool(JSContext* ctx, JSValue* obj, const char* key, bool value) {
    JS_SetPropertyStr(ctx, *obj, key, JS_NewBool(value));
}

const char* bjs_get_str(JSContext* ctx, JSValue obj, const char* key, char* buf, size_t size) {
    JSValue v = JS_GetPropertyStr(ctx, obj, key);
    if(!JS_IsString(ctx, v)) return NULL;
    return bjs_arg_str(ctx, 1, &v, 0, buf, size);
}

bool bjs_get_int(JSContext* ctx, JSValue obj, const char* key, int* out) {
    JSValue v = JS_GetPropertyStr(ctx, obj, key);
    if(!JS_IsNumber(ctx, v)) return false;
    *out = bjs_arg_int(ctx, 1, &v, 0, *out);
    return true;
}

/* ---- screen and input ---- */

void bjs_present(bool force) {
    BjsSurface* s = &bjs_rt.screen;
    if(!bjs_rt.gui || !s->px) return;
    if(s->dirty_y0 >= s->dirty_y1) return;
    uint32_t t = bjs_port_millis();
    if(!force && (uint32_t)(t - bjs_rt.last_present) < BJS_PRESENT_INTERVAL_MS) return;
    bjs_port_present(s->px, s->w, s->dirty_y0, s->dirty_y1 - s->dirty_y0);
    s->dirty_y0 = s->dirty_y1 = 0;
    bjs_rt.last_present = t;
}

void bjs_poll_input(void) {
    if(!bjs_rt.gui) return;
    BjsInputEvent ev;
    while(bjs_port_input_poll(&ev)) {
        if(ev.key == BjsKeyEsc && ev.type == BjsPressLong) {
            bjs_rt.abort = true;
            continue;
        }
        /* With setLongPress(true) holds and repeats count as presses. */
        if(ev.type != BjsPressShort && !bjs_rt.long_press) continue;
        bjs_rt.key_any = true;
        switch(ev.key) {
        case BjsKeyPrev:
        case BjsKeyLeft:
            bjs_rt.key_prev = true;
            break;
        case BjsKeyNext:
        case BjsKeyRight:
            bjs_rt.key_next = true;
            break;
        case BjsKeySel:
            bjs_rt.key_sel = true;
            break;
        case BjsKeyEsc:
            bjs_rt.key_esc = true;
            break;
        default:
            break;
        }
    }
}

/* Forgets presses the script has not read. Events still queued in the
 * port are kept: they were made while the new screen was coming up. */
void bjs_clear_keys(void) {
    bjs_rt.key_prev = bjs_rt.key_next = bjs_rt.key_sel = bjs_rt.key_esc = bjs_rt.key_any = false;
}

BjsKey bjs_wait_key(void) {
    if(!bjs_rt.gui) return BjsKeyEsc;
    bjs_present(true);
    while(!bjs_rt.abort) {
        BjsInputEvent ev;
        while(bjs_port_input_poll(&ev)) {
            if(ev.key == BjsKeyEsc && ev.type == BjsPressLong) {
                bjs_rt.abort = true;
                return BjsKeyNone;
            }
            if(ev.type == BjsPressShort || ev.type == BjsPressRepeat) {
                if(ev.key == BjsKeyLeft) return BjsKeyPrev;
                if(ev.key == BjsKeyRight) return BjsKeyNext;
                return ev.key;
            }
        }
        bjs_port_delay(10);
    }
    return BjsKeyNone;
}

int bjs_interrupt_handler(JSContext* ctx, void* opaque) {
    (void)ctx;
    (void)opaque;
    bjs_poll_input();
    uint32_t t = bjs_port_millis();
    if(bjs_rt.screen.dirty_y0 < bjs_rt.screen.dirty_y1 &&
       (uint32_t)(t - bjs_rt.last_present) >= 2 * BJS_PRESENT_INTERVAL_MS) {
        bjs_present(true);
    }
    if((uint32_t)(t - last_yield) >= BJS_YIELD_INTERVAL_MS) {
        /* Lets lower priority tasks run during busy loops without delay(). */
        bjs_port_delay(1);
        last_yield = bjs_port_millis();
    }
    return bjs_rt.abort ? 1 : 0;
}

/* ---- timers ---- */

int bjs_timer_add(JSContext* ctx, JSValue func, uint32_t delay, bool repeat, bool main) {
    for(int i = 0; i < BJS_MAX_TIMERS; i++) {
        BjsTimer* t = &bjs_rt.timers[i];
        if(t->used) continue;
        JSValue* pf = JS_AddGCRef(ctx, &t->func);
        *pf = func;
        t->used = true;
        t->repeat = repeat;
        t->main = main;
        t->interval = delay;
        t->due = bjs_port_millis() + delay;
        return i;
    }
    return -1;
}

static void timer_free(JSContext* ctx, BjsTimer* t) {
    if(!t->used) return;
    JS_DeleteGCRef(ctx, &t->func);
    t->used = false;
}

void bjs_timers_clear(JSContext* ctx) {
    for(int i = 0; i < BJS_MAX_TIMERS; i++) timer_free(ctx, &bjs_rt.timers[i]);
}

JSValue bjs_set_timeout(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "not a function");
    int delay = bjs_arg_int(ctx, argc, argv, 1, 0);
    if(delay < 0) delay = 0;
    int id = bjs_timer_add(ctx, argv[0], (uint32_t)delay, false, false);
    if(id < 0) return JS_ThrowInternalError(ctx, "too many timers");
    return JS_NewInt32(ctx, id);
}

JSValue bjs_set_interval(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "not a function");
    int delay = bjs_arg_int(ctx, argc, argv, 1, 0);
    if(delay < 0) delay = 0;
    int id = bjs_timer_add(ctx, argv[0], (uint32_t)delay, true, false);
    if(id < 0) return JS_ThrowInternalError(ctx, "too many timers");
    return JS_NewInt32(ctx, id);
}

JSValue bjs_clear_timeout(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int id = bjs_arg_int(ctx, argc, argv, 0, -1);
    if(id >= 0 && id < BJS_MAX_TIMERS) timer_free(ctx, &bjs_rt.timers[id]);
    return JS_UNDEFINED;
}

JSValue bjs_runtime_main(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "not a function");
    int id = bjs_timer_add(ctx, argv[0], 0, true, true);
    if(id < 0) return JS_ThrowInternalError(ctx, "too many timers");
    return JS_NewInt32(ctx, id);
}

JSValue bjs_runtime_to_background(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    /* Background scripts are not supported: the script keeps the screen. */
    bjs_rt.foreground = false;
    return JS_UNDEFINED;
}

JSValue bjs_runtime_to_foreground(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_rt.foreground = true;
    return JS_UNDEFINED;
}

JSValue bjs_runtime_is_foreground(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewBool(bjs_rt.foreground);
}

/* Runs timers until none are left, the script exits or a callback throws. */
void bjs_timers_run(JSContext* ctx, JSValue* exception) {
    while(!bjs_rt.abort) {
        bool any = false;
        uint32_t now = bjs_port_millis();
        int32_t wait = 100;
        bool fired = false;
        for(int i = 0; i < BJS_MAX_TIMERS; i++) {
            BjsTimer* t = &bjs_rt.timers[i];
            if(!t->used) continue;
            any = true;
            int32_t left = (int32_t)(t->due - now);
            if(left > 0) {
                if(left < wait) wait = left;
                continue;
            }
            if(JS_StackCheck(ctx, 2)) {
                *exception = JS_GetException(ctx);
                return;
            }
            JS_PushArg(ctx, t->func.val);
            JS_PushArg(ctx, JS_NULL);
            if(t->repeat) {
                t->due += t->interval;
                if((int32_t)(t->due - now) < 0) t->due = now + t->interval;
            } else {
                timer_free(ctx, t);
            }
            JSValue ret = JS_Call(ctx, 0);
            if(JS_IsException(ret)) {
                *exception = JS_GetException(ctx);
                return;
            }
            fired = true;
            break;
        }
        if(!any) return;
        bjs_present(true);
        if(!fired) {
            bjs_poll_input();
            bjs_port_delay(wait > 10 ? 10 : (uint32_t)(wait > 0 ? wait : 1));
        }
    }
}

/* ---- running a script ---- */

static void set_global_str(JSContext* ctx, const char* name, const char* value) {
    JSValue v = JS_NewString(ctx, value);
    JSValue g = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, g, name, v);
}

static void set_global_int(JSContext* ctx, const char* name, int32_t value) {
    JSValue v = JS_NewInt32(ctx, value);
    JSValue g = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, g, name, v);
}

static void set_globals(JSContext* ctx) {
    set_global_str(ctx, "__filepath", bjs_rt.filepath);
    set_global_str(ctx, "__dirpath", bjs_rt.dirpath);
    set_global_str(ctx, "BRUCE_VERSION", BJS_VERSION);
    set_global_int(ctx, "BRUCE_PRICOLOR", BJS_PRI_COLOR);
    set_global_int(ctx, "BRUCE_SECCOLOR", BJS_SEC_COLOR);
    set_global_int(ctx, "BRUCE_BGCOLOR", BJS_BG_COLOR);
    /* Arduino constants used with gpio.* */
    set_global_int(ctx, "HIGH", 1);
    set_global_int(ctx, "LOW", 0);
    set_global_int(ctx, "INPUT", 0x01);
    set_global_int(ctx, "OUTPUT", 0x03);
    set_global_int(ctx, "PULLUP", 0x04);
    set_global_int(ctx, "INPUT_PULLUP", 0x05);
    set_global_int(ctx, "PULLDOWN", 0x08);
    set_global_int(ctx, "INPUT_PULLDOWN", 0x09);
}

/* Logs engine messages (JS_PrintValue, errors) to the serial console. */
static void log_func(void* opaque, const void* buf, size_t len) {
    (void)opaque;
    bjs_port_serial_write(buf, len);
}

static bool is_exit_error(JSContext* ctx, JSValue exc) {
    if(bjs_rt.abort) return true;
    if(!JS_IsError(ctx, exc)) return false;
    char msg[32];
    return bjs_get_str(ctx, exc, "message", msg, sizeof(msg)) && strcmp(msg, "Script exited") == 0;
}

static void describe_exception(JSContext* ctx, JSValue exc, char* out, size_t size) {
    JSGCRef ref;
    JSValue* e = JS_PushGCRef(ctx, &ref);
    *e = exc;
    char text[160];
    char stack[256];
    text[0] = stack[0] = '\0';
    /* String(err) is "TypeError: message" */
    char* s = bjs_value_dup(ctx, *e, NULL);
    snprintf(text, sizeof(text), "%s", s ? s : "JS error");
    if(s) bjs_port_free_large(s);
    if(JS_IsError(ctx, *e)) bjs_get_str(ctx, *e, "stack", stack, sizeof(stack));
    JS_PopGCRef(ctx, &ref);
    if(stack[0]) {
        snprintf(out, size, "%s\n%s", text, stack);
    } else {
        snprintf(out, size, "%s", text);
    }
}

static void split_path(const char* path) {
    bjs_rt.filepath[0] = '\0';
    bjs_rt.dirpath[0] = '\0';
    if(!path) {
        snprintf(bjs_rt.filepath, sizeof(bjs_rt.filepath), "/scripts/index.js");
        snprintf(bjs_rt.dirpath, sizeof(bjs_rt.dirpath), "/scripts");
        return;
    }
    /* Scripts see SD paths without the "/ext" prefix, like on Bruce. */
    const char* p = path;
    if(strncmp(p, "/ext/", 5) == 0) p += 4;
    snprintf(bjs_rt.filepath, sizeof(bjs_rt.filepath), "%s", p);
    snprintf(bjs_rt.dirpath, sizeof(bjs_rt.dirpath), "%s", p);
    char* slash = strrchr(bjs_rt.dirpath, '/');
    if(slash == bjs_rt.dirpath) {
        slash[1] = '\0';
    } else if(slash) {
        *slash = '\0';
    } else {
        snprintf(bjs_rt.dirpath, sizeof(bjs_rt.dirpath), "/");
    }
}

static bool screen_alloc(void) {
    BjsSurface* s = &bjs_rt.screen;
    s->w = bjs_port_screen_width();
    s->h = bjs_port_screen_height();
    s->px = bjs_port_malloc_large((size_t)s->w * s->h * sizeof(uint16_t));
    if(!s->px) return false;
    bjs_gfx_init_text(s);
    bjs_gfx_fill(s, BJS_BG_COLOR);
    bjs_present(true);
    return true;
}

static void screen_free(void) {
    if(bjs_rt.screen.px) {
        bjs_port_free_large(bjs_rt.screen.px);
        bjs_rt.screen.px = NULL;
    }
}

bool bjs_run(
    const char* source,
    size_t len,
    const char* path,
    const BjsRunOptions* options,
    BjsResult* result) {
    uint32_t t0 = bjs_port_millis();
    memset(result, 0, sizeof(*result));
    memset(&bjs_rt, 0, sizeof(bjs_rt));
    bjs_rt.gui = options && options->gui;
    bjs_rt.foreground = true;
    split_path(path);

    size_t arena_size = BJS_ARENA_SIZE;
    void* arena = bjs_port_malloc_large(arena_size);
    if(!arena) {
        arena_size = BJS_ARENA_SIZE_MIN;
        arena = bjs_port_malloc_large(arena_size);
    }
    if(!arena) {
        snprintf(result->message, sizeof(result->message), "Not enough memory for the JS engine");
        return false;
    }

    if(bjs_rt.gui && !screen_alloc()) {
        bjs_port_free_large(arena);
        snprintf(result->message, sizeof(result->message), "Not enough memory for the screen");
        return false;
    }
    bjs_port_session_begin(bjs_rt.gui);
    result->started = true;

    JSContext* ctx = JS_NewContext(arena, arena_size, &bjs_stdlib);
    bjs_rt.ctx = ctx;
    JS_SetLogFunc(ctx, log_func);
    JS_SetInterruptHandler(ctx, bjs_interrupt_handler);
    JS_SetRandomSeed(ctx, ((uint64_t)bjs_port_millis() << 32) ^ (uintptr_t)arena);
    set_globals(ctx);
    last_yield = bjs_port_millis();

    int flags = options && options->return_value ? JS_EVAL_RETVAL : 0;
    JSValue code = JS_Parse(ctx, source, len, bjs_rt.filepath, flags);
    uint32_t t_start = bjs_port_millis();
    result->start_ms = t_start - t0;

    JSValue exception = JS_UNDEFINED;
    bool failed = false;
    if(JS_IsException(code)) {
        exception = JS_GetException(ctx);
        failed = true;
    } else {
        JSValue ret = JS_Run(ctx, code);
        if(JS_IsException(ret)) {
            exception = JS_GetException(ctx);
            failed = true;
        } else {
            if(options && options->return_value) {
                char* s = bjs_value_dup(ctx, ret, NULL);
                if(s) {
                    snprintf(result->message, sizeof(result->message), "%s", s);
                    bjs_port_free_large(s);
                }
            }
            exception = JS_UNDEFINED;
            bjs_timers_run(ctx, &exception);
            failed = !JS_IsUndefined(exception);
        }
    }
    result->run_ms = bjs_port_millis() - t_start;
    bjs_present(true);

    if(failed && is_exit_error(ctx, exception)) {
        result->aborted = true;
        failed = false;
    } else if(failed) {
        describe_exception(ctx, exception, result->message, sizeof(result->message));
        bjs_port_serial_write(result->message, strlen(result->message));
        bjs_port_serial_write("\r\n", 2);
    }
    result->ok = !failed;

    bjs_timers_clear(ctx);
    JS_FreeContext(ctx);
    bjs_rt.ctx = NULL;
    bjs_port_free_large(arena);

    if(failed && bjs_rt.gui && bjs_rt.screen.px) {
        bjs_rt.abort = false;
        bjs_ui_error_screen("Error", result->message);
    }
    bjs_port_session_end();
    screen_free();
    return result->ok;
}

bool bjs_ui_session_begin(void) {
    memset(&bjs_rt, 0, sizeof(bjs_rt));
    bjs_rt.gui = true;
    bjs_rt.foreground = true;
    if(!screen_alloc()) return false;
    bjs_port_session_begin(true);
    return true;
}

void bjs_ui_session_end(void) {
    bjs_port_session_end();
    screen_free();
    bjs_rt.gui = false;
}

bool bjs_run_file(const char* path, const BjsRunOptions* options, BjsResult* result) {
    memset(result, 0, sizeof(*result));
    BjsStat st;
    if(!bjs_port_fs_stat(path, &st) || !st.exists || st.is_dir) {
        snprintf(result->message, sizeof(result->message), "Cannot open %s", path);
        return false;
    }
    if(st.size == 0 || st.size > BJS_MAX_SCRIPT_SIZE) {
        snprintf(
            result->message,
            sizeof(result->message),
            "Script empty or too large (max %d KB)",
            BJS_MAX_SCRIPT_SIZE / 1024);
        return false;
    }
    size_t len = 0;
    char* source = bjs_port_fs_read_all(path, &len);
    if(!source) {
        snprintf(result->message, sizeof(result->message), "Cannot read %s", path);
        return false;
    }
    bool ok = bjs_run(source, len, path, options, result);
    bjs_port_free_large(source);
    return ok;
}
