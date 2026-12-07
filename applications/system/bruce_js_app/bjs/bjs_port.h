/* Hardware port of the Bruce JS runtime.
 *
 * Every binding in bjs/ talks to the device only through these functions.
 * bjs_port_furi.c implements them on top of Furi; tests/host/bruce_js
 * implements them with in-memory fakes so the whole runtime, including the
 * real engine and real scripts, runs on a PC. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- session ----
 * Called around a script run or a UI session. With `gui` the port takes the
 * input events and keeps the backlight on; at the end it restores the
 * backlight and turns the LEDs off. */
void bjs_port_session_begin(bool gui);
void bjs_port_session_end(void);

/* ---- time ---- */
uint32_t bjs_port_millis(void);
void bjs_port_delay(uint32_t ms);

/* ---- memory for the engine arena, framebuffers and big file buffers ---- */
void* bjs_port_malloc_large(size_t size);
void* bjs_port_realloc_large(void* ptr, size_t size);
void bjs_port_free_large(void* ptr);

/* ---- display ---- */
int bjs_port_screen_width(void);
int bjs_port_screen_height(void);
/* Copies rows [y0, y0 + rows) of a full-width framebuffer to the panel.
 * Pixels are in the panel byte order (see BJS_FB_SWAP in bjs_gfx.h). */
void bjs_port_present(const uint16_t* fb, int width, int y0, int rows);
uint8_t bjs_port_get_brightness(void);
void bjs_port_set_brightness(uint8_t percent, bool save);
void bjs_port_restore_brightness(void);

/* ---- input ---- */
typedef enum {
    BjsKeyNone = 0,
    BjsKeyPrev,
    BjsKeyNext,
    BjsKeySel,
    BjsKeyEsc,
    BjsKeyLeft,
    BjsKeyRight,
} BjsKey;

typedef enum {
    BjsPressShort, /* a completed click or one wheel step */
    BjsPressLong, /* held past the long press threshold */
    BjsPressRepeat, /* auto repeat while held */
} BjsPressType;

typedef struct {
    BjsKey key;
    BjsPressType type;
} BjsInputEvent;

/* Non blocking: returns true and fills `event` while events are queued. */
bool bjs_port_input_poll(BjsInputEvent* event);

/* ---- files ----
 * Paths are already resolved by the runtime: "/ext/..." for the SD card,
 * "/int/..." for internal flash. */
typedef struct {
    bool exists;
    bool is_dir;
    uint32_t size;
} BjsStat;

bool bjs_port_fs_stat(const char* path, BjsStat* out);
/* Reads the whole file into a buffer from bjs_port_malloc_large. A terminating
 * zero is appended (not counted in `out_len`). */
char* bjs_port_fs_read_all(const char* path, size_t* out_len);
/* mode: 'w' truncates, 'a' appends. position < 0 means "no seek",
 * otherwise the write starts at byte `position` of the existing file. */
bool bjs_port_fs_write(const char* path, const void* data, size_t len, char mode, int64_t position);
bool bjs_port_fs_remove(const char* path);
bool bjs_port_fs_rename(const char* from, const char* to);
bool bjs_port_fs_mkdir(const char* path);
bool bjs_port_fs_rmdir(const char* path);
/* Calls `cb` for every entry, in directory order. Returns false if `path` is
 * not a readable directory. */
typedef void (*BjsDirCallback)(void* ctx, const char* name, bool is_dir, uint32_t size);
bool bjs_port_fs_list(const char* path, BjsDirCallback cb, void* ctx);
/* Total and free space in KiB of the volume holding `path`. */
bool bjs_port_fs_space(const char* path, uint32_t* total_kib, uint32_t* free_kib);

/* ---- serial console ---- */
void bjs_port_serial_write(const char* text, size_t len);
/* Reads one line (without the newline) into `buf`. Returns false on timeout. */
bool bjs_port_serial_readln(char* buf, size_t size, uint32_t timeout_ms);
/* Runs a console command. Returns false if it is unknown. */
bool bjs_port_serial_cmd(const char* command);

/* ---- device ---- */
typedef struct {
    int percent;
    bool charging;
    int voltage_mv;
    int current_ma;
    int remaining_mah;
    int full_mah;
    int design_mah;
    int time_to_empty_min;
    bool has_gauge;
} BjsBattery;

typedef struct {
    uint32_t ram_free;
    uint32_t ram_min_free;
    uint32_t ram_largest_free_block;
    uint32_t ram_size;
    uint32_t psram_free;
    uint32_t psram_size;
    uint32_t psram_largest_free_block;
} BjsHeapInfo;

void bjs_port_battery(BjsBattery* out);
void bjs_port_heap_info(BjsHeapInfo* out);
const char* bjs_port_device_name(void);

/* ---- LEDs, buzzer ---- */
void bjs_port_led_set(uint8_t r, uint8_t g, uint8_t b);
void bjs_port_led_brightness(uint8_t percent);
void bjs_port_tone(uint32_t freq_hz, uint32_t duration_ms, bool blocking);

/* ---- GPIO ---- */
void bjs_port_gpio_mode(int pin, int mode);
void bjs_port_gpio_write(int pin, int value);
int bjs_port_gpio_read(int pin);
int bjs_port_gpio_analog_read(int pin);

/* ---- infrared ----
 * Text results use the Flipper/Bruce .ir file format. The returned strings
 * come from bjs_port_malloc_large. */
bool bjs_port_ir_transmit_file(const char* path);
bool bjs_port_ir_transmit(const char* protocol, const char* hex_data, int bits);
char* bjs_port_ir_read(int timeout_s, bool raw);

/* ---- Sub-GHz ---- */
bool bjs_port_subghz_set_frequency(uint32_t hz);
bool bjs_port_subghz_transmit_file(const char* path);
char* bjs_port_subghz_read(int timeout_s, bool raw);

/* ---- Wi-Fi ---- */
typedef struct {
    char ssid[33];
    char mac[18];
    const char* encryption;
    int rssi;
    int channel;
} BjsWifiNetwork;

bool bjs_port_wifi_connected(void);
/* Returns the number of networks written to `out` (radio is started on
 * demand), or -1 if the scan failed. */
int bjs_port_wifi_scan(BjsWifiNetwork* out, int max);
bool bjs_port_wifi_connect(const char* ssid, const char* password, int timeout_s);
/* Uses a saved password if there is one. */
bool bjs_port_wifi_connect_saved(const char* ssid, int timeout_s);
void bjs_port_wifi_disconnect(void);
bool bjs_port_wifi_mac(char out[18]);
bool bjs_port_wifi_ip(char out[16]);

typedef struct {
    const char* url;
    const char* method;
    const char* body;
    size_t body_len;
    const char* const* headers; /* key, value, key, value, ... */
    size_t header_count; /* number of key/value pairs */
} BjsHttpRequest;

typedef struct {
    int status; /* <= 0 on transport error */
    char* body; /* bjs_port_malloc_large, zero terminated */
    size_t body_len;
    int64_t content_length;
    /* response headers as "name: value\n" lines, bjs_port_malloc_large */
    char* headers;
    char error[64];
} BjsHttpResponse;

bool bjs_port_http(const BjsHttpRequest* request, BjsHttpResponse* response);

#ifdef __cplusplus
}
#endif
