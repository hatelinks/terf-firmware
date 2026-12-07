/* dialog.* and TextViewer (dialog_js.cpp in Bruce). */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

JSValue js_object_keys(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv);

#define TEXT_MAX 512

static char* dup_cstr(JSContext* ctx, JSValue v) {
    JSCStringBuf sb;
    size_t len = 0;
    const char* s = JS_ToCStringLen(ctx, &len, v, &sb);
    if(!s) return NULL;
    char* out = malloc(len + 1);
    if(!out) return NULL;
    memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

static JSValue done(JSContext* ctx, JSValue v) {
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    return v;
}

JSValue bjs_dialog_message(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char text[TEXT_MAX];
    char left[32], center[32], right[32];
    const char* l = NULL;
    const char* c = NULL;
    const char* r = NULL;
    if(!bjs_arg_str(ctx, argc, argv, 0, text, sizeof(text))) {
        return JS_ThrowTypeError(ctx, "dialog.message(msg:string, buttons?:object)");
    }
    if(argc > 1 && JS_IsObject(ctx, argv[1])) {
        l = bjs_get_str(ctx, argv[1], "left", left, sizeof(left));
        c = bjs_get_str(ctx, argv[1], "center", center, sizeof(center));
        r = bjs_get_str(ctx, argv[1], "right", right, sizeof(right));
    }
    int sel = bjs_ui_message(text, l, c, r);
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    /* Bruce returns the left or center label, and "right" otherwise. */
    if(sel == 0 && l) return JS_NewString(ctx, l);
    if(sel == 1 && c) return JS_NewString(ctx, c);
    return JS_NewString(ctx, "right");
}

static JSValue notice(JSContext* ctx, int argc, JSValue* argv, BjsNoticeKind kind) {
    char text[TEXT_MAX];
    if(!bjs_arg_str(ctx, argc, argv, 0, text, sizeof(text))) return JS_UNDEFINED;
    bool wait = argc > 1 && JS_IsBool(argv[1]) && JS_ToBool(ctx, argv[1]);
    bjs_ui_notice(kind, text, wait);
    return done(ctx, JS_UNDEFINED);
}

JSValue bjs_dialog_info(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return notice(ctx, argc, argv, BjsNoticeInfo);
}

JSValue bjs_dialog_success(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return notice(ctx, argc, argv, BjsNoticeSuccess);
}

JSValue bjs_dialog_warning(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return notice(ctx, argc, argv, BjsNoticeWarning);
}

JSValue bjs_dialog_error(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return notice(ctx, argc, argv, BjsNoticeError);
}

/* ---- choice ---- */

typedef struct {
    char** labels;
    char** values;
    int count;
    int cap;
} Choices;

static void choices_add(Choices* ch, char* label, char* value) {
    if(!label || !value || ch->count >= 256) {
        free(label);
        free(value);
        return;
    }
    if(ch->count == ch->cap) {
        int cap = ch->cap ? ch->cap * 2 : 16;
        char** nl = realloc(ch->labels, cap * sizeof(char*));
        if(!nl) goto fail;
        ch->labels = nl;
        char** nv = realloc(ch->values, cap * sizeof(char*));
        if(!nv) goto fail;
        ch->values = nv;
        ch->cap = cap;
    }
    ch->labels[ch->count] = label;
    ch->values[ch->count] = value;
    ch->count++;
    return;
fail:
    free(label);
    free(value);
}

static void choices_free(Choices* ch) {
    for(int i = 0; i < ch->count; i++) {
        free(ch->labels[i]);
        free(ch->values[i]);
    }
    free(ch->labels);
    free(ch->values);
}

static int array_length(JSContext* ctx, JSValue arr) {
    JSValue l = JS_GetPropertyStr(ctx, arr, "length");
    int n = 0;
    if(JS_IsNumber(ctx, l)) JS_ToInt32(ctx, &n, l);
    return n;
}

/* choice(string[] | [label, value][] | {label: value}) -> value or "" */
JSValue bjs_dialog_choice(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsObject(ctx, argv[0])) {
        return JS_ThrowTypeError(ctx, "dialogChoice: Choice argument must be object or array.");
    }
    Choices ch = {0};
    JSGCRef list_ref, item_ref;
    JSValue* list = JS_PushGCRef(ctx, &list_ref);
    JSValue* item = JS_PushGCRef(ctx, &item_ref);
    *list = argv[0];
    if(JS_GetClassID(ctx, *list) == JS_CLASS_ARRAY) {
        int n = array_length(ctx, *list);
        for(int i = 0; i < n; i++) {
            *item = JS_GetPropertyUint32(ctx, *list, i);
            if(JS_IsString(ctx, *item)) {
                choices_add(&ch, dup_cstr(ctx, *item), dup_cstr(ctx, *item));
            } else if(
                JS_IsObject(ctx, *item) && JS_GetClassID(ctx, *item) == JS_CLASS_ARRAY &&
                array_length(ctx, *item) >= 2) {
                JSValue k = JS_GetPropertyUint32(ctx, *item, 0);
                if(!JS_IsString(ctx, k)) continue;
                char* label = dup_cstr(ctx, k);
                JSValue v = JS_GetPropertyUint32(ctx, *item, 1);
                if(!JS_IsString(ctx, v)) {
                    free(label);
                    continue;
                }
                choices_add(&ch, label, dup_cstr(ctx, v));
            }
        }
    } else {
        JSValue keys = js_object_keys(ctx, NULL, 1, list);
        if(!JS_IsException(keys)) {
            JSGCRef keys_ref;
            JSValue* pkeys = JS_PushGCRef(ctx, &keys_ref);
            *pkeys = keys;
            int n = array_length(ctx, *pkeys);
            for(int i = 0; i < n; i++) {
                *item = JS_GetPropertyUint32(ctx, *pkeys, i);
                char* label = dup_cstr(ctx, *item);
                if(!label) continue;
                JSValue v = JS_GetPropertyStr(ctx, *list, label);
                if(!JS_IsString(ctx, v)) {
                    free(label);
                    continue;
                }
                choices_add(&ch, label, dup_cstr(ctx, v));
            }
            JS_PopGCRef(ctx, &keys_ref);
        }
    }
    JS_PopGCRef(ctx, &item_ref);
    JS_PopGCRef(ctx, &list_ref);

    int sel = ch.count ? bjs_ui_menu("", (const char* const*)ch.labels, ch.count, 0) : -1;
    JSValue result = JS_UNDEFINED;
    if(!bjs_rt.abort) result = JS_NewString(ctx, sel >= 0 ? ch.values[sel] : "");
    choices_free(&ch);
    return done(ctx, result);
}

