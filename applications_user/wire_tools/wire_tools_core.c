#include "wire_tools_core.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t addr;
    const char* name;
} WtI2cName;

static const WtI2cName wt_i2c_names[] = {
    {0x10, "QMC/touch"},
    {0x1E, "Magnetometer"},
    {0x20, "PCF8574/MCP23017"},
    {0x24, "PN532 (NFC)"},
    {0x27, "PCF8574 LCD"},
    {0x28, "BNO055/RFID2"},
    {0x29, "VL53L0X/TCS34725"},
    {0x38, "FT6336/AHT"},
    {0x3C, "SSD1306 OLED"},
    {0x3D, "SSD1306 OLED"},
    {0x40, "INA219/HDC1080"},
    {0x44, "SHT3x"},
    {0x48, "ADS1115/TMP102"},
    {0x50, "EEPROM 24Cxx"},
    {0x51, "PCF8563 RTC"},
    {0x55, "BQ27220 gauge"},
    {0x57, "MAX30102/EEPROM"},
    {0x5A, "MLX90614/CCS811"},
    {0x68, "DS3231/MPU6050"},
    {0x69, "MPU6050"},
    {0x6B, "BQ25896 charger"},
    {0x70, "TCA9548A mux"},
    {0x76, "BME280/BMP280"},
    {0x77, "BME280/BMP180"},
};

const char* wt_i2c_name(uint8_t addr) {
    for(size_t i = 0; i < sizeof(wt_i2c_names) / sizeof(wt_i2c_names[0]); i++) {
        if(wt_i2c_names[i].addr == addr) return wt_i2c_names[i].name;
    }
    return "unknown";
}

void wt_hex_line(char* out, size_t out_size, const uint8_t* data, size_t len) {
    if(!out || out_size == 0) return;
    out[0] = 0;
    size_t off = 0;
    for(size_t i = 0; i < len && off + 3 < out_size; i++) {
        off += (size_t)snprintf(out + off, out_size - off, i ? " %02X" : "%02X", data[i]);
    }
}

uint32_t wt_edges_to_hz(uint32_t edges, uint32_t window_ms) {
    if(window_ms == 0) return 0;
    // Two edges per period.
    return (uint32_t)(((uint64_t)edges * 1000ULL) / ((uint64_t)window_ms * 2ULL));
}

void wt_format_hz(char* out, size_t out_size, uint32_t hz) {
    if(hz >= 1000000U) {
        snprintf(out, out_size, "%lu.%02lu MHz", (unsigned long)(hz / 1000000U),
                 (unsigned long)((hz % 1000000U) / 10000U));
    } else if(hz >= 10000U) {
        snprintf(out, out_size, "%lu.%02lu kHz", (unsigned long)(hz / 1000U),
                 (unsigned long)((hz % 1000U) / 10U));
    } else {
        snprintf(out, out_size, "%lu Hz", (unsigned long)hz);
    }
}

bool wt_cc1101_describe(uint8_t partnum, uint8_t version, char* out, size_t out_size) {
    bool silent = (partnum == 0xFF && version == 0xFF) || (partnum == 0x00 && version == 0x00);
    bool ok = partnum == 0x00 && (version == 0x04 || version == 0x14);
    if(ok) {
        snprintf(out, out_size, "CC1101 ok  part %02X ver %02X", partnum, version);
    } else if(silent) {
        snprintf(out, out_size, "no reply (%02X %02X): power or CS", partnum, version);
    } else {
        snprintf(out, out_size, "unexpected %02X %02X", partnum, version);
    }
    return ok;
}

bool wt_nrf24_describe(uint8_t setup_aw, uint8_t status, char* out, size_t out_size) {
    bool silent = (setup_aw == 0xFF && status == 0xFF) || (setup_aw == 0x00 && status == 0x00);
    bool ok = setup_aw >= 1 && setup_aw <= 3 && !silent;
    if(ok) {
        snprintf(out, out_size, "nRF24 ok  aw %02X st %02X", setup_aw, status);
    } else if(silent) {
        snprintf(out, out_size, "no reply (%02X %02X): not fitted?", setup_aw, status);
    } else {
        snprintf(out, out_size, "unexpected aw %02X st %02X", setup_aw, status);
    }
    return ok;
}

static const uint32_t wt_bauds[WT_BAUD_COUNT] = {9600, 19200, 38400, 57600, 115200, 230400, 921600};

uint32_t wt_baud_at(size_t index) {
    return wt_bauds[index % WT_BAUD_COUNT];
}

void wt_log_reset(WtLog* log) {
    bool hex = log->hex;
    memset(log, 0, sizeof(*log));
    log->hex = hex;
}

void wt_log_set_hex(WtLog* log, bool hex) {
    log->hex = hex;
}

static void wt_log_newline(WtLog* log) {
    log->head = (log->head + 1) % WT_LOG_LINES;
    log->lines[log->head][0] = 0;
    log->col = 0;
}

static void wt_log_put(WtLog* log, const char* s) {
    size_t n = strlen(s);
    if(log->col + n > WT_LOG_COLS) wt_log_newline(log);
    memcpy(&log->lines[log->head][log->col], s, n);
    log->col += n;
    log->lines[log->head][log->col] = 0;
}

void wt_log_add(WtLog* log, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        log->total++;
        if(log->hex) {
            char tmp[4];
            snprintf(tmp, sizeof(tmp), "%02X ", b);
            wt_log_put(log, tmp);
        } else if(b == '\n') {
            wt_log_newline(log);
        } else if(b == '\r') {
            continue;
        } else {
            char tmp[2] = {(b >= 32 && b < 127) ? (char)b : '.', 0};
            wt_log_put(log, tmp);
        }
    }
}

const char* wt_log_line(const WtLog* log, size_t i) {
    if(i >= WT_LOG_LINES) return "";
    return log->lines[(log->head + WT_LOG_LINES - i) % WT_LOG_LINES];
}
