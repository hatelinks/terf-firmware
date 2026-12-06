#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bruce_sub_compat.h"

static void expect(const char* in, bool raw, const char* want, bool changed) {
    char out[128];
    bool c = bruce_sub_convert_line(in, raw, out, sizeof(out));
    if(strcmp(out, want) != 0 || c != changed) {
        printf("FAIL: '%s' -> '%s' (%d), want '%s' (%d)\n", in, out, c, want, changed);
        assert(0);
    }
}

int main(void) {
    assert(bruce_sub_is_bruce_header("Filetype: Bruce SubGhz File"));
    assert(!bruce_sub_is_bruce_header("Filetype: Flipper SubGhz RAW File"));

    expect("Filetype: Bruce SubGhz File", true, "Filetype: Flipper SubGhz RAW File", true);
    expect("Filetype: Bruce SubGhz File", false, "Filetype: Flipper SubGhz Key File", true);
    expect("Version 1", true, "Version: 1", true);
    expect("Version: 1", true, "Version: 1", false);

    expect("Preset: 0", true, "Preset: FuriHalSubGhzPresetOok650Async", true);
    expect("Preset: Ook650Async", true, "Preset: FuriHalSubGhzPresetOok650Async", true);
    expect("Preset: Ook270Async", false, "Preset: FuriHalSubGhzPresetOok270Async", true);
    expect("Preset: 2FSKDev476Async", false, "Preset: FuriHalSubGhzPreset2FSKDev476Async", true);
    expect("Preset: GFSK9_99KbAsync", false, "Preset: FuriHalSubGhzPresetGFSK9_99KbAsync", true);
    expect(
        "Preset: FuriHalSubGhzPresetOok650Async",
        true,
        "Preset: FuriHalSubGhzPresetOok650Async",
        false);
    expect("Preset: SomethingElse", true, "Preset: SomethingElse", false);

    expect("Frequency: 433920000", true, "Frequency: 433920000", false);
    expect("Protocol: RAW", true, "Protocol: RAW", false);
    expect("RAW_Data: 100 -200 300", true, "RAW_Data: 100 -200 300", false);
    expect("", true, "", false);

    /* Small output buffers truncate but stay terminated. */
    char tiny[8];
    bruce_sub_convert_line("Filetype: Bruce SubGhz File", true, tiny, sizeof(tiny));
    assert(strlen(tiny) < sizeof(tiny));

    puts("bruce_sub_compat tests passed");
    return 0;
}