/* ---- files ---- */

static void resolve_existing(const char* path, char* out, size_t size) {
    bjs_resolve_path(NULL, path, out, size);
    BjsStat st;
    if(bjs_port_fs_stat(out, &st) && st.exists) return;
    if(strncmp(path, "/ext", 4) == 0 || strncmp(path, "/int", 4) == 0) return;
    char alt[BJS_PATH_MAX];
    bjs_resolve_path("littlefs", path, alt, sizeof(alt));
    if(bjs_port_fs_stat(alt, &st) && st.exists) snprintf(out, size, "%s", alt);
}

JSValue bjs_dialog_pick_file(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX] = "/";
    char ext[64] = "*";
    char dir[BJS_PATH_MAX];
    char out[BJS_PATH_MAX];
    bjs_arg_str(ctx, argc, argv, 0, path, sizeof(path));
    bjs_arg_str(ctx, argc, argv, 1, ext, sizeof(ext));
    resolve_existing(path, dir, sizeof(dir));
    bool ok = bjs_ui_pick_file(dir, ext, out, sizeof(out));
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    return JS_NewString(ctx, ok ? out : "");
}

JSValue bjs_dialog_view_file(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    char full[BJS_PATH_MAX];
    if(!bjs_arg_str(ctx, argc, argv, 0, path, sizeof(path))) return JS_UNDEFINED;
    resolve_existing(path, full, sizeof(full));
    size_t len = 0;
    char* text = bjs_port_fs_read_all(full, &len);
    if(!text) return JS_UNDEFINED;
    const char* name = strrchr(full, '/');
    bjs_ui_view_text(name ? name + 1 : full, text);
    bjs_port_free_large(text);
    return done(ctx, JS_UNDEFINED);
}

JSValue bjs_dialog_view_text(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsString(ctx, argv[0])) return JS_UNDEFINED;
    char title[64] = "";
    bjs_arg_str(ctx, argc, argv, 1, title, sizeof(title));
    char* text = bjs_value_dup(ctx, argv[0], NULL);
    if(!text) return JS_ThrowOutOfMemory(ctx);
    bjs_ui_view_text(title, text);
    bjs_port_free_large(text);
    return done(ctx, JS_UNDEFINED);
}

JSValue bjs_dialog_draw_status_bar(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_ui_status_bar();
    return JS_UNDEFINED;
}

/* ---- TextViewer ---- */

void bjs_textviewer_finalizer(JSContext* ctx, void* opaque) {
    (void)ctx;
    bjs_textview_free(opaque);
}

static int opt_int(JSContext* ctx, JSValue obj, const char* key, int def) {
    int v = def;
    bjs_get_int(ctx, obj, key, &v);
    return v;
}

