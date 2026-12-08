/* game_data.h — pick a game data file (WAD, ROM, ...) from the SD card.
 *
 * Shared by the game apps. Header-only so every FAP compiles its own copy
 * without a new library in the build.
 *
 *   0 matching files  -> shows `hint` and returns false
 *   1 matching file   -> returns it without asking
 *   2+ matching files -> file browser in `dir`; the last choice is
 *                        preselected (stored in `<dir>/.last`)
 */
#pragma once

#include <furi.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <ctype.h>
#include <string.h>

#define GAME_DATA_LAST_FILE ".last"

static inline bool game_data_has_ext(const char* name, const char* ext) {
    size_t n = strlen(name);
    size_t e = strlen(ext);
    if(n <= e) return false;
    for(size_t i = 0; i < e; i++) {
        if(tolower((unsigned char)name[n - e + i]) != tolower((unsigned char)ext[i])) return false;
    }
    return true;
}

/* Counts regular files in `dir` ending in `ext`; stores the first match. */
static inline size_t
    game_data_scan(Storage* storage, const char* dir, const char* ext, FuriString* first) {
    size_t count = 0;
    File* d = storage_file_alloc(storage);
    if(storage_dir_open(d, dir)) {
        FileInfo info;
        char name[128];
        while(storage_dir_read(d, &info, name, sizeof(name))) {
            if(info.flags & FSF_DIRECTORY) continue;
            if(name[0] == '.') continue;
            if(!game_data_has_ext(name, ext)) continue;
            if(count == 0) furi_string_printf(first, "%s/%s", dir, name);
            count++;
        }
    }
    storage_dir_close(d);
    storage_file_free(d);
    return count;
}

static inline void game_data_load_last(Storage* storage, const char* dir, FuriString* out) {
    FuriString* path = furi_string_alloc_printf("%s/" GAME_DATA_LAST_FILE, dir);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[160];
        size_t n = storage_file_read(f, buf, sizeof(buf) - 1);
        buf[n] = '\0';
        if(n > 0) furi_string_set(out, buf);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_string_free(path);
}

static inline void game_data_save_last(Storage* storage, const char* dir, FuriString* choice) {
    FuriString* path = furi_string_alloc_printf("%s/" GAME_DATA_LAST_FILE, dir);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, furi_string_get_cstr(choice), furi_string_size(choice));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_string_free(path);
}

static inline void game_data_show_hint(const char* title, const char* hint) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* msg = dialog_message_alloc();
    dialog_message_set_header(msg, title, 64, 2, AlignCenter, AlignTop);
    dialog_message_set_text(msg, hint, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(msg, NULL, NULL, "OK");
    dialog_message_show(dialogs, msg);
    dialog_message_free(msg);
    furi_record_close(RECORD_DIALOGS);
}

/* Returns true and fills `out` with the full path of the chosen file. */
static inline bool game_data_pick(
    const char* title,
    const char* dir,
    const char* ext,
    const char* hint,
    FuriString* out) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    size_t count = game_data_scan(storage, dir, ext, out);
    bool ok = false;

    if(count == 0) {
        furi_record_close(RECORD_STORAGE);
        game_data_show_hint(title, hint);
        return false;
    }

    if(count == 1) {
        ok = true;
    } else {
        FuriString* start = furi_string_alloc_set(dir);
        game_data_load_last(storage, dir, start);

        DialogsFileBrowserOptions opts;
        dialog_file_browser_set_basic_options(&opts, ext, NULL);
        opts.base_path = dir;
        opts.skip_assets = true;
        opts.hide_dot_files = true;

        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        ok = dialog_file_browser_show(dialogs, out, start, &opts);
        furi_record_close(RECORD_DIALOGS);
        furi_string_free(start);

        if(ok) game_data_save_last(storage, dir, out);
    }

    furi_record_close(RECORD_STORAGE);
    return ok;
}
