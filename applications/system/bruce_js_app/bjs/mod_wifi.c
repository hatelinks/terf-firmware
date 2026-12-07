/* wifi.* (wifi_js.cpp in Bruce). */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

JSValue js_object_keys(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv);
JSValue js_json_parse(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv);
JSValue js_json_stringify(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv);

#define WIFI_SCAN_MAX 40
#define HTTP_MAX_HEADERS 16

JSValue bjs_wifi_connected(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewBool(bjs_port_wifi_connected());
}

JSValue bjs_wifi_connect_dialog(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    bool ok = bjs_ui_wifi_connect();
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    return JS_NewBool(ok);
}

/* connect(ssid, timeout_s = 10, password?) */
JSValue bjs_wifi_connect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char ssid[33];
    char pwd[65];
    if(!bjs_arg_str(ctx, argc, argv, 0, ssid, sizeof(ssid))) {
        return JS_ThrowTypeError(ctx, "wifiConnect(ssid:string, timeout?:int, pwd?:string)");
    }
    int timeout = bjs_arg_int(ctx, argc, argv, 1, 10);
    bjs_present(true);
    bool ok;
    if(bjs_arg_str(ctx, argc, argv, 2, pwd, sizeof(pwd))) {
        ok = bjs_port_wifi_connect(ssid, pwd, timeout);
    } else {
        ok = bjs_port_wifi_connect_saved(ssid, timeout);
    }
    return JS_NewBool(ok);
}

JSValue bjs_wifi_disconnect(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    bjs_port_wifi_disconnect();
    return JS_UNDEFINED;
}

/* Returns [{SSID, MAC, encryptionType, RSSI, channel}] */
JSValue bjs_wifi_scan(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    BjsWifiNetwork* nets = bjs_port_malloc_large(WIFI_SCAN_MAX * sizeof(BjsWifiNetwork));
    if(!nets) return JS_ThrowOutOfMemory(ctx);
    bjs_present(true);
    int n = bjs_port_wifi_scan(nets, WIFI_SCAN_MAX);
    if(n < 0) n = 0;
    JSGCRef arr_ref, obj_ref;
    JSValue* arr = JS_PushGCRef(ctx, &arr_ref);
    JSValue* obj = JS_PushGCRef(ctx, &obj_ref);
    *arr = JS_NewArray(ctx, 0);
    for(int i = 0; i < n; i++) {
        *obj = JS_NewObject(ctx);
        bjs_set_str(ctx, obj, "encryptionType", nets[i].encryption ? nets[i].encryption : "UNKNOWN");
        bjs_set_str(ctx, obj, "SSID", nets[i].ssid);
        bjs_set_str(ctx, obj, "MAC", nets[i].mac);
        bjs_set_int(ctx, obj, "RSSI", nets[i].rssi);
        bjs_set_int(ctx, obj, "channel", nets[i].channel);
        JS_SetPropertyUint32(ctx, *arr, i, *obj);
    }
    bjs_port_free_large(nets);
    JS_PopGCRef(ctx, &obj_ref);
    return JS_PopGCRef(ctx, &arr_ref);
}

JSValue bjs_wifi_get_mac(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    char mac[18];
    if(!bjs_port_wifi_mac(mac)) return JS_NewString(ctx, "");
    return JS_NewString(ctx, mac);
}

JSValue bjs_wifi_get_ip(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    char ip[16];
    if(!bjs_port_wifi_connected() || !bjs_port_wifi_ip(ip)) return JS_NULL;
    return JS_NewString(ctx, ip);
}

/* ---- httpFetch ---- */

typedef struct {
    char* url;
    char* body;
    size_t body_len;
    char method[12];
    int response_type; /* 0 string, 1 binary, 2 json */
    const char* headers[HTTP_MAX_HEADERS * 2];
    size_t header_count;
} Fetch;

static void fetch_free(Fetch* f) {
    if(f->url) bjs_port_free_large(f->url);
    if(f->body) bjs_port_free_large(f->body);
    for(size_t i = 0; i < f->header_count * 2; i++) free((void*)f->headers[i]);
}

