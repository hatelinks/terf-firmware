#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "wire_tools_core.h"

int main(void) {
    char buf[64];

    assert(strcmp(wt_i2c_name(0x24), "PN532 (NFC)") == 0);
    assert(strcmp(wt_i2c_name(0x55), "BQ27220 gauge") == 0);
    assert(strcmp(wt_i2c_name(0x6B), "BQ25896 charger") == 0);
    assert(strcmp(wt_i2c_name(0x7F), "unknown") == 0);

    const uint8_t d[] = {0x01, 0xAB, 0xFF};
    wt_hex_line(buf, sizeof(buf), d, sizeof(d));
    assert(strcmp(buf, "01 AB FF") == 0);
    wt_hex_line(buf, 6, d, sizeof(d)); // truncates, stays terminated
    assert(strlen(buf) < 6);
    wt_hex_line(buf, sizeof(buf), d, 0);
    assert(buf[0] == 0);

    assert(wt_edges_to_hz(2000, 1000) == 1000);
    assert(wt_edges_to_hz(0, 1000) == 0);
    assert(wt_edges_to_hz(10, 0) == 0);
    wt_format_hz(buf, sizeof(buf), 840);
    assert(strcmp(buf, "840 Hz") == 0);
    wt_format_hz(buf, sizeof(buf), 38000);
    assert(strcmp(buf, "38.00 kHz") == 0);
    wt_format_hz(buf, sizeof(buf), 1250000);
    assert(strcmp(buf, "1.25 MHz") == 0);

    assert(wt_cc1101_describe(0x00, 0x14, buf, sizeof(buf)));
    assert(!wt_cc1101_describe(0xFF, 0xFF, buf, sizeof(buf)));
    assert(strstr(buf, "no reply"));
    assert(!wt_cc1101_describe(0x12, 0x34, buf, sizeof(buf)));
    assert(wt_nrf24_describe(0x03, 0x0E, buf, sizeof(buf)));
    assert(!wt_nrf24_describe(0x00, 0x00, buf, sizeof(buf)));
    assert(!wt_nrf24_describe(0x07, 0x0E, buf, sizeof(buf)));

    assert(wt_baud_at(4) == 115200);
    assert(wt_baud_at(WT_BAUD_COUNT) == 9600);

    WtLog log;
    memset(&log, 0, sizeof(log));
    wt_log_add(&log, (const uint8_t*)"hi\r\nyo", 6);
    assert(strcmp(wt_log_line(&log, 0), "yo") == 0);
    assert(strcmp(wt_log_line(&log, 1), "hi") == 0);
    assert(log.total == 6);

    // Wrapping and non-printable bytes.
    wt_log_reset(&log);
    uint8_t longline[WT_LOG_COLS + 5];
    memset(longline, 'a', sizeof(longline));
    longline[3] = 0x01;
    wt_log_add(&log, longline, sizeof(longline));
    assert(strlen(wt_log_line(&log, 1)) == WT_LOG_COLS);
    assert(wt_log_line(&log, 1)[3] == '.');
    assert(strlen(wt_log_line(&log, 0)) == 5);

    // Hex mode wraps by whole bytes.
    wt_log_reset(&log);
    wt_log_set_hex(&log, true);
    uint8_t bytes[12];
    for(size_t i = 0; i < sizeof(bytes); i++) bytes[i] = (uint8_t)(0xA0 + i);
    wt_log_add(&log, bytes, sizeof(bytes));
    assert(strncmp(wt_log_line(&log, 1), "A0 A1 A2", 8) == 0);
    assert(strlen(wt_log_line(&log, 1)) <= WT_LOG_COLS);

    // Old lines fall off the ring without corrupting it.
    wt_log_reset(&log);
    wt_log_set_hex(&log, false);
    for(int i = 0; i < 100; i++) wt_log_add(&log, (const uint8_t*)"x\n", 2);
    assert(strcmp(wt_log_line(&log, 1), "x") == 0);
    assert(strcmp(wt_log_line(&log, 99), "") == 0);

    puts("wire_tools_core tests passed");
    return 0;
}
