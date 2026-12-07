/* Bruce JS runtime: public entry points. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BJS_VERSION "1.17"

typedef struct {
    bool ok; /* finished without an uncaught exception */
    bool started; /* the engine was set up (load errors leave it false) */
    bool aborted; /* stopped by the user (long Back) or exit() */
    uint32_t start_ms; /* time from the call until the script began running */
    uint32_t run_ms;
    char message[192]; /* error text, or the result of an expression */
} BjsResult;

typedef struct {
    bool gui; /* false for the console command: no screen, no input */
    bool return_value; /* evaluate as an expression and report its value */
} BjsRunOptions;

/* Runs `source` (len bytes). `path` is the script file path used for
 * __filepath/__dirpath and error messages, may be NULL. The engine memory is
 * allocated here and released before returning. */
bool bjs_run(
    const char* source,
    size_t len,
    const char* path,
    const BjsRunOptions* options,
    BjsResult* result);

/* Loads a file and runs it. */
bool bjs_run_file(const char* path, const BjsRunOptions* options, BjsResult* result);

/* A screen and input session outside a script run, so a launcher can use
 * the runtime's menus, file picker and dialogs (bjs_ui_* in bjs_i.h). */
bool bjs_ui_session_begin(void);
void bjs_ui_session_end(void);

#ifdef __cplusplus
}
#endif
