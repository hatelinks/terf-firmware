#include "bruce_sub_compat.h"

#include <furi.h>
#include <storage/storage.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/file_stream.h>

#define TAG "BruceSub"

#define BRUCE_SUB_TMP_SUFFIX ".tmp"
#define BRUCE_SUB_LINE_MAX   1024

static void trim_eol(FuriString* line) {
    while(furi_string_size(line) &&
          (furi_string_get_char(line, furi_string_size(line) - 1) == '\n' ||
           furi_string_get_char(line, furi_string_size(line) - 1) == '\r')) {
        furi_string_left(line, furi_string_size(line) - 1);
    }
}

/* Reads the first lines to see whether this is a Bruce file and whether it is RAW. */
static bool scan_file(Storage* storage, const char* path, bool* is_raw) {
    Stream* stream = file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    bool bruce = false;
    *is_raw = false;

    if(file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        bool first = true;
        while(stream_read_line(stream, line)) {
            trim_eol(line);
            if(first) {
                bruce = bruce_sub_is_bruce_header(furi_string_get_cstr(line));
                first = false;
                if(!bruce) break;
            }
            if(furi_string_start_with_str(line, "Protocol:")) {
                *is_raw = furi_string_search_str(line, "RAW") != FURI_STRING_FAILURE;
                break;
            }
            /* RAW_Data lines come after Protocol in every Bruce writer. */
            if(furi_string_start_with_str(line, "RAW_Data:")) {
                *is_raw = true;
                break;
            }
        }
    }
    file_stream_close(stream);
    stream_free(stream);
    furi_string_free(line);
    return bruce;
}

bool subghz_bruce_fix_file(Storage* storage, const char* path) {
    furi_check(storage);
    furi_check(path);

    bool is_raw = false;
    if(!scan_file(storage, path, &is_raw)) return false; /* not a Bruce file: nothing to do */

    FuriString* tmp_path = furi_string_alloc_printf("%s%s", path, BRUCE_SUB_TMP_SUFFIX);
    Stream* in = file_stream_alloc(storage);
    Stream* out = file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    char converted[BRUCE_SUB_LINE_MAX];
    bool ok = false;

    do {
        if(!file_stream_open(in, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        if(!file_stream_open(out, furi_string_get_cstr(tmp_path), FSAM_WRITE, FSOM_CREATE_ALWAYS))
            break;

        bool write_ok = true;
        while(write_ok && stream_read_line(in, line)) {
            trim_eol(line);
            if(furi_string_size(line) >= BRUCE_SUB_LINE_MAX - 64) {
                /* Long RAW_Data lines are copied untouched. */
                write_ok = stream_write_string(out, line) == furi_string_size(line);
            } else {
                bruce_sub_convert_line(furi_string_get_cstr(line), is_raw, converted, sizeof(converted));
                write_ok = stream_write_cstring(out, converted) == strlen(converted);
            }
            if(write_ok) write_ok = stream_write_char(out, '\n') == 1;
        }
        ok = write_ok;
    } while(false);

    file_stream_close(in);
    file_stream_close(out);
    stream_free(in);
    stream_free(out);
    furi_string_free(line);

    if(ok) {
        /* Swap in the converted copy only after it was written completely. */
        storage_common_remove(storage, path);
        ok = storage_common_rename(storage, furi_string_get_cstr(tmp_path), path) == FSE_OK;
        if(!ok) FURI_LOG_E(TAG, "Replace failed, converted copy kept at %s", furi_string_get_cstr(tmp_path));
    } else {
        storage_common_remove(storage, furi_string_get_cstr(tmp_path));
        FURI_LOG_E(TAG, "Conversion failed: %s", path);
    }

    furi_string_free(tmp_path);
    return ok;
}
