/**
 * @file bruce_sub_compat.h
 * @brief Read .sub files saved by Bruce.
 *
 * Bruce writes "Filetype: Bruce SubGhz File", sometimes "Version 1" without a
 * colon, and preset names without the "FuriHalSubGhzPreset" prefix. The rest of
 * the file is the Flipper text format. The helpers rewrite those header lines;
 * Bruce reads the converted file as well, because its loader does not check the
 * Filetype line.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** True if the line is the Bruce Filetype header. */
bool bruce_sub_is_bruce_header(const char* line);

/**
 * Convert one line (no trailing newline) to the Flipper form.
 *
 * @param line    input line
 * @param is_raw  the file's Protocol is RAW (selects the RAW or Key Filetype)
 * @param out     output buffer
 * @param out_size size of out
 * @return true if the output differs from the input
 */
bool bruce_sub_convert_line(const char* line, bool is_raw, char* out, size_t out_size);

struct Storage;

/**
 * Convert a Bruce .sub file in place to the Flipper header.
 *
 * Does nothing and returns false for any file that is not a Bruce file. The
 * converted copy is written next to the file and replaces it only after it was
 * written completely.
 *
 * @return true if the file was a Bruce file and was converted
 */
bool subghz_bruce_fix_file(struct Storage* storage, const char* path);

#ifdef __cplusplus
}
#endif