static char* small_dup(JSContext* ctx, JSValue v) {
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

static bool is_scalar(JSContext* ctx, JSValue v) {
    return JS_IsString(ctx, v) || JS_IsNumber(ctx, v) || JS_IsBool(v);
}

static void add_header(Fetch* f, char* key, char* value) {
    if(!key || !value || f->header_count >= HTTP_MAX_HEADERS) {
        free(key);
        free(value);
        return;
    }
    f->headers[f->header_count * 2] = key;
    f->headers[f->header_count * 2 + 1] = value;
    f->header_count++;
}

/* Headers as [k, v, k, v] or {k: v}. `src` must be held by a GC reference. */
static void parse_headers(JSContext* ctx, JSValue* src, Fetch* f) {
    JSGCRef tmp_ref;
    JSValue* tmp = JS_PushGCRef(ctx, &tmp_ref);
    if(JS_GetClassID(ctx, *src) == JS_CLASS_ARRAY) {
        int n = 0;
        bjs_get_int(ctx, *src, "length", &n);
        for(int i = 0; i + 1 < n; i += 2) {
            *tmp = JS_GetPropertyUint32(ctx, *src, i);
            JSValue v = JS_GetPropertyUint32(ctx, *src, i + 1);
            if(!JS_IsString(ctx, *tmp) || !JS_IsString(ctx, v)) continue;
            char* value = small_dup(ctx, v);
            add_header(f, small_dup(ctx, *tmp), value);
        }
    } else {
        *tmp = js_object_keys(ctx, NULL, 1, src);
        if(!JS_IsException(*tmp)) {
            int n = 0;
            bjs_get_int(ctx, *tmp, "length", &n);
            for(int i = 0; i < n; i++) {
                char* key = small_dup(ctx, JS_GetPropertyUint32(ctx, *tmp, i));
                if(!key) continue;
                JSValue v = JS_GetPropertyStr(ctx, *src, key);
                if(!is_scalar(ctx, v)) {
                    free(key);
                    continue;
                }
                add_header(f, key, small_dup(ctx, v));
            }
        }
    }
    JS_PopGCRef(ctx, &tmp_ref);
}

static bool parse_options(JSContext* ctx, JSValue* opts, Fetch* f) {
    JSGCRef v_ref;
    JSValue* v = JS_PushGCRef(ctx, &v_ref);
    bool ok = true;

    *v = JS_GetPropertyStr(ctx, *opts, "body");
    if(is_scalar(ctx, *v)) {
        f->body = bjs_value_dup(ctx, *v, &f->body_len);
    } else if(JS_IsObject(ctx, *v)) {
        JSValue undef = JS_UNDEFINED;
        *v = js_json_stringify(ctx, &undef, 1, v);
        if(JS_IsException(*v)) {
            ok = false;
        } else if(JS_IsString(ctx, *v)) {
            f->body = bjs_value_dup(ctx, *v, &f->body_len);
        }
    }

    char buf[16];
    if(ok && bjs_get_str(ctx, *opts, "method", f->method, sizeof(f->method)) == NULL) {
        snprintf(f->method, sizeof(f->method), "GET");
    }
    if(ok && bjs_get_str(ctx, *opts, "responseType", buf, sizeof(buf))) {
        if(strcmp(buf, "binary") == 0) f->response_type = 1;
        if(strcmp(buf, "json") == 0) f->response_type = 2;
    }
    if(ok) {
        *v = JS_GetPropertyStr(ctx, *opts, "headers");
        if(JS_IsObject(ctx, *v)) parse_headers(ctx, v, f);
    }
    JS_PopGCRef(ctx, &v_ref);
    return ok;
}

/* Fills `obj.headers` from "name: value\n" lines. */
static void set_headers(JSContext* ctx, JSValue* obj, const char* text) {
    JSGCRef h_ref;
    JSValue* h = JS_PushGCRef(ctx, &h_ref);
    *h = JS_NewObject(ctx);
    const char* p = text;
    while(p && *p) {
        const char* end = strchr(p, '\n');
        if(!end) end = p + strlen(p);
        const char* colon = memchr(p, ':', end - p);
        if(colon && colon > p && colon - p < 64) {
            char name[64];
            memcpy(name, p, colon - p);
            name[colon - p] = '\0';
            const char* val = colon + 1;
            while(val < end && *val == ' ') val++;
            JSValue s = JS_NewStringLen(ctx, val, end - val);
            JS_SetPropertyStr(ctx, *h, name, s);
        }
        p = *end ? end + 1 : end;
    }
    JS_SetPropertyStr(ctx, *obj, "headers", *h);
    JS_PopGCRef(ctx, &h_ref);
}

static bool save_body(JSContext* ctx, JSValue* save, const char* data, size_t len, char* path, size_t size) {
    if(!bjs_arg_path(ctx, *save, path, size)) return false;
    char mode = 'w';
    if(JS_IsObject(ctx, *save)) {
        char m[16];
        if(bjs_get_str(ctx, *save, "mode", m, sizeof(m)) && m[0] == 'a') mode = 'a';
    }
    return bjs_port_fs_write(path, data ? data : "", len, mode, -1);
}

/* httpFetch(url, options | headers[]) */
JSValue bjs_wifi_http_fetch(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(!bjs_port_wifi_connected()) bjs_ui_wifi_connect();
    if(bjs_rt.abort) return bjs_throw_exit(ctx);
    if(!bjs_port_wifi_connected()) return JS_ThrowTypeError(ctx, "WIFI Not Connected");
    if(argc < 1 || !JS_IsString(ctx, argv[0])) {
        return JS_ThrowTypeError(ctx, "httpFetch(url:string, options?:object|headers?:array)");
    }

    Fetch f;
    memset(&f, 0, sizeof(f));
    snprintf(f.method, sizeof(f.method), "GET");
    f.url = bjs_value_dup(ctx, argv[0], NULL);
    if(!f.url) return JS_ThrowOutOfMemory(ctx);

    JSGCRef opts_ref, obj_ref, tmp_ref;
    JSValue* opts = JS_PushGCRef(ctx, &opts_ref);
    JSValue* obj = JS_PushGCRef(ctx, &obj_ref);
    JSValue* tmp = JS_PushGCRef(ctx, &tmp_ref);
    *opts = argc > 1 ? argv[1] : JS_UNDEFINED;
    *obj = JS_UNDEFINED;
    JSValue result = JS_UNDEFINED;
    BjsHttpResponse resp;
    memset(&resp, 0, sizeof(resp));

    if(JS_IsObject(ctx, *opts)) {
        if(JS_GetClassID(ctx, *opts) == JS_CLASS_ARRAY) {
            parse_headers(ctx, opts, &f);
        } else if(!parse_options(ctx, opts, &f)) {
            result = JS_EXCEPTION;
            goto out;
        }
    }

    BjsHttpRequest req = {
        .url = f.url,
        .method = f.method,
        .body = f.body,
        .body_len = f.body_len,
        .headers = f.headers,
        .header_count = f.header_count,
    };
    bjs_present(true);
    if(!bjs_port_http(&req, &resp) || resp.status <= 0) {
        result = JS_ThrowInternalError(ctx, "%s", resp.error[0] ? resp.error : "connection failed");
        goto out;
    }

    *obj = JS_NewObject(ctx);
    *tmp = JS_IsObject(ctx, *opts) && JS_GetClassID(ctx, *opts) != JS_CLASS_ARRAY ?
               JS_GetPropertyStr(ctx, *opts, "save") :
               JS_UNDEFINED;
    if(!JS_IsUndefined(*tmp)) {
        char path[BJS_PATH_MAX] = "";
        bool saved = save_body(ctx, tmp, resp.body, resp.body_len, path, sizeof(path));
        bjs_set_bool(ctx, obj, "saved", saved);
        bjs_set_str(ctx, obj, "savedPath", path);
    } else if(f.response_type == 1) {
        *tmp = JS_NewUint8ArrayCopy(ctx, (const uint8_t*)(resp.body ? resp.body : ""), resp.body_len);
        JS_SetPropertyStr(ctx, *obj, "body", *tmp);
    } else {
        *tmp = JS_NewStringLen(ctx, resp.body ? resp.body : "", resp.body_len);
        if(f.response_type == 2) {
            JSValue undef = JS_UNDEFINED;
            *tmp = js_json_parse(ctx, &undef, 1, tmp);
            if(JS_IsException(*tmp)) {
                result = JS_EXCEPTION;
                goto out;
            }
        }
        JS_SetPropertyStr(ctx, *obj, "body", *tmp);
    }
    set_headers(ctx, obj, resp.headers);
    bjs_set_double(ctx, obj, "length", (double)resp.content_length);
    bjs_set_int(ctx, obj, "response", resp.status);
    bjs_set_int(ctx, obj, "status", resp.status);
    bjs_set_bool(ctx, obj, "ok", resp.status >= 200 && resp.status < 300);
    result = *obj;

out:
    if(resp.body) bjs_port_free_large(resp.body);
    if(resp.headers) bjs_port_free_large(resp.headers);
    fetch_free(&f);
    JS_PopGCRef(ctx, &tmp_ref);
    JS_PopGCRef(ctx, &obj_ref);
    JS_PopGCRef(ctx, &opts_ref);
    return result;
}
