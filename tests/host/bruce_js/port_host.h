/* Host fakes behind the Bruce JS port, shared with the test runner. */
#pragma once

#include <bjs_port.h>

#include <stdarg.h>
#include <stdio.h>

typedef struct {
    const char* root; /* holds ext/ and int/ */
    bool no_sd; /* report the SD card as missing */
    FILE* log; /* hardware trace, NULL for none */
    FILE* serial; /* serial output, NULL for stdout */
    const char* serial_input; /* lines returned by serial.readln() */
    uint32_t time_limit_ms; /* virtual time after which Back is held */
    bool timed_out;
    bool wifi_connected;
    int tx_count;
    int presents;
    uint16_t fb[320 * 170];
} HostState;

extern HostState host;

void host_reset(void);
bool host_set_input(const char* spec);
bool host_write_ppm(const char* path);
void host_log(const char* fmt, ...);
