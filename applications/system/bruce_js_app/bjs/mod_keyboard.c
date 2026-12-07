/* keyboard.* (keyboard_js.cpp in Bruce). */
#include "bjs_i.h"

#include <stdio.h>
#include <string.h>

/* Bruce's check(): reading a key consumes it and the "any key" flag. */
static JSValue take(JSContext* ctx, bool* flag) {
    bjs_poll_input();
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    bjs_present(false);
    if(!*flag) return JS_FALSE;
    *flag = false;
    bjs_rt.key_any = false;
    return JS_TRUE;
}

JSValue bjs_keyboard_get_prev_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return take(ctx, &bjs_rt.key_prev);
}

JSValue bjs_keyboard_get_next_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return take(ctx, &bjs_rt.key_next);
}

JSValue bjs_keyboard_get_sel_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return take(ctx, &bjs_rt.key_sel);
}

JSValue bjs_keyboard_get_esc_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return take(ctx, &bjs_rt.key_esc);
}

JSValue bjs_keyboard_get_any_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_poll_input();
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    bjs_present(false);
    if(!bjs_rt.key_any) return JS_FALSE;
    bjs_rt.key_any = false;
    bjs_rt.key_prev = bjs_rt.key_next = bjs_rt.key_sel = bjs_rt.key_esc = false;
    return JS_TRUE;
}

JSValue bjs_keyboard_set_long_press(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    bjs_rt.long_press = argc > 0 && JS_ToBool(ctx, argv[0]);
    return JS_UNDEFINED;
}

/* The T-Embed has no keyboard: Bruce returns an empty array here. */
JSValue bjs_keyboard_get_keys_pressed(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_poll_input();
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    bjs_present(false);
    return JS_NewArray(ctx, 0);
}

/* Bruce forms: (), (max[, title][, mask]), (initial), (initial, max),
 * (initial, max, title[, mask]). */
static JSValue keyboard_common(JSContext* ctx, int argc, JSValue* argv, int mode) {
    static const char* const titles[] = {
        "Type your message:", "Insert your number:", "Type you HEX value:"};
    char title[96];
    char value[257] = "";
    int max_len = 76;
    snprintf(title, sizeof(title), "%s", titles[mode]);
    bool mask = argc > 0 && JS_IsBool(argv[argc - 1]) && JS_ToBool(ctx, argv[argc - 1]);
    if(argc > 0 && JS_IsNumber(ctx, argv[0])) {
        max_len = bjs_arg_int(ctx, argc, argv, 0, 76);
        bjs_arg_str(ctx, argc, argv, 1, title, sizeof(title));
    } else if(argc > 0 && JS_IsString(ctx, argv[0])) {
        bjs_arg_str(ctx, argc, argv, 0, value, sizeof(value));
        if(argc > 1 && JS_IsNumber(ctx, argv[1])) {
            max_len = bjs_arg_int(ctx, argc, argv, 1, 76);
            bjs_arg_str(ctx, argc, argv, 2, title, sizeof(title));
        }
    }
    if(max_len <= 0 || max_len > 256) max_len = 256;
    bool ok = bjs_ui_keyboard(title, value, sizeof(value), max_len, mask, mode);
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    return JS_NewString(ctx, ok ? value : "");
}

JSValue bjs_keyboard_keyboard(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return keyboard_common(ctx, argc, argv, 0);
}

JSValue bjs_keyboard_num_keyboard(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return keyboard_common(ctx, argc, argv, 1);
}

JSValue bjs_keyboard_hex_keyboard(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return keyboard_common(ctx, argc, argv, 2);
}
