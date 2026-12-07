/* ir.* (ir_js.cpp) and subghz.* (subghz_js.cpp).
 *
 * Infrared of your own appliances is sent without a prompt. Sub-GHz
 * transmission is yellow zone: the first one of a run asks the user. */
#include "bjs_i.h"

#include <stdio.h>
#include <string.h>

static JSValue take_text(JSContext* ctx, char* text) {
    if(bjs_rt.abort) {
        if(text) bjs_port_free_large(text);
        return bjs_throw_exit(ctx);
    }
    if(!text) return JS_NewString(ctx, "");
    JSValue v = JS_NewString(ctx, text);
    bjs_port_free_large(text);
    return v;
}

/* ---- infrared ---- */

JSValue bjs_ir_transmit_file(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(argc < 1 || !JS_IsString(ctx, argv[0]) || !bjs_arg_path(ctx, argv[0], path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "irTransmitFile(filename:string) required");
    }
    bjs_present(true);
    return JS_NewBool(bjs_port_ir_transmit_file(path));
}

/* transmit(data, protocol = "NEC", bits = 32) */
JSValue bjs_ir_transmit(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char data[64];
    char protocol[24] = "NEC";
    if(!bjs_arg_str(ctx, argc, argv, 0, data, sizeof(data))) {
        return JS_ThrowTypeError(ctx, "irTransmit(data:string,protocol?:string,bits?:int) required");
    }
    bjs_arg_str(ctx, argc, argv, 1, protocol, sizeof(protocol));
    int bits = bjs_arg_int(ctx, argc, argv, 2, 32);
    return JS_NewBool(bjs_port_ir_transmit(protocol, data, bits));
}

JSValue bjs_ir_read(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int timeout = bjs_arg_int(ctx, argc, argv, 0, 10);
    bjs_present(true);
    return take_text(ctx, bjs_port_ir_read(timeout, false));
}

JSValue bjs_ir_read_raw(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int timeout = bjs_arg_int(ctx, argc, argv, 0, 10);
    bjs_present(true);
    return take_text(ctx, bjs_port_ir_read(timeout, true));
}

/* ---- Sub-GHz ---- */

/* setFrequency(mhz): Bruce keeps the frequency in MHz (433.92). Values that
 * already look like Hz are accepted too. */
JSValue bjs_subghz_set_frequency(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1 || !JS_IsNumber(ctx, argv[0])) return JS_UNDEFINED;
    double v = bjs_arg_double(ctx, argc, argv, 0, 433.92);
    uint32_t hz = v > 100000.0 ? (uint32_t)v : (uint32_t)(v * 1000000.0 + 0.5);
    if(bjs_port_subghz_set_frequency(hz)) bjs_rt.subghz_frequency = hz;
    return JS_UNDEFINED;
}

JSValue bjs_subghz_transmit_file(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(argc < 1 || !JS_IsString(ctx, argv[0]) || !bjs_arg_path(ctx, argv[0], path, sizeof(path))) {
        return JS_FALSE;
    }
    bool allowed = bjs_ui_confirm_transmit("on Sub-GHz");
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    if(!allowed) return JS_FALSE;
    bjs_present(true);
    return JS_NewBool(bjs_port_subghz_transmit_file(path));
}

JSValue bjs_subghz_read(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int timeout = bjs_arg_int(ctx, argc, argv, 0, 10);
    bjs_present(true);
    return take_text(ctx, bjs_port_subghz_read(timeout, false));
}

JSValue bjs_subghz_read_raw(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int timeout = bjs_arg_int(ctx, argc, argv, 0, 10);
    if(timeout < 1) timeout = 1;
    if(timeout > 60) timeout = 60;
    bjs_present(true);
    return take_text(ctx, bjs_port_subghz_read(timeout, true));
}
