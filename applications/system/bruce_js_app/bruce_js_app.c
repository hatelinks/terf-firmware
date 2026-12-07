/* Bruce JS launcher: menu, App Store download and console commands around
 * the runtime in bjs/. Scripts get the Bruce 1.17 JS API (see
 * docs/BRUCE_JS.md). */
#include <furi.h>
#include <gui/gui.h>
#include <storage/storage.h>
#include <toolbox/cli/cli_command.h>
#include <cli/cli_main_commands.h>
#include <toolbox/pipe.h>
#include <esp_http_client.h>

#include <stdio.h>
#include <string.h>

#include "bjs/bjs.h"
#include "bjs/bjs_i.h"
#include "bjs/bjs_port.h"

#define TAG "BruceJs"

/* Folders on the SD card: Bruce keeps scripts in /scripts, the App Store
 * installs into /BruceJS. */
#define SCRIPTS_DIR EXT_PATH("scripts")
#define APPSTORE_DIR EXT_PATH("BruceJS")
#define APPSTORE_TOOLS_DIR APPSTORE_DIR "/Tools"
#define APPSTORE_SCRIPT APPSTORE_TOOLS_DIR "/App Store.js"
/* Plain HTTP: the server's TLS setup fails with the bundled CA store. */
#define APPSTORE_URL "http://ghp.iceis.co.uk/service/appstore/"
#define DOWNLOAD_MAX (256 * 1024)
#define CLI_BUFFER_MAX (256 * 1024)

/* ---- App Store ---- */

