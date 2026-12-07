/* Host implementation of the Bruce JS hardware port.
 *
 * Time is real time plus a virtual offset: delay() returns at once and moves
 * the clock forward, so scripts that wait for seconds finish in
 * milliseconds while parse and run times stay real. Input comes from a
 * scripted list of key events; files live under a temporary root. */
#define _GNU_SOURCE
#include "port_host.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_W 320
#define SCREEN_H 170
#define MAX_EVENTS 256

HostState host;

static uint64_t real_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static uint64_t real_start;
static uint64_t virtual_offset;

typedef struct {
    uint32_t at;
    BjsKey key;
    BjsPressType type;
} HostEvent;

static HostEvent events[MAX_EVENTS];
static int event_count, event_next;

void host_log(const char* fmt, ...) {
    if(!host.log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(host.log, fmt, ap);
    va_end(ap);
    fputc('\n', host.log);
    fflush(host.log);
}

void host_reset(void) {
    real_start = real_ms();
    virtual_offset = 0;
    event_count = event_next = 0;
    host.presents = 0;
    host.wifi_connected = false;
    host.timed_out = false;
    host.tx_count = 0;
    memset(host.fb, 0, sizeof(host.fb));
}

static BjsKey key_from_name(const char* s) {
    if(!strcmp(s, "prev") || !strcmp(s, "up")) return BjsKeyPrev;
    if(!strcmp(s, "next") || !strcmp(s, "down")) return BjsKeyNext;
    if(!strcmp(s, "sel") || !strcmp(s, "ok")) return BjsKeySel;
    if(!strcmp(s, "esc") || !strcmp(s, "back")) return BjsKeyEsc;
    if(!strcmp(s, "left")) return BjsKeyLeft;
    if(!strcmp(s, "right")) return BjsKeyRight;
    return BjsKeyNone;
}

/* "500:sel,800:next,3000:esc:long" (times in virtual ms) */
bool host_set_input(const char* spec) {
    event_count = event_next = 0;
    if(!spec) return true;
    char* copy = strdup(spec);
    char* save = NULL;
    for(char* tok = strtok_r(copy, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        if(event_count >= MAX_EVENTS) break;
        char* f1 = strchr(tok, ':');
        if(!f1) continue;
        *f1++ = '\0';
        char* f2 = strchr(f1, ':');
        if(f2) *f2++ = '\0';
        HostEvent* e = &events[event_count];
        e->at = (uint32_t)strtoul(tok, NULL, 10);
        e->key = key_from_name(f1);
        e->type = BjsPressShort;
        if(f2 && !strcmp(f2, "long")) e->type = BjsPressLong;
        if(f2 && !strcmp(f2, "repeat")) e->type = BjsPressRepeat;
        if(e->key == BjsKeyNone) {
            fprintf(stderr, "bad key in input: %s\n", f1);
            free(copy);
            return false;
        }
        event_count++;
    }
    free(copy);
    return true;
}

/* ---- time ---- */

void bjs_port_session_begin(bool gui) {
    (void)gui;
}

void bjs_port_session_end(void) {
}

uint32_t bjs_port_millis(void) {
    return (uint32_t)(real_ms() - real_start + virtual_offset);
}

void bjs_port_delay(uint32_t ms) {
    virtual_offset += ms;
}

/* ---- memory ---- */

void* bjs_port_malloc_large(size_t size) {
    return malloc(size ? size : 1);
}

void* bjs_port_realloc_large(void* ptr, size_t size) {
    return realloc(ptr, size ? size : 1);
}

void bjs_port_free_large(void* ptr) {
    free(ptr);
}

/* ---- display ---- */

int bjs_port_screen_width(void) {
    return SCREEN_W;
}

int bjs_port_screen_height(void) {
    return SCREEN_H;
}

void bjs_port_present(const uint16_t* fb, int width, int y0, int rows) {
    if(width != SCREEN_W || y0 < 0 || y0 + rows > SCREEN_H) {
        fprintf(stderr, "present out of range: w=%d y0=%d rows=%d\n", width, y0, rows);
        abort();
    }
    memcpy(&host.fb[y0 * SCREEN_W], &fb[y0 * SCREEN_W], (size_t)rows * SCREEN_W * 2);
    host.presents++;
}

static uint8_t brightness = 80;

uint8_t bjs_port_get_brightness(void) {
    return brightness;
}

void bjs_port_set_brightness(uint8_t percent, bool save) {
    brightness = percent;
    host_log("brightness %u save=%d", percent, save);
}

void bjs_port_restore_brightness(void) {
    brightness = 80;
}

bool host_write_ppm(const char* path) {
    FILE* f = fopen(path, "wb");
    if(!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for(int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint16_t c = host.fb[i];
        uint8_t rgb[3] = {
            (uint8_t)(((c >> 11) & 0x1F) * 255 / 31),
            (uint8_t)(((c >> 5) & 0x3F) * 255 / 63),
            (uint8_t)((c & 0x1F) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    return true;
}

/* ---- input ---- */

bool bjs_port_input_poll(BjsInputEvent* event) {
    /* Busy loops that only poll keys still move time forward. */
    virtual_offset += 1;
    uint32_t now = bjs_port_millis();
    if(event_next < event_count && events[event_next].at <= now) {
        event->key = events[event_next].key;
        event->type = events[event_next].type;
        host_log("key %d type %d at %u", event->key, event->type, now);
        event_next++;
        return true;
    }
    /* Past the time limit: hold Back so every script ends. */
    if(host.time_limit_ms && now > host.time_limit_ms && !host.timed_out) {
        event->key = BjsKeyEsc;
        event->type = BjsPressLong;
        host.timed_out = true;
        return true;
    }
    return false;
}

/* ---- files ---- */

static void real_path(const char* path, char* out, size_t size) {
    if(strncmp(path, "/ext", 4) == 0) {
        snprintf(out, size, "%s/ext%s", host.root, path + 4);
    } else if(strncmp(path, "/int", 4) == 0) {
        snprintf(out, size, "%s/int%s", host.root, path + 4);
    } else {
        fprintf(stderr, "unresolved path reached the port: %s\n", path);
        snprintf(out, size, "%s/invalid%s", host.root, path);
    }
}

bool bjs_port_fs_stat(const char* path, BjsStat* out) {
    char p[1024];
    real_path(path, p, sizeof(p));
    struct stat st;
    memset(out, 0, sizeof(*out));
    if(!strcmp(path, "/ext") && host.no_sd) return false;
    if(stat(p, &st) != 0) return false;
    out->exists = true;
    out->is_dir = S_ISDIR(st.st_mode);
    out->size = (uint32_t)st.st_size;
    return true;
}

char* bjs_port_fs_read_all(const char* path, size_t* out_len) {
    char p[1024];
    real_path(path, p, sizeof(p));
    FILE* f = fopen(p, "rb");
    if(!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if(n < 0) {
        fclose(f);
        return NULL;
    }
    char* buf = malloc((size_t)n + 1);
    if(buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if(!buf) return NULL;
    buf[n] = '\0';
    if(out_len) *out_len = (size_t)n;
    return buf;
}

bool bjs_port_fs_write(const char* path, const void* data, size_t len, char mode, int64_t position) {
    char p[1024];
    real_path(path, p, sizeof(p));
    FILE* f;
    if(position >= 0) {
        f = fopen(p, "r+b");
        if(f) fseek(f, (long)position, SEEK_SET);
    } else {
        f = fopen(p, mode == 'a' ? "ab" : "wb");
    }
    if(!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    fclose(f);
    return ok;
}

bool bjs_port_fs_remove(const char* path) {
    char p[1024];
    real_path(path, p, sizeof(p));
    return unlink(p) == 0;
}

bool bjs_port_fs_rename(const char* from, const char* to) {
    char a[1024], b[1024];
    real_path(from, a, sizeof(a));
    real_path(to, b, sizeof(b));
    return rename(a, b) == 0;
}

bool bjs_port_fs_mkdir(const char* path) {
    char p[1024];
    real_path(path, p, sizeof(p));
    return mkdir(p, 0755) == 0;
}

bool bjs_port_fs_rmdir(const char* path) {
    char p[1024];
    real_path(path, p, sizeof(p));
    return rmdir(p) == 0;
}

static int name_cmp(const void* a, const void* b) {
    return strcmp(*(char* const*)a, *(char* const*)b);
}

bool bjs_port_fs_list(const char* path, BjsDirCallback cb, void* ctx) {
    char p[1024];
    real_path(path, p, sizeof(p));
    DIR* d = opendir(p);
    if(!d) return false;
    /* Sorted so test output does not depend on the host file system. */
    char* names[512];
    int n = 0;
    struct dirent* e;
    while((e = readdir(d)) && n < 512) {
        if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        names[n++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, n, sizeof(char*), name_cmp);
    for(int i = 0; i < n; i++) {
        char full[1200];
        snprintf(full, sizeof(full), "%s/%s", p, names[i]);
        struct stat st;
        bool is_dir = false;
        uint32_t size = 0;
        if(stat(full, &st) == 0) {
            is_dir = S_ISDIR(st.st_mode);
            size = (uint32_t)st.st_size;
        }
        cb(ctx, names[i], is_dir, size);
        free(names[i]);
    }
    return true;
}

bool bjs_port_fs_space(const char* path, uint32_t* total_kib, uint32_t* free_kib) {
    bool sd = strncmp(path, "/ext", 4) == 0;
    *total_kib = sd ? 62521344 : 8192;
    *free_kib = sd ? 60000000 : 6000;
    return true;
}

/* ---- serial ---- */

void bjs_port_serial_write(const char* text, size_t len) {
    fwrite(text, 1, len, host.serial ? host.serial : stdout);
}

bool bjs_port_serial_readln(char* buf, size_t size, uint32_t timeout_ms) {
    if(host.serial_input && *host.serial_input) {
        const char* nl = strchr(host.serial_input, '\n');
        size_t n = nl ? (size_t)(nl - host.serial_input) : strlen(host.serial_input);
        if(n >= size) n = size - 1;
        memcpy(buf, host.serial_input, n);
        buf[n] = '\0';
        host.serial_input = nl ? nl + 1 : host.serial_input + strlen(host.serial_input);
        return true;
    }
    virtual_offset += timeout_ms;
    return false;
}

/* Test hook: "keys sel next ..." queues presses for the next dialog. */
static void queue_keys(const char* list) {
    char* copy = strdup(list);
    char* save = NULL;
    uint32_t at = bjs_port_millis() + 5;
    event_count = event_next = 0;
    for(char* tok = strtok_r(copy, " ", &save); tok && event_count < MAX_EVENTS;
        tok = strtok_r(NULL, " ", &save)) {
        HostEvent* e = &events[event_count++];
        char* type = strchr(tok, ':');
        if(type) *type++ = '\0';
        e->at = at++;
        e->key = key_from_name(tok);
        e->type = type && !strcmp(type, "long") ? BjsPressLong : BjsPressShort;
    }
    free(copy);
}

bool bjs_port_serial_cmd(const char* command) {
    host_log("serial cmd: %s", command);
    if(!strncmp(command, "keys ", 5)) {
        queue_keys(command + 5);
        return true;
    }
    return strncmp(command, "music_player", 12) != 0;
}

/* ---- device ---- */

void bjs_port_battery(BjsBattery* out) {
    memset(out, 0, sizeof(*out));
    out->percent = 87;
    out->voltage_mv = 4010;
}

void bjs_port_heap_info(BjsHeapInfo* out) {
    out->ram_free = 180000;
    out->ram_min_free = 150000;
    out->ram_largest_free_block = 110000;
    out->ram_size = 320000;
    out->psram_free = 7000000;
    out->psram_size = 8388608;
    out->psram_largest_free_block = 6000000;
}

const char* bjs_port_device_name(void) {
    return "Tembed";
}

void bjs_port_led_set(uint8_t r, uint8_t g, uint8_t b) {
    host_log("led %u %u %u", r, g, b);
}

void bjs_port_led_brightness(uint8_t percent) {
    host_log("led brightness %u", percent);
}

void bjs_port_tone(uint32_t freq_hz, uint32_t duration_ms, bool blocking) {
    host_log("tone %u %u", freq_hz, duration_ms);
    if(blocking) virtual_offset += duration_ms;
}

void bjs_port_gpio_mode(int pin, int mode) {
    host_log("gpio mode %d %d", pin, mode);
}

void bjs_port_gpio_write(int pin, int value) {
    host_log("gpio write %d %d", pin, value);
}

int bjs_port_gpio_read(int pin) {
    (void)pin;
    return 0;
}

int bjs_port_gpio_analog_read(int pin) {
    (void)pin;
    return 1234;
}

/* ---- radios: transmissions are recorded, reads return fixed signals ---- */

static char* dup_large(const char* s) {
    size_t n = strlen(s);
    char* out = malloc(n + 1);
    memcpy(out, s, n + 1);
    return out;
}

bool bjs_port_ir_transmit_file(const char* path) {
    BjsStat st;
    bool ok = bjs_port_fs_stat(path, &st) && st.exists && !st.is_dir;
    host_log("ir tx file %s -> %d", path, ok);
    if(ok) host.tx_count++;
    return ok;
}

bool bjs_port_ir_transmit(const char* protocol, const char* hex_data, int bits) {
    host_log("ir tx %s %s %d", protocol, hex_data, bits);
    host.tx_count++;
    return true;
}

char* bjs_port_ir_read(int timeout_s, bool raw) {
    virtual_offset += 500;
    (void)timeout_s;
    if(raw) {
        return dup_large(
            "Filetype: IR signals file\nVersion: 1\n#\nname: Signal\ntype: raw\n"
            "frequency: 38000\nduty_cycle: 0.330000\ndata: 9000 4500 560 560 560 1690\n");
    }
    return dup_large(
        "Filetype: IR signals file\nVersion: 1\n#\nname: Signal\ntype: parsed\n"
        "protocol: NEC\naddress: 07 00 00 00\ncommand: 02 00 00 00\n");
}

static uint32_t subghz_hz = 433920000;

bool bjs_port_subghz_set_frequency(uint32_t hz) {
    subghz_hz = hz;
    host_log("subghz freq %u", hz);
    return true;
}

bool bjs_port_subghz_transmit_file(const char* path) {
    BjsStat st;
    bool ok = bjs_port_fs_stat(path, &st) && st.exists;
    host_log("subghz tx file %s -> %d", path, ok);
    if(ok) host.tx_count++;
    return ok;
}

char* bjs_port_subghz_read(int timeout_s, bool raw) {
    (void)raw;
    virtual_offset += (uint64_t)timeout_s * 1000;
    char buf[256];
    snprintf(
        buf,
        sizeof(buf),
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: %u\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Princeton\nBit: 24\n"
        "Key: 00 00 00 00 00 12 34 56\nTE: 400\n",
        subghz_hz);
    return dup_large(buf);
}

/* ---- Wi-Fi ---- */

bool bjs_port_wifi_connected(void) {
    return host.wifi_connected;
}

int bjs_port_wifi_scan(BjsWifiNetwork* out, int max) {
    static const BjsWifiNetwork nets[] = {
        {"HomeNet", "AA:BB:CC:DD:EE:01", "WPA2_PSK", -48, 6},
        {"Cafe Guest", "AA:BB:CC:DD:EE:02", "OPEN", -71, 1},
        {"IPCAM-1234", "3C:84:6A:00:11:22", "WPA2_PSK", -60, 11},
    };
    int n = 3 < max ? 3 : max;
    memcpy(out, nets, n * sizeof(BjsWifiNetwork));
    virtual_offset += 2000;
    return n;
}

bool bjs_port_wifi_connect(const char* ssid, const char* password, int timeout_s) {
    (void)timeout_s;
    host.wifi_connected = !strcmp(ssid, "HomeNet") && !strcmp(password, "secret");
    return host.wifi_connected;
}

bool bjs_port_wifi_connect_saved(const char* ssid, int timeout_s) {
    (void)timeout_s;
    host.wifi_connected = !strcmp(ssid, "HomeNet");
    return host.wifi_connected;
}

void bjs_port_wifi_disconnect(void) {
    host.wifi_connected = false;
}

bool bjs_port_wifi_mac(char out[18]) {
    strcpy(out, "24:0A:C4:12:34:56");
    return true;
}

bool bjs_port_wifi_ip(char out[16]) {
    strcpy(out, "192.168.1.50");
    return true;
}

/* Bodies come from <root>/http/<host> if present, else a small JSON. */
bool bjs_port_http(const BjsHttpRequest* request, BjsHttpResponse* response) {
    memset(response, 0, sizeof(*response));
    host_log("http %s %s body=%zu headers=%zu", request->method, request->url, request->body_len, request->header_count);
    for(size_t i = 0; i < request->header_count; i++) {
        host_log("  header %s: %s", request->headers[i * 2], request->headers[i * 2 + 1]);
    }
    if(strstr(request->url, "unreachable")) {
        snprintf(response->error, sizeof(response->error), "connection refused");
        return false;
    }
    const char* h = strstr(request->url, "://");
    h = h ? h + 3 : request->url;
    char name[128];
    size_t n = strcspn(h, "/:?");
    if(n >= sizeof(name)) n = sizeof(name) - 1;
    memcpy(name, h, n);
    name[n] = '\0';
    char p[1024];
    snprintf(p, sizeof(p), "%s/http/%s", host.root, name);
    FILE* f = fopen(p, "rb");
    if(f) {
        fseek(f, 0, SEEK_END);
        size_t len = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        response->body = malloc(len + 1);
        len = fread(response->body, 1, len, f);
        response->body[len] = '\0';
        response->body_len = len;
        fclose(f);
    } else {
        response->body = dup_large("{\"ok\":true,\"value\":42}");
        response->body_len = strlen(response->body);
    }
    response->status = strstr(request->url, "/404") ? 404 : 200;
    response->content_length = (int64_t)response->body_len;
    response->headers = dup_large("content-type: application/json\nserver: host\n");
    return true;
}
