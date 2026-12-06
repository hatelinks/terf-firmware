#include "bruce_sub_compat.h"

#include <stdio.h>
#include <string.h>

#define FLIPPER_PRESET_PREFIX "FuriHalSubGhzPreset"

static const char* const bruce_presets[] = {
    "Ook270Async",
    "Ook650Async",
    "2FSKDev238Async",
    "2FSKDev12KAsync",
    "2FSKDev476Async",
    "MSK99_97KbAsync",
    "GFSK9_99KbAsync",
    "Custom",
};

static void copy_line(char* out, size_t out_size, const char* line) {
    snprintf(out, out_size, "%s", line);
}

static const char* skip_spaces(const char* s) {
    while(*s == ' ' || *s == '\t') s++;
    return s;
}

bool bruce_sub_is_bruce_header(const char* line) {
    return strncmp(line, "Filetype: Bruce SubGhz File", 27) == 0;
}

bool bruce_sub_convert_line(const char* line, bool is_raw, char* out, size_t out_size) {
    if(!out || out_size == 0) return false;
    if(!line) {
        out[0] = 0;
        return false;
    }

    if(bruce_sub_is_bruce_header(line)) {
        snprintf(
            out,
            out_size,
            "Filetype: Flipper SubGhz %s File",
            is_raw ? "RAW" : "Key");
        return true;
    }

    if(strcmp(line, "Version 1") == 0) {
        copy_line(out, out_size, "Version: 1");
        return true;
    }

    if(strncmp(line, "Preset:", 7) == 0) {
        const char* value = skip_spaces(line + 7);
        if(strncmp(value, FLIPPER_PRESET_PREFIX, strlen(FLIPPER_PRESET_PREFIX)) == 0) {
            copy_line(out, out_size, line);
            return false;
        }
        // Old Bruce captures wrote a bare number; they were all OOK 650.
        const char* mapped = NULL;
        if(strcmp(value, "0") == 0) {
            mapped = "Ook650Async";
        } else {
            for(size_t i = 0; i < sizeof(bruce_presets) / sizeof(bruce_presets[0]); i++) {
                if(strcmp(value, bruce_presets[i]) == 0) {
                    mapped = bruce_presets[i];
                    break;
                }
            }
        }
        if(mapped) {
            snprintf(out, out_size, "Preset: %s%s", FLIPPER_PRESET_PREFIX, mapped);
            return true;
        }
    }

    copy_line(out, out_size, line);
    return false;
}