/* Downloads `url` to `dest`. A failed or partial download leaves no file. */
static bool download_to_file(const char* url, const char* dest, char* err, size_t err_size) {
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 30000,
        .buffer_size = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if(!client) {
        snprintf(err, err_size, "HTTP client init failed");
        return false;
    }

    bool ok = false;
    if(esp_http_client_open(client, 0) != ESP_OK) {
        snprintf(err, err_size, "Connection failed");
    } else {
        esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        if(status != 200) {
            snprintf(err, err_size, "HTTP %d", status);
        } else {
            Storage* storage = furi_record_open(RECORD_STORAGE);
            File* file = storage_file_alloc(storage);
            char* chunk = malloc(2048);
            if(!storage_file_open(file, dest, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
                snprintf(err, err_size, "Cannot create %s", dest);
            } else {
                size_t total = 0;
                ok = true;
                for(;;) {
                    int r = esp_http_client_read(client, chunk, 2048);
                    if(r < 0) {
                        snprintf(err, err_size, "Read error");
                        ok = false;
                        break;
                    }
                    if(r == 0) {
                        if(!esp_http_client_is_complete_data_received(client)) {
                            snprintf(err, err_size, "Connection dropped");
                            ok = false;
                        }
                        break;
                    }
                    total += (size_t)r;
                    if(total > DOWNLOAD_MAX) {
                        snprintf(err, err_size, "File too large");
                        ok = false;
                        break;
                    }
                    if(storage_file_write(file, chunk, (size_t)r) != (size_t)r) {
                        snprintf(err, err_size, "Write error (SD full?)");
                        ok = false;
                        break;
                    }
                }
                storage_file_close(file);
            }
            free(chunk);
            storage_file_free(file);
            if(!ok) storage_common_remove(storage, dest);
            furi_record_close(RECORD_STORAGE);
        }
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ok;
}

/* Makes sure the App Store script is on the SD card. Returns false with a
 * notice shown if it is not. */
static bool appstore_prepare(bool update) {
    if(!bjs_port_wifi_connected() && !bjs_ui_wifi_connect()) return false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, APPSTORE_TOOLS_DIR);
    FileInfo info;
    bool installed = !update && storage_common_stat(storage, APPSTORE_SCRIPT, &info) == FSE_OK &&
                     info.size > 0;
    furi_record_close(RECORD_STORAGE);
    if(installed) return true;

    bjs_ui_notice(
        BjsNoticeInfo, update ? "Updating App Store..." : "Downloading App Store...", false);
    char err[96];
    if(!download_to_file(APPSTORE_URL, APPSTORE_SCRIPT, err, sizeof(err))) {
        char text[128];
        snprintf(text, sizeof(text), "App Store: %s", err);
        bjs_ui_notice(BjsNoticeError, text, true);
        return false;
    }
    return true;
}

/* ---- running scripts from the app ---- */

/* The launcher's own screen session is closed while a script runs: the
 * runtime sets up its own and shows uncaught errors itself. */
static void run_script(const char* path) {
    bjs_ui_session_end();
    BjsRunOptions options = {.gui = true};
    BjsResult result;
    bjs_run_file(path, &options, &result);
    FURI_LOG_I(
        TAG,
        "%s: ok=%d start=%lums run=%lums",
        path,
        result.ok,
        (unsigned long)result.start_ms,
        (unsigned long)result.run_ms);
    bool loaded = bjs_ui_session_begin();
    /* Load errors (missing file, too large) come before the engine starts;
     * the runtime shows script errors itself. */
    if(loaded && !result.started && result.message[0]) {
        bjs_ui_error_screen("Error", result.message);
    }
}

static const char* scripts_start_dir(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const char* dir = storage_dir_exists(storage, SCRIPTS_DIR)  ? SCRIPTS_DIR :
                      storage_dir_exists(storage, APPSTORE_DIR) ? APPSTORE_DIR :
                                                                  STORAGE_EXT_PATH_PREFIX;
    furi_record_close(RECORD_STORAGE);
    return dir;
}

/* Entry point for the menu, the Archive and the Loader file browser. With a
 * .js/.bjs path argument the script runs straight away. */
int32_t bruce_js_app(void* p) {
    const char* arg_path = p;

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_direct_draw_acquire(gui);

    if(arg_path && arg_path[0]) {
        BjsRunOptions options = {.gui = true};
        BjsResult result;
        if(!bjs_run_file(arg_path, &options, &result) && !result.started && bjs_ui_session_begin()) {
            bjs_ui_error_screen("Error", result.message);
            bjs_ui_session_end();
        }
    } else if(bjs_ui_session_begin()) {
        static const char* const items[] = {"Run Script", "App Store", "Update App Store"};
        int selected = 0;
        char path[BJS_PATH_MAX];
        for(;;) {
            bjs_rt.abort = false;
            int choice = bjs_ui_menu("Bruce JS", items, COUNT_OF(items), selected);
            if(choice < 0) break;
            selected = choice;
            if(choice == 0) {
                if(bjs_ui_pick_file(scripts_start_dir(), "js|bjs", path, sizeof(path))) {
                    run_script(path);
                }
            } else if(appstore_prepare(choice == 2)) {
                run_script(APPSTORE_SCRIPT);
            }
        }
        bjs_ui_session_end();
    } else {
        FURI_LOG_E(TAG, "Not enough memory for the screen");
    }

    gui_direct_draw_release(gui);
    furi_record_close(RECORD_GUI);
    return 0;
}

/* ---- console ---- */

static void cli_report(const BjsResult* result, bool show_value) {
    if(show_value && result->ok) printf("%s\r\n", result->message);
    printf(
        "%s (start %lu ms, run %lu ms)\r\n",
        result->ok ? "OK" : (result->aborted ? "Stopped" : "Error"),
        (unsigned long)result->start_ms,
        (unsigned long)result->run_ms);
}

static void cli_run_file(const char* path) {
    BjsRunOptions options = {.gui = false};
    BjsResult result;
    bool ok = bjs_run_file(path, &options, &result);
    if(!ok && !result.started && result.message[0]) printf("%s\r\n", result.message);
    cli_report(&result, false);
}

/* Bruce "run_from_buffer": reads lines until a line "EOF" (5 s timeout per
 * line), then runs them. */
static void cli_run_buffer(void) {
    char* source = bjs_port_malloc_large(CLI_BUFFER_MAX);
    if(!source) {
        printf("Not enough memory\r\n");
        return;
    }
    size_t len = 0;
    char line[256];
    bool complete = false;
    while(bjs_port_serial_readln(line, sizeof(line), 5000)) {
        if(strcmp(line, "EOF") == 0) {
            complete = true;
            break;
        }
        size_t n = strlen(line);
        if(len + n + 2 > CLI_BUFFER_MAX) break;
        memcpy(source + len, line, n);
        len += n;
        source[len++] = '\n';
    }
    source[len] = '\0';
    if(!complete) {
        printf("Expected a line \"EOF\" at the end of the script\r\n");
    } else {
        BjsRunOptions options = {.gui = false};
        BjsResult result;
        bjs_run(source, len, NULL, &options, &result);
        cli_report(&result, false);
    }
    bjs_port_free_large(source);
}

/* Accepts Bruce paths ("/scripts/x.js") as well as Furi paths. */
static void cli_path(const char* arg, char* out, size_t size) {
    if(strncmp(arg, "/ext/", 5) == 0 || strncmp(arg, "/int/", 5) == 0) {
        snprintf(out, size, "%s", arg);
    } else {
        bjs_resolve_path(NULL, arg, out, size);
    }
}

/* Shared by "brucejs" and, where the Flipper "js" command is not built in,
 * Bruce's own "js" command:
 *   run_from_file <path> | run <path>    run a script file
 *   run_from_buffer                      read a script until a line "EOF"
 *   <expression>                         evaluate and print the result */
static void bruce_js_cli_execute(PipeSide* pipe, FuriString* args, void* context) {
    UNUSED(pipe);
    UNUSED(context);
    furi_string_trim(args);
    const char* a = furi_string_get_cstr(args);
    char path[BJS_PATH_MAX];

    if(!a[0]) {
        printf("Usage:\r\n"
               "  brucejs run_from_file <path>\r\n"
               "  brucejs run_from_buffer   (end the script with a line EOF)\r\n"
               "  brucejs <expression>\r\n");
    } else if(strncmp(a, "run_from_file ", 14) == 0 || strncmp(a, "run ", 4) == 0) {
        const char* arg = strchr(a, ' ') + 1;
        while(*arg == ' ') arg++;
        cli_path(arg, path, sizeof(path));
        cli_run_file(path);
    } else if(strncmp(a, "run_from_buffer", 15) == 0) {
        cli_run_buffer();
    } else {
        BjsRunOptions options = {.gui = false, .return_value = true};
        BjsResult result;
        bjs_run(a, strlen(a), NULL, &options, &result);
        cli_report(&result, true);
    }
}

void bruce_js_app_on_system_start(void) {
    CliRegistry* registry = furi_record_open(RECORD_CLI);
    cli_registry_add_command(registry, "brucejs", CliCommandFlagDefault, bruce_js_cli_execute, NULL);
#ifndef SRV_CLI
    /* js_app registers the Flipper "js" command only with SRV_CLI. */
    cli_registry_add_command(registry, "js", CliCommandFlagDefault, bruce_js_cli_execute, NULL);
#endif
    furi_record_close(RECORD_CLI);
}
