// Hardware-independent helpers for Wire Tools. Kept free of Furi and ESP-IDF
// headers so they can be tested on the host.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Known 7-bit I2C addresses on this board and common modules.
const char* wt_i2c_name(uint8_t addr);

// "AA BB CC" for up to len bytes; always terminates out.
void wt_hex_line(char* out, size_t out_size, const uint8_t* data, size_t len);

// Frequency in Hz from the number of edges seen in a window.
uint32_t wt_edges_to_hz(uint32_t edges, uint32_t window_ms);

// "1.25 MHz", "840 Hz", "0 Hz".
void wt_format_hz(char* out, size_t out_size, uint32_t hz);

// CC1101 status registers PARTNUM (0x30) and VERSION (0x31).
bool wt_cc1101_describe(uint8_t partnum, uint8_t version, char* out, size_t out_size);

// nRF24L01 registers SETUP_AW (0x03, reset value 3) and the STATUS byte (reset value 0x0E).
bool wt_nrf24_describe(uint8_t setup_aw, uint8_t status, char* out, size_t out_size);

#define WT_BAUD_COUNT 7U
uint32_t wt_baud_at(size_t index);

#define WT_LOG_LINES 10U
#define WT_LOG_COLS  24U

// Receive log: wraps printable text into fixed-width lines, or shows hex.
typedef struct {
    char lines[WT_LOG_LINES][WT_LOG_COLS + 1];
    size_t head; // index of the line being written
    size_t col;
    bool hex;
    uint32_t total;
} WtLog;

void wt_log_reset(WtLog* log);
void wt_log_set_hex(WtLog* log, bool hex);
void wt_log_add(WtLog* log, const uint8_t* data, size_t len);
// i = 0 is the newest line.
const char* wt_log_line(const WtLog* log, size_t i);

#ifdef __cplusplus
}
#endif
