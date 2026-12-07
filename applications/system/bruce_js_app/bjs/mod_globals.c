/* Global functions of the Bruce JS API (globals_js.cpp in Bruce). */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const bjs_modules[] = {
    "audio",
    "device",
    "dialog",
    "display",
    "gpio",
    "ir",
    "keyboard",
    "led",
    "notification",
    "runtime",
    "serial",
    "storage",
    "subghz",
    "wifi",
};

/* Bruce modules this firmware does not provide (yet). */
static const char* const bjs_missing_modules[] = {
    "badusb",
    "ble",
    "i2c",
    "menu",
    "mic",
    "nrf24",
    "rfid",
    "uart",
};

JSValue bjs_require(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1) return JS_ThrowTypeError(ctx, "require() expects 1 argument");
    char name[32];
    if(!bjs_arg_str(ctx, argc, argv, 0, name, sizeof(name))) {
        return JS_ThrowTypeError(ctx, "require() expects a module name");
    }
    for(size_t i = 0; i < sizeof(bjs_missing_modules) / sizeof(bjs_missing_modules[0]); i++) {
        if(strcmp(name, bjs_missing_modules[i]) == 0) {
            return JS_ThrowError(
                ctx, JS_CLASS_ERROR, "module '%s' is not available in this firmware", name);
        }
    }
    bool known = false;
    for(size_t i = 0; i < sizeof(bjs_modules) / sizeof(bjs_modules[0]); i++) {
        if(strcmp(name, bjs_modules[i]) == 0) known = true;
    }
    /* Like Bruce, anything else resolves to a global of that name. */
    (void)known;
    JSValue global = JS_GetGlobalObject(ctx);
    return JS_GetPropertyStr(ctx, global, name);
}

JSValue bjs_assert(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    bool ok = argc > 0 && JS_ToBool(ctx, argv[0]);
    if(ok) return JS_NewBool(1);
    char msg[160];
    if(!bjs_arg_str(ctx, argc, argv, 1, msg, sizeof(msg))) snprintf(msg, sizeof(msg), "assert");
    return JS_ThrowTypeError(ctx, "Assertion failed: %s", msg);
}

JSValue bjs_now(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewInt64(ctx, (int64_t)bjs_port_millis());
}

JSValue bjs_date_now(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    /* No wall clock guarantee; milliseconds since boot keep differences
     * (the common use) correct. */
    return bjs_now(ctx, this_val, argc, argv);
}

JSValue bjs_delay(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    int ms = bjs_arg_int(ctx, argc, argv, 0, 0);
    bjs_present(true);
    /* Sleep in slices so a long delay stays interruptible. */
    uint32_t end = bjs_port_millis() + (uint32_t)(ms > 0 ? ms : 0);
    do {
        bjs_poll_input();
        if(bjs_rt.abort) return bjs_throw_exit(ctx);
        int32_t left = (int32_t)(end - bjs_port_millis());
        if(left <= 0) break;
        bjs_port_delay(left > 20 ? 20 : (uint32_t)left);
    } while(true);
    return JS_UNDEFINED;
}

static uint32_t rng_state = 0x9E3779B9u;

static uint32_t rng_next(void) {
    if(rng_state == 0x9E3779B9u) rng_state ^= bjs_port_millis() * 2654435761u;
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 1;
    return rng_state;
}

JSValue bjs_random(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int32_t val;
    /* Arduino semantics: random(max) is [0, max), random(min, max) is
     * [min, max). */
    if(argc > 1 && JS_IsNumber(ctx, argv[0]) && JS_IsNumber(ctx, argv[1])) {
        int a = bjs_arg_int(ctx, argc, argv, 0, 0);
        int b = bjs_arg_int(ctx, argc, argv, 1, 0);
        if(a >= b) {
            val = a;
        } else {
            val = a + (int32_t)(rng_next() % (uint32_t)((int64_t)b - a));
        }
    } else if(argc > 0 && JS_IsNumber(ctx, argv[0])) {
        int a = bjs_arg_int(ctx, argc, argv, 0, 0);
        val = a > 0 ? (int32_t)(rng_next() % (uint32_t)a) : 0;
    } else {
        val = (int32_t)(rng_next() & 0x7FFFFFFF);
    }
    return JS_NewInt32(ctx, val);
}

JSValue bjs_parse_int(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc > 0 && (JS_IsString(ctx, argv[0]) || JS_IsNumber(ctx, argv[0]) || JS_IsBool(argv[0]))) {
        double d = 0;
        JS_ToNumber(ctx, &d, argv[0]);
        return JS_NewFloat64(ctx, d);
    }
    return JS_NewFloat64(ctx, 0.0 / 0.0);
}

