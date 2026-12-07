/* storage.* (storage_js.cpp in Bruce).
 *
 * Differences from Bruce 1.17, on purpose:
 * - write() without a mode replaces the file; append() and mode "append"
 *   add to it (Bruce appends by default, against its own documentation).
 * - a position (number or search string) inserts the data there.
 * - exists() is added. */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool path_arg(JSContext* ctx, int argc, JSValue* argv, int i, char* out, size_t size) {
    if(i >= argc) return false;
    return bjs_arg_path(ctx, argv[i], out, size);
}

static bool exists(const char* path) {
    BjsStat st;
    return bjs_port_fs_stat(path, &st) && st.exists;
}

/* ---- readdir ---- */

typedef struct {
    JSContext* ctx;
    JSValue* arr;
    JSValue* tmp;
    uint32_t index;
    bool with_types;
} DirCtx;

static void dir_add(void* opaque, const char* name, bool is_dir, uint32_t size) {
    DirCtx* d = opaque;
    JSContext* ctx = d->ctx;
    if(d->with_types) {
        *d->tmp = JS_NewObject(ctx);
        bjs_set_str(ctx, d->tmp, "name", name);
        bjs_set_int(ctx, d->tmp, "size", is_dir ? 0 : (int32_t)size);
        bjs_set_bool(ctx, d->tmp, "isDirectory", is_dir);
    } else {
        *d->tmp = JS_NewString(ctx, name);
    }
    JS_SetPropertyUint32(ctx, *d->arr, d->index++, *d->tmp);
}

JSValue bjs_storage_readdir(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "storageReaddir: path required");
    }
    BjsStat st;
    if(!bjs_port_fs_stat(path, &st) || !st.exists) {
        return JS_ThrowTypeError(ctx, "%s: Directory does not exist: %s", "storageReaddir", path);
    }
    if(!st.is_dir) {
        return JS_ThrowTypeError(ctx, "%s: Not a directory: %s", "storageReaddir", path);
    }
    bool with_types = false;
    if(argc > 1 && JS_IsObject(ctx, argv[1])) {
        JSValue v = JS_GetPropertyStr(ctx, argv[1], "withFileTypes");
        if(!JS_IsUndefined(v)) with_types = JS_ToBool(ctx, v);
    }
    JSGCRef arr_ref, tmp_ref;
    JSValue* arr = JS_PushGCRef(ctx, &arr_ref);
    JSValue* tmp = JS_PushGCRef(ctx, &tmp_ref);
    *arr = JS_NewArray(ctx, 0);
    DirCtx d = {ctx, arr, tmp, 0, with_types};
    bjs_port_fs_list(path, dir_add, &d);
    JS_PopGCRef(ctx, &tmp_ref);
    return JS_PopGCRef(ctx, &arr_ref);
}

/* ---- read ---- */

JSValue bjs_storage_read(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    bool binary = argc > 1 && JS_IsBool(argv[1]) && JS_ToBool(ctx, argv[1]);
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "storageRead: path required");
    }
    if(!exists(path)) {
        return JS_ThrowTypeError(ctx, "%s: File: %s does not exist", "storageRead", path);
    }
    size_t len = 0;
    char* data = bjs_port_fs_read_all(path, &len);
    if(!data) {
        return JS_ThrowTypeError(ctx, "%s: Could not read file: %s", "storageRead", path);
    }
    JSValue ret = binary ? JS_NewUint8ArrayCopy(ctx, (const uint8_t*)data, len) :
                           JS_NewStringLen(ctx, data, len);
    bjs_port_free_large(data);
    return ret;
}

/* ---- write ---- */

static bool insert_at(const char* path, const char* data, size_t len, int64_t pos, const char* needle) {
    size_t old_len = 0;
    char* old = bjs_port_fs_read_all(path, &old_len);
    if(!old) {
        old_len = 0;
    }
    size_t at = old_len;
    if(needle) {
        const char* found = old ? strstr(old, needle) : NULL;
        if(found) at = found - old;
    } else if(pos < 0) {
        at = (int64_t)old_len + pos < 0 ? 0 : (size_t)((int64_t)old_len + pos);
    } else if((size_t)pos < old_len) {
        at = (size_t)pos;
    }
    bool ok = bjs_port_fs_write(path, old ? old : "", at, 'w', -1) &&
              bjs_port_fs_write(path, data, len, 'a', -1) &&
              (at == old_len || bjs_port_fs_write(path, old + at, old_len - at, 'a', -1));
    if(old) bjs_port_free_large(old);
    return ok;
}