JSValue bjs_dialog_create_text_viewer(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsString(ctx, argv[0])) {
        return JS_ThrowTypeError(ctx, "TextViewer requires text");
    }
    int w = bjs_port_screen_width(), h = bjs_port_screen_height();
    int size = 1, x = 10, y = 10, tw = w - 10, th = h - 10;
    if(argc > 1 && JS_IsObject(ctx, argv[1])) {
        size = opt_int(ctx, argv[1], "fontSize", size);
        x = opt_int(ctx, argv[1], "startX", x);
        y = opt_int(ctx, argv[1], "startY", y);
        tw = opt_int(ctx, argv[1], "width", tw);
        th = opt_int(ctx, argv[1], "height", th);
    }
    /* Bruce passes width/height as the far edge on this board. */
    if(x + tw > w) tw = w - x;
    if(y + th > h) th = h - y;
    BjsTextView* tv = bjs_textview_alloc(x, y, tw, th, size);
    if(!tv) return JS_ThrowOutOfMemory(ctx);
    char* text = bjs_value_dup(ctx, argv[0], NULL);
    if(text) {
        bjs_textview_set_text(tv, text);
        bjs_port_free_large(text);
    }
    JSValue obj = JS_NewObjectClassUser(ctx, BJS_CLASS_TEXTVIEWER);
    if(JS_IsException(obj)) {
        bjs_textview_free(tv);
        return obj;
    }
    JS_SetOpaque(ctx, obj, tv);
    return obj;
}

static BjsTextView* viewer(JSContext* ctx, JSValue* this_val) {
    if(!this_val || !JS_IsObject(ctx, *this_val)) return NULL;
    if(JS_GetClassID(ctx, *this_val) != BJS_CLASS_TEXTVIEWER) return NULL;
    return JS_GetOpaque(ctx, *this_val);
}

#define VIEWER()                                                              \
    BjsTextView* tv = viewer(ctx, this_val);                                  \
    if(!tv) return JS_ThrowTypeError(ctx, "TextViewer: does not exist")

JSValue bjs_textviewer_draw(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    bjs_textview_draw(tv);
    return JS_UNDEFINED;
}

static void scroll_to(BjsTextView* tv, int line) {
    int max_first = tv->line_count - bjs_textview_visible_lines(tv);
    if(line > max_first) line = max_first;
    if(line < 0) line = 0;
    tv->first = line;
}

JSValue bjs_textviewer_scroll_up(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    scroll_to(tv, tv->first - 1);
    return JS_UNDEFINED;
}

JSValue bjs_textviewer_scroll_down(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    scroll_to(tv, tv->first + 1);
    return JS_UNDEFINED;
}

JSValue bjs_textviewer_scroll_to_line(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    VIEWER();
    scroll_to(tv, bjs_arg_int(ctx, argc, argv, 0, 0));
    return JS_UNDEFINED;
}

JSValue bjs_textviewer_get_line(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    VIEWER();
    int l = bjs_arg_int(ctx, argc, argv, 0, 0);
    if(l < 0 || l >= tv->line_count) return JS_NewString(ctx, "");
    return JS_NewStringLen(ctx, tv->text + tv->lines[l], tv->lengths[l]);
}

JSValue bjs_textviewer_get_max_lines(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    return JS_NewInt32(ctx, tv->line_count);
}

JSValue bjs_textviewer_get_visible_text(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    if(!tv->line_count) return JS_NewString(ctx, "");
    int last = tv->first + bjs_textview_visible_lines(tv);
    if(last > tv->line_count) last = tv->line_count;
    int start = tv->lines[tv->first];
    int end = tv->lines[last - 1] + tv->lengths[last - 1];
    return JS_NewStringLen(ctx, tv->text + start, end - start);
}

JSValue bjs_textviewer_clear(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)argc;
    (void)argv;
    VIEWER();
    bjs_textview_set_text(tv, NULL);
    return JS_UNDEFINED;
}

JSValue bjs_textviewer_set_text(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    VIEWER();
    if(argc > 0 && JS_IsString(ctx, argv[0])) {
        char* text = bjs_value_dup(ctx, argv[0], NULL);
        if(!text) return JS_ThrowOutOfMemory(ctx);
        /* The viewer may have moved while copying: look it up again. */
        tv = viewer(ctx, this_val);
        if(tv) bjs_textview_set_text(tv, text);
        bjs_port_free_large(text);
    }
    return JS_UNDEFINED;
}

JSValue bjs_textviewer_close(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    JSValue obj = JS_UNDEFINED;
    if(argc > 0 && JS_IsObject(ctx, argv[0])) {
        obj = argv[0];
    } else if(this_val && JS_IsObject(ctx, *this_val)) {
        obj = *this_val;
    }
    if(JS_IsUndefined(obj) || JS_GetClassID(ctx, obj) != BJS_CLASS_TEXTVIEWER) return JS_UNDEFINED;
    void* opaque = JS_GetOpaque(ctx, obj);
    if(opaque) {
        bjs_textview_free(opaque);
        JS_SetOpaque(ctx, obj, NULL);
    }
    return JS_UNDEFINED;
}