JSValue bjs_to_string(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc > 0) return JS_ToString(ctx, argv[0]);
    return JS_NewString(ctx, "");
}

JSValue bjs_to_hex_string(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc > 0 && (JS_IsString(ctx, argv[0]) || JS_IsNumber(ctx, argv[0]) || JS_IsBool(argv[0]))) {
        int v = 0;
        JS_ToInt32(ctx, &v, argv[0]);
        char buf[12];
        /* Arduino String(value, HEX) prints the two's complement for
         * negative numbers, lower case, no prefix. */
        snprintf(buf, sizeof(buf), "%lx", (unsigned long)(uint32_t)v);
        return JS_NewString(ctx, buf);
    }
    return JS_NewString(ctx, "");
}

static JSValue change_case(JSContext* ctx, int argc, JSValue* argv, bool upper) {
    if(argc < 1 || !JS_IsString(ctx, argv[0])) return JS_NewString(ctx, "");
    size_t len = 0;
    char* s = bjs_value_dup(ctx, argv[0], &len);
    if(!s) return JS_ThrowOutOfMemory(ctx);
    for(size_t i = 0; i < len; i++) {
        char c = s[i];
        if(upper && c >= 'a' && c <= 'z') s[i] = (char)(c - 32);
        if(!upper && c >= 'A' && c <= 'Z') s[i] = (char)(c + 32);
    }
    JSValue r = JS_NewStringLen(ctx, s, len);
    bjs_port_free_large(s);
    return r;
}

JSValue bjs_to_lower_case(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return change_case(ctx, argc, argv, false);
}

JSValue bjs_to_upper_case(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return change_case(ctx, argc, argv, true);
}

/* ---- base64 ---- */

static const char b64_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64_value(char c) {
    if(c >= 'A' && c <= 'Z') return c - 'A';
    if(c >= 'a' && c <= 'z') return c - 'a' + 26;
    if(c >= '0' && c <= '9') return c - '0' + 52;
    if(c == '+' || c == '-') return 62;
    if(c == '/' || c == '_') return 63;
    return -1;
}