static JSValue write_common(JSContext* ctx, int argc, JSValue* argv, char default_mode, const char* name) {
    char path[BJS_PATH_MAX];
    if(argc < 2) return JS_ThrowTypeError(ctx, "%s: path and data required", name);
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "%s: path required", name);
    }
    char mode = default_mode;
    char mode_str[16];
    if(bjs_arg_str(ctx, argc, argv, 2, mode_str, sizeof(mode_str))) {
        mode = mode_str[0] == 'a' ? 'a' : 'w';
    }
    bool has_pos = false;
    int64_t pos = 0;
    char* needle = NULL;
    if(argc > 3 && JS_IsNumber(ctx, argv[3])) {
        has_pos = true;
        pos = (int64_t)bjs_arg_double(ctx, argc, argv, 3, 0);
    } else if(argc > 3 && JS_IsString(ctx, argv[3])) {
        has_pos = true;
        needle = bjs_value_dup(ctx, argv[3], NULL);
        if(!needle) return JS_ThrowOutOfMemory(ctx);
    }
    /* No engine allocations from here on: the data pointer stays valid. */
    size_t len = 0;
    const char* data;
    JSCStringBuf sb;
    if(JS_IsString(ctx, argv[1])) {
        data = JS_ToCStringLen(ctx, &len, argv[1], &sb);
    } else {
        data = JS_GetTypedArrayBuffer(ctx, &len, argv[1]);
        if(!data) {
            if(needle) bjs_port_free_large(needle);
            return JS_ThrowTypeError(ctx, "storage.write: string or Uint8Array required");
        }
    }
    bool ok;
    if(has_pos && exists(path)) {
        ok = insert_at(path, data, len, pos, needle);
    } else {
        ok = bjs_port_fs_write(path, data, len, mode, -1);
    }
    if(needle) bjs_port_free_large(needle);
    return JS_NewBool(ok);
}

JSValue bjs_storage_write(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return write_common(ctx, argc, argv, 'w', "storage.write");
}

JSValue bjs_storage_append(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    /* append(path, data): the mode argument is ignored. */
    int n = argc > 2 ? 2 : argc;
    return write_common(ctx, n, argv, 'a', "storage.append");
}

JSValue bjs_storage_exists(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) return JS_FALSE;
    return JS_NewBool(exists(path));
}

/* ---- rename, remove, mkdir, rmdir ---- */

JSValue bjs_storage_rename(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char from[BJS_PATH_MAX], to[BJS_PATH_MAX + 8], name[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, from, sizeof(from))) {
        return JS_ThrowTypeError(ctx, "storageRename: path required");
    }
    if(!exists(from)) {
        return JS_ThrowTypeError(ctx, "%s: File: %s does not exist", "storageRename", from);
    }
    if(!bjs_arg_str(ctx, argc, argv, 1, name, sizeof(name))) return JS_FALSE;
    /* The new name lives on the same volume as the old one. */
    if(strncmp(name, "/ext", 4) == 0 || strncmp(name, "/int", 4) == 0) {
        snprintf(to, sizeof(to), "%s", name);
    } else {
        snprintf(to, sizeof(to), "%.4s%s%s", from, name[0] == '/' ? "" : "/", name);
    }
    return JS_NewBool(bjs_port_fs_rename(from, to));
}

JSValue bjs_storage_remove(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) {
        return JS_ThrowTypeError(ctx, "storageRemove: path required");
    }
    if(!exists(path)) {
        return JS_ThrowTypeError(ctx, "%s: File: %s does not exist", "storageRemove", path);
    }
    return JS_NewBool(bjs_port_fs_remove(path));
}

JSValue bjs_storage_mkdir(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) return JS_FALSE;
    if(exists(path)) return JS_TRUE;
    return JS_NewBool(bjs_port_fs_mkdir(path));
}

JSValue bjs_storage_rmdir(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(!path_arg(ctx, argc, argv, 0, path, sizeof(path))) return JS_FALSE;
    if(!exists(path)) return JS_FALSE;
    return JS_NewBool(bjs_port_fs_rmdir(path));
}

/* ---- space ---- */

static JSValue space(JSContext* ctx, const char* root) {
    uint32_t total = 0, free_kib = 0;
    bjs_port_fs_space(root, &total, &free_kib);
    JSGCRef ref;
    JSValue* obj = JS_PushGCRef(ctx, &ref);
    *obj = JS_NewObject(ctx);
    bjs_set_double(ctx, obj, "total", total);
    bjs_set_double(ctx, obj, "used", total - free_kib);
    bjs_set_double(ctx, obj, "free", free_kib);
    return JS_PopGCRef(ctx, &ref);
}

JSValue bjs_storage_space_internal(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return space(ctx, "/int");
}

JSValue bjs_storage_space_sd(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return space(ctx, "/ext");
}
