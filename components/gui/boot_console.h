/**
 * @file boot_console.h
 * Boot console: a command line without input, shown while the system starts.
 *
 * The console draws straight to the panel, so it works before the GUI service
 * exists. While it is active the GUI does not present frames; the first GUI
 * frame appears when the console finishes. Every line is also kept in memory
 * so that it can be written to a log later.
 *
 * All functions except boot_console_is_active() belong to the boot thread.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Text columns available to a message, after the time stamp. */
#define BOOT_CONSOLE_TEXT_LENGTH 36

/** Longest pause before the console gives the screen to the GUI. */
#define BOOT_CONSOLE_HOLD_MAX_MS 2000

typedef enum {
    BootConsoleModeOff, /**< nothing is drawn, lines are still recorded */
    BootConsoleModeBrief, /**< milestones, warnings and errors */
    BootConsoleModeFull, /**< every line */
} BootConsoleMode;

typedef enum {
    BootConsoleLevelDetail, /**< drawn in full mode only */
    BootConsoleLevelInfo,
    BootConsoleLevelOk,
    BootConsoleLevelWarn,
    BootConsoleLevelError,
} BootConsoleLevel;

/** Console setup. Colors are 0xRRGGBB. */
typedef struct {
    BootConsoleMode mode;
    uint32_t color_background;
    uint32_t color_text;
    uint32_t color_time;
    uint32_t color_ok;
    uint32_t color_warn;
    uint32_t color_error;
    uint16_t hold_ms; /**< pause on the last screen, 0..BOOT_CONSOLE_HOLD_MAX_MS */
} BootConsoleConfig;

/** Recorded line. */
typedef struct {
    uint32_t time_ms;
    uint8_t level; /**< BootConsoleLevel */
    char text[BOOT_CONSOLE_TEXT_LENGTH + 1];
} BootConsoleLine;

/** Fill a config with the defaults: brief mode, no pause. */
void boot_console_config_default(BootConsoleConfig* config);

/** Start the console.
 *
 * @param      config  setup, NULL for the defaults
 */
void boot_console_start(const BootConsoleConfig* config);

/** Add a line. Does nothing before boot_console_start(). */
void boot_console_print(BootConsoleLevel level, const char* format, ...)
    __attribute__((format(printf, 2, 3)));

/** Hold the last screen for the configured pause and stop drawing.
 *
 * The recorded lines stay available until boot_console_free().
 */
void boot_console_finish(void);

/** true while the console owns the screen. Safe from any thread. */
bool boot_console_is_active(void);

/** Number of recorded lines. */
size_t boot_console_line_count(void);

/** Recorded line by index, NULL when out of range. */
const BootConsoleLine* boot_console_get_line(size_t index);

/** Release the recorded lines. */
void boot_console_free(void);

#ifdef __cplusplus
}
#endif