/* Returns decoded length or -1 if the input is not valid base64. */
static long b64_decode(const char* in, size_t len, uint8_t* out) {
    uint32_t acc = 0;
    int bits = 0;
    long n = 0;
    size_t pad = 0;
    for(size_t i = 0; i < len; i++) {
        char c = in[i];
        if(c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if(c == '=') {
            pad++;
            continue;
        }
        if(pad) return -1;
        int v = b64_value(c);
        if(v < 0) return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if(bits >= 8) {
            bits -= 8;
            out[n++] = (uint8_t)(acc >> bits);
        }
    }
    if(pad > 2) return -1;
    return n;
}

static char* b64_encode(const uint8_t* in, size_t len, size_t* out_len) {
    size_t n = ((len + 2) / 3) * 4;
    char* out = bjs_port_malloc_large(n + 1);
    if(!out) return NULL;
    size_t o = 0;
    for(size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if(i + 1 < len) v |= (uint32_t)in[i + 1] << 8;
        if(i + 2 < len) v |= in[i + 2];
        out[o++] = b64_alphabet[(v >> 18) & 63];
        out[o++] = b64_alphabet[(v >> 12) & 63];
        out[o++] = i + 1 < len ? b64_alphabet[(v >> 6) & 63] : '=';
        out[o++] = i + 2 < len ? b64_alphabet[v & 63] : '=';
    }
    out[o] = '\0';
    *out_len = o;
    return out;
}

/* Bytes 0-255 as a string of code points 0-255 (UTF-8 encoded). */
static JSValue latin1_string(JSContext* ctx, const uint8_t* data, size_t len) {
    char* s = bjs_port_malloc_large(len * 2 + 1);
    if(!s) return JS_ThrowOutOfMemory(ctx);
    size_t o = 0;
    for(size_t i = 0; i < len; i++) {
        uint8_t c = data[i];
        if(c < 0x80) {
            s[o++] = (char)c;
        } else {
            s[o++] = (char)(0xC0 | (c >> 6));
            s[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    JSValue r = JS_NewStringLen(ctx, s, o);
    bjs_port_free_large(s);
    return r;
}

/* Inverse of latin1_string; fails on code points above 255. */
static uint8_t* latin1_bytes(const char* s, size_t len, size_t* out_len) {
    uint8_t* out = bjs_port_malloc_large(len + 1);
    if(!out) return NULL;
    size_t o = 0;
    for(size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)s[i];
        if(c < 0x80) {
            out[o++] = c;
        } else if((c & 0xE0) == 0xC0 && i + 1 < len) {
            uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | ((uint8_t)s[i + 1] & 0x3F);
            if(cp > 0xFF) {
                bjs_port_free_large(out);
                return NULL;
            }
            out[o++] = (uint8_t)cp;
            i++;
        } else {
            bjs_port_free_large(out);
            return NULL;
        }
    }
    *out_len = o;
    return out;
}

static uint8_t* decode_arg(JSContext* ctx, int argc, JSValue* argv, const char* fn, long* out_len) {
    if(argc < 1 || !JS_IsString(ctx, argv[0])) {
        JS_ThrowTypeError(ctx, "%s: arg0 must be string", fn);
        return NULL;
    }
    size_t len = 0;
    char* in = bjs_value_dup(ctx, argv[0], &len);
    if(!in) {
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }
    uint8_t* out = bjs_port_malloc_large(len / 4 * 3 + 4);
    long n = out ? b64_decode(in, len, out) : -1;
    bjs_port_free_large(in);
    if(n < 0) {
        if(out) bjs_port_free_large(out);
        JS_ThrowTypeError(ctx, "%s: invalid base64", fn);
        return NULL;
    }
    *out_len = n;
    return out;
}

JSValue bjs_atob(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    long n = 0;
    uint8_t* bytes = decode_arg(ctx, argc, argv, "atob", &n);
    if(!bytes) return JS_EXCEPTION;
    JSValue r = latin1_string(ctx, bytes, (size_t)n);
    bjs_port_free_large(bytes);
    return r;
}

JSValue bjs_atob_bin(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    long n = 0;
    uint8_t* bytes = decode_arg(ctx, argc, argv, "atob_bin", &n);
    if(!bytes) return JS_EXCEPTION;
    JSValue r = JS_NewUint8ArrayCopy(ctx, bytes, (size_t)n);
    bjs_port_free_large(bytes);
    return r;
}

static bool is_typed_array(JSContext* ctx, JSValue v) {
    int cid = JS_GetClassID(ctx, v);
    return cid >= JS_CLASS_ARRAY_BUFFER && cid <= JS_CLASS_FLOAT64_ARRAY;
}

JSValue bjs_btoa(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1) return JS_ThrowTypeError(ctx, "btoa: missing arg0");
    uint8_t* bytes = NULL;
    size_t n = 0;
    if(JS_IsString(ctx, argv[0])) {
        size_t len = 0;
        char* s = bjs_value_dup(ctx, argv[0], &len);
        if(!s) return JS_ThrowOutOfMemory(ctx);
        bytes = latin1_bytes(s, len, &n);
        bjs_port_free_large(s);
        if(!bytes) return JS_ThrowTypeError(ctx, "btoa: input must be latin1/binary string");
    } else if(is_typed_array(ctx, argv[0])) {
        size_t len = 0;
        const char* p = JS_GetTypedArrayBuffer(ctx, &len, argv[0]);
        if(!p) return JS_ThrowTypeError(ctx, "btoa: invalid typed array");
        bytes = bjs_port_malloc_large(len + 1);
        if(!bytes) return JS_ThrowOutOfMemory(ctx);
        memcpy(bytes, p, len);
        n = len;
    } else {
        return JS_ThrowTypeError(ctx, "btoa: arg0 must be string or Uint8Array");
    }
    size_t out_len = 0;
    char* out = b64_encode(bytes, n, &out_len);
    bjs_port_free_large(bytes);
    if(!out) return JS_ThrowOutOfMemory(ctx);
    JSValue r = JS_NewStringLen(ctx, out, out_len);
    bjs_port_free_large(out);
    return r;
}

JSValue bjs_exit(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return bjs_throw_exit(ctx);
}

JSValue bjs_gc(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    JS_GC(ctx);
    return JS_UNDEFINED;
}

JSValue bjs_load(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(argc < 1 || !bjs_arg_path(ctx, argv[0], path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "load(path) expects a path");
    }
    size_t len = 0;
    char* source = bjs_port_fs_read_all(path, &len);
    if(!source) return JS_ThrowTypeError(ctx, "load: cannot read %s", path);
    JSValue r = JS_Eval(ctx, source, len, path, 0);
    bjs_port_free_large(source);
    return r;
}

/* console.log, print, println: space separated values plus a newline on
 * the serial console. */
JSValue bjs_print(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    for(int i = 0; i < argc; i++) {
        if(i) bjs_port_serial_write(" ", 1);
        size_t len = 0;
        char* s = bjs_value_dup(ctx, argv[i], &len);
        if(s) {
            bjs_port_serial_write(s, len);
            bjs_port_free_large(s);
        }
    }
    bjs_port_serial_write("\r\n", 2);
    return JS_UNDEFINED;
}
