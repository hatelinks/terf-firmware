/* Furi implementation of the Bruce JS hardware port. */
#include "bjs_port.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_display.h>
#include <furi_hal_light.h>
#include <furi_hal_power.h>
#include <furi_hal_speaker.h>
#include <furi_hal_version.h>
#include <input/input.h>
#include <notification/notification_app.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/stream.h>

#include <infrared.h>
#include <infrared_signal.h>
#include <infrared_worker.h>

#include <lib/subghz/devices/devices.h>
#include <lib/subghz/protocols/protocol_items.h>
#include <lib/subghz/protocols/raw.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/transmitter.h>
#include <lib/subghz/bruce_sub_compat.h>
#include "js_app/modules/js_subghz/radio_device_loader.h"

#include <wifi.h>
#include <wlan_hal.h>
#include <wlan_passwords.h>

#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_timer.h>

#include <stdio.h>
#include <string.h>

#define TAG "BruceJs"

/* ---- session: input subscription and backlight while a script runs ---- */

static FuriMessageQueue* input_queue;
static FuriPubSubSubscription* input_sub;
static FuriPubSub* input_pubsub;

static void input_callback(const void* value, void* context) {
    furi_message_queue_put(context, value, 0);
}

void bjs_port_session_begin(bool gui) {
    if(!gui || input_queue) return;
    input_queue = furi_message_queue_alloc(32, sizeof(InputEvent));
    input_pubsub = furi_record_open(RECORD_INPUT_EVENTS);
    input_sub = furi_pubsub_subscribe(input_pubsub, input_callback, input_queue);
    NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
    notification_message(n, &sequence_display_backlight_enforce_on);
    furi_record_close(RECORD_NOTIFICATION);
}

void bjs_port_session_end(void) {
    if(!input_queue) return;
    furi_pubsub_unsubscribe(input_pubsub, input_sub);
    furi_record_close(RECORD_INPUT_EVENTS);
    furi_message_queue_free(input_queue);
    input_queue = NULL;
    input_sub = NULL;
    NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
    notification_message(n, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_NOTIFICATION);
    furi_hal_light_set_rgb_all(0, 0, 0);
}

/* ---- time ---- */

uint32_t bjs_port_millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void bjs_port_delay(uint32_t ms) {
    furi_delay_ms(ms ? ms : 1);
}

/* ---- memory: PSRAM first ---- */

void* bjs_port_malloc_large(size_t size) {
    void* p = heap_caps_malloc(size ? size : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!p) p = heap_caps_malloc(size ? size : 1, MALLOC_CAP_8BIT);
    return p;
}

void* bjs_port_realloc_large(void* ptr, size_t size) {
    void* p = heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!p) p = heap_caps_realloc(ptr, size, MALLOC_CAP_8BIT);
    return p;
}

void bjs_port_free_large(void* ptr) {
    heap_caps_free(ptr);
}

/* ---- display ---- */

int bjs_port_screen_width(void) {
    return furi_hal_display_get_h_res();
}

int bjs_port_screen_height(void) {
    return furi_hal_display_get_v_res();
}

void bjs_port_present(const uint16_t* fb, int width, int y0, int rows) {
    if(rows <= 0) return;
    furi_hal_display_blit_rgb565(0, y0, width, rows, fb + (size_t)y0 * width);
}

static int brightness_override = -1;

static float settings_brightness(void) {
    NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
    float b = n->settings.display_brightness;
    furi_record_close(RECORD_NOTIFICATION);
    return b;
}

uint8_t bjs_port_get_brightness(void) {
    if(brightness_override >= 0) return (uint8_t)brightness_override;
    return (uint8_t)(settings_brightness() * 100.0f + 0.5f);
}

void bjs_port_set_brightness(uint8_t percent, bool save) {
    /* Saving changes the setting itself, so it goes first: the backlight
     * HAL never goes above the brightness setting. */
    brightness_override = percent;
    if(save) {
        NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
        n->settings.display_brightness = percent / 100.0f;
        notification_message_save_settings(n);
        furi_record_close(RECORD_NOTIFICATION);
        brightness_override = -1;
    }
    furi_hal_display_set_backlight((uint8_t)(percent * 255 / 100));
}

void bjs_port_restore_brightness(void) {
    brightness_override = -1;
    furi_hal_display_set_backlight((uint8_t)(settings_brightness() * 255.0f));
}

/* ---- input ---- */

bool bjs_port_input_poll(BjsInputEvent* event) {
    if(!input_queue) return false;
    InputEvent ev;
    while(furi_message_queue_get(input_queue, &ev, 0) == FuriStatusOk) {
        BjsPressType type;
        if(ev.type == InputTypeShort) {
            type = BjsPressShort;
        } else if(ev.type == InputTypeLong) {
            type = BjsPressLong;
        } else if(ev.type == InputTypeRepeat) {
            type = BjsPressRepeat;
        } else {
            continue;
        }
        switch(ev.key) {
        case InputKeyUp:
            event->key = BjsKeyPrev;
            break;
        case InputKeyDown:
            event->key = BjsKeyNext;
            break;
        case InputKeyOk:
            event->key = BjsKeySel;
            break;
        case InputKeyBack:
            event->key = BjsKeyEsc;
            break;
        case InputKeyLeft:
            event->key = BjsKeyLeft;
            break;
        case InputKeyRight:
            event->key = BjsKeyRight;
            break;
        default:
            continue;
        }
        event->type = type;
        return true;
    }
    return false;
}

/* ---- files ---- */

bool bjs_port_fs_stat(const char* path, BjsStat* out) {
    memset(out, 0, sizeof(*out));
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FileInfo info;
    FS_Error err = storage_common_stat(storage, path, &info);
    furi_record_close(RECORD_STORAGE);
    if(err != FSE_OK) return false;
    out->exists = true;
    out->is_dir = file_info_is_dir(&info);
    out->size = (uint32_t)info.size;
    return true;
}

char* bjs_port_fs_read_all(const char* path, size_t* out_len) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    char* buf = NULL;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = (size_t)storage_file_size(file);
        buf = bjs_port_malloc_large(size + 1);
        if(buf) {
            size_t got = 0;
            while(got < size) {
                size_t n = storage_file_read(file, buf + got, size - got);
                if(n == 0) break;
                got += n;
            }
            buf[got] = '\0';
            if(out_len) *out_len = got;
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return buf;
}

bool bjs_port_fs_write(const char* path, const void* data, size_t len, char mode, int64_t position) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    FS_OpenMode open_mode = mode == 'a' ? FSOM_OPEN_APPEND : FSOM_CREATE_ALWAYS;
    if(position >= 0) open_mode = FSOM_OPEN_ALWAYS;
    bool ok = storage_file_open(file, path, FSAM_WRITE, open_mode);
    if(ok && position >= 0) ok = storage_file_seek(file, (uint32_t)position, true);
    if(ok && len) ok = storage_file_write(file, data, len) == len;
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool bjs_port_fs_remove(const char* path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = storage_common_remove(storage, path) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool bjs_port_fs_rename(const char* from, const char* to) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = storage_common_rename(storage, from, to) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool bjs_port_fs_mkdir(const char* path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = storage_simply_mkdir(storage, path);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool bjs_port_fs_rmdir(const char* path) {
    return bjs_port_fs_remove(path);
}

bool bjs_port_fs_list(const char* path, BjsDirCallback cb, void* ctx) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir = storage_file_alloc(storage);
    bool ok = storage_dir_open(dir, path);
    if(ok) {
        FileInfo info;
        char name[256];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            cb(ctx, name, file_info_is_dir(&info), (uint32_t)info.size);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

bool bjs_port_fs_space(const char* path, uint32_t* total_kib, uint32_t* free_kib) {
    uint64_t total = 0, free_bytes = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = storage_common_fs_info(storage, strncmp(path, "/int", 4) == 0 ? "/int" : "/ext", &total, &free_bytes) ==
              FSE_OK;
    furi_record_close(RECORD_STORAGE);
    *total_kib = (uint32_t)(total / 1024);
    *free_kib = (uint32_t)(free_bytes / 1024);
    return ok;
}

/* ---- serial console ---- */

void bjs_port_serial_write(const char* text, size_t len) {
    furi_thread_stdout_write(text, len);
    if(len && text[len - 1] == '\n') furi_thread_stdout_flush();
}

/* Reads from the thread's stdin: the console pipe when the script was
 * started with the "brucejs" command, nothing otherwise. */
bool bjs_port_serial_readln(char* buf, size_t size, uint32_t timeout_ms) {
    furi_thread_stdout_flush();
    size_t n = 0;
    uint32_t start = bjs_port_millis();
    while((uint32_t)(bjs_port_millis() - start) < timeout_ms) {
        char c;
        if(furi_thread_stdin_read(&c, 1, furi_ms_to_ticks(20)) != 1) continue;
        if(c == '\r') continue;
        if(c == '\n') {
            buf[n] = '\0';
            return true;
        }
        if(n + 1 < size) buf[n++] = c;
    }
    buf[n] = '\0';
    return n > 0;
}

bool bjs_port_serial_cmd(const char* command) {
    FURI_LOG_W(TAG, "serial.cmd is not supported: %s", command);
    return false;
}

/* ---- device ---- */

void bjs_port_battery(BjsBattery* out) {
    memset(out, 0, sizeof(*out));
    out->percent = furi_hal_power_get_pct();
    out->charging = furi_hal_power_is_charging();
    out->has_gauge = furi_hal_power_gauge_is_ok();
    if(out->has_gauge) {
        out->voltage_mv = (int)(furi_hal_power_get_battery_voltage(FuriHalPowerICFuelGauge) * 1000.0f);
        out->current_ma = (int)(furi_hal_power_get_battery_current(FuriHalPowerICFuelGauge) * 1000.0f);
        out->remaining_mah = (int)furi_hal_power_get_battery_remaining_capacity();
        out->full_mah = (int)furi_hal_power_get_battery_full_capacity();
        out->design_mah = (int)furi_hal_power_get_battery_design_capacity();
    }
}

void bjs_port_heap_info(BjsHeapInfo* out) {
    multi_heap_info_t info;
    heap_caps_get_info(&info, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    out->ram_free = info.total_free_bytes;
    out->ram_min_free = info.minimum_free_bytes;
    out->ram_largest_free_block = info.largest_free_block;
    out->ram_size = heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    out->psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    out->psram_size = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    out->psram_largest_free_block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
}

const char* bjs_port_device_name(void) {
    return furi_hal_version_get_name_ptr();
}

/* ---- LEDs and speaker ---- */

static uint8_t led_percent = 100;
static uint8_t led_rgb[3];

static void led_apply(void) {
    furi_hal_light_set_rgb_all(
        led_rgb[0] * led_percent / 100, led_rgb[1] * led_percent / 100, led_rgb[2] * led_percent / 100);
}

void bjs_port_led_set(uint8_t r, uint8_t g, uint8_t b) {
    led_rgb[0] = r;
    led_rgb[1] = g;
    led_rgb[2] = b;
    led_apply();
}

void bjs_port_led_brightness(uint8_t percent) {
    led_percent = percent;
    led_apply();
}

void bjs_port_tone(uint32_t freq_hz, uint32_t duration_ms, bool blocking) {
    if(!freq_hz || !duration_ms) return;
    if(!furi_hal_speaker_acquire(100)) return;
    furi_hal_speaker_start((float)freq_hz, 1.0f);
    /* Non blocking tones still end on time: scripts use them as beeps. */
    furi_delay_ms(blocking ? duration_ms : (duration_ms < 50 ? duration_ms : 50));
    furi_hal_speaker_stop();
    furi_hal_speaker_release();
}

/* ---- GPIO ----
 * Only the pins on the expansion header (UART RX/TX, shared with the nRF24
 * on the Plus) can be driven. Everything else on this board belongs to the
 * display, SD, radios or USB: Bruce scripts written for other boards (an
 * LED on GPIO 19, which is USB D- here) must not break the device. */
static bool pin_writable(int pin) {
    return pin == 43 || pin == 44;
}

void bjs_port_gpio_mode(int pin, int mode) {
    if(!pin_writable(pin)) return;
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << pin,
        .mode = (mode & 0x02) ? GPIO_MODE_INPUT_OUTPUT : GPIO_MODE_INPUT,
        .pull_up_en = (mode & 0x04) ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = (mode & 0x08) ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}

void bjs_port_gpio_write(int pin, int value) {
    if(!pin_writable(pin)) return;
    gpio_set_level(pin, value ? 1 : 0);
}

int bjs_port_gpio_read(int pin) {
    if(pin < 0 || pin >= GPIO_NUM_MAX) return 0;
    return gpio_get_level(pin);
}

int bjs_port_gpio_analog_read(int pin) {
    (void)pin;
    /* Every ADC capable pin is taken by on-board hardware. */
    return 0;
}

/* ---- infrared ---- */

bool bjs_port_ir_transmit_file(const char* path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    InfraredSignal* signal = infrared_signal_alloc();
    FuriString* tmp = furi_string_alloc();
    uint32_t version = 0;
    int sent = 0;
    if(flipper_format_file_open_existing(ff, path) && flipper_format_read_header(ff, tmp, &version)) {
        /* Like Bruce, send every signal of the file in order. */
        while(!INFRARED_ERROR_PRESENT(infrared_signal_read_name(ff, tmp))) {
            if(INFRARED_ERROR_PRESENT(infrared_signal_read_body(signal, ff))) break;
            if(sent) furi_delay_ms(50);
            infrared_signal_transmit(signal);
            sent++;
        }
    }
    furi_string_free(tmp);
    infrared_signal_free(signal);
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);
    return sent > 0;
}

static uint8_t reverse8(uint8_t b) {
    b = (uint8_t)((b & 0xF0) >> 4 | (b & 0x0F) << 4);
    b = (uint8_t)((b & 0xCC) >> 2 | (b & 0x33) << 2);
    b = (uint8_t)((b & 0xAA) >> 1 | (b & 0x55) << 1);
    return b;
}

/* Bruce passes IRremoteESP8266 style values (MSB first). NEC, NECext and
 * Samsung32 are converted to Flipper address/command. */
bool bjs_port_ir_transmit(const char* protocol, const char* hex_data, int bits) {
    (void)bits;
    uint64_t v = strtoull(hex_data, NULL, 16);
    uint8_t b0 = reverse8((uint8_t)(v >> 24)), b1 = reverse8((uint8_t)(v >> 16));
    uint8_t b2 = reverse8((uint8_t)(v >> 8));
    InfraredMessage msg = {0};
    if(!strcasecmp(protocol, "NEC")) {
        msg.protocol = InfraredProtocolNEC;
        msg.address = b0;
        msg.command = b2;
    } else if(!strcasecmp(protocol, "NECext") || !strcasecmp(protocol, "NEC_EXT")) {
        msg.protocol = InfraredProtocolNECext;
        msg.address = b0 | (b1 << 8);
        msg.command = b2 | (reverse8((uint8_t)v) << 8);
    } else if(!strcasecmp(protocol, "SAMSUNG") || !strcasecmp(protocol, "Samsung32")) {
        msg.protocol = InfraredProtocolSamsung32;
        msg.address = b0;
        msg.command = b2;
    } else {
        return false;
    }
    InfraredSignal* signal = infrared_signal_alloc();
    infrared_signal_set_message(signal, &msg);
    infrared_signal_transmit(signal);
    infrared_signal_free(signal);
    return true;
}

typedef struct {
    InfraredSignal* signal;
    volatile bool done;
} IrReadCtx;

static void ir_rx_callback(void* context, InfraredWorkerSignal* received) {
    IrReadCtx* c = context;
    if(c->done) return;
    if(infrared_worker_signal_is_decoded(received)) {
        infrared_signal_set_message(c->signal, infrared_worker_get_decoded_signal(received));
    } else {
        const uint32_t* timings;
        size_t count;
        infrared_worker_get_raw_signal(received, &timings, &count);
        infrared_signal_set_raw_signal(
            c->signal, timings, count, INFRARED_COMMON_CARRIER_FREQUENCY, INFRARED_COMMON_DUTY_CYCLE);
    }
    c->done = true;
}

static char* stream_to_text(FlipperFormat* ff) {
    Stream* s = flipper_format_get_raw_stream(ff);
    size_t len = stream_size(s);
    char* text = bjs_port_malloc_large(len + 1);
    if(!text) return NULL;
    stream_rewind(s);
    len = stream_read(s, (uint8_t*)text, len);
    text[len] = '\0';
    return text;
}

char* bjs_port_ir_read(int timeout_s, bool raw) {
    IrReadCtx c = {.signal = infrared_signal_alloc(), .done = false};
    InfraredWorker* worker = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(worker, !raw);
    infrared_worker_rx_enable_blink_on_receiving(worker, true);
    infrared_worker_rx_set_received_signal_callback(worker, ir_rx_callback, &c);
    infrared_worker_rx_start(worker);
    uint32_t start = bjs_port_millis();
    while(!c.done && (uint32_t)(bjs_port_millis() - start) < (uint32_t)timeout_s * 1000) {
        furi_delay_ms(20);
    }
    infrared_worker_rx_stop(worker);
    infrared_worker_free(worker);

    char* text = NULL;
    if(c.done) {
        FlipperFormat* ff = flipper_format_string_alloc();
        flipper_format_write_header_cstr(ff, "IR signals file", 1);
        if(!INFRARED_ERROR_PRESENT(infrared_signal_save(c.signal, ff, "Signal"))) {
            text = stream_to_text(ff);
        }
        flipper_format_free(ff);
    }
    infrared_signal_free(c.signal);
    return text;
}

/* ---- Sub-GHz ---- */

static uint32_t subghz_frequency = 433920000;

static SubGhzEnvironment* subghz_env_alloc(void) {
    SubGhzEnvironment* env = subghz_environment_alloc();
    subghz_environment_load_keystore(env, SUBGHZ_KEYSTORE_DIR_NAME);
    subghz_environment_load_keystore(env, SUBGHZ_KEYSTORE_DIR_USER_NAME);
    subghz_environment_set_alutech_at_4n_rainbow_table_file_name(env, SUBGHZ_ALUTECH_AT_4N_DIR_NAME);
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(env, SUBGHZ_NICE_FLOR_S_DIR_NAME);
    subghz_environment_set_protocol_registry(env, (void*)&subghz_protocol_registry);
    return env;
}

static const SubGhzDevice* subghz_open(void) {
    subghz_devices_init();
    const SubGhzDevice* dev = radio_device_loader_set(NULL, SubGhzRadioDeviceTypeExternalCC1101);
    if(!dev) {
        subghz_devices_deinit();
        return NULL;
    }
    subghz_devices_reset(dev);
    subghz_devices_idle(dev);
    return dev;
}

static void subghz_close(const SubGhzDevice* dev) {
    subghz_devices_sleep(dev);
    radio_device_loader_end(dev);
    subghz_devices_deinit();
}

bool bjs_port_subghz_set_frequency(uint32_t hz) {
    const SubGhzDevice* dev = subghz_open();
    if(!dev) return false;
    bool ok = subghz_devices_is_frequency_valid(dev, hz);
    subghz_close(dev);
    if(ok) subghz_frequency = hz;
    return ok;
}

static FuriHalSubGhzPreset preset_from_name(const char* name) {
    if(!strcmp(name, "FuriHalSubGhzPresetOok270Async")) return FuriHalSubGhzPresetOok270Async;
    if(!strcmp(name, "FuriHalSubGhzPresetOok650Async")) return FuriHalSubGhzPresetOok650Async;
    if(!strcmp(name, "FuriHalSubGhzPreset2FSKDev238Async")) return FuriHalSubGhzPreset2FSKDev238Async;
    if(!strcmp(name, "FuriHalSubGhzPreset2FSKDev12KAsync")) return FuriHalSubGhzPreset2FSKDev12KAsync;
    if(!strcmp(name, "FuriHalSubGhzPreset2FSKDev476Async")) return FuriHalSubGhzPreset2FSKDev476Async;
    if(!strcmp(name, "FuriHalSubGhzPresetCustom")) return FuriHalSubGhzPresetCustom;
    return FuriHalSubGhzPresetIDLE;
}

/* Same flow as the Flipper JS subghz.transmitFile(): parsed files repeat in
 * the protocol layer, RAW files are played once. */
bool bjs_port_subghz_transmit_file(const char* path) {
    const SubGhzDevice* dev = subghz_open();
    if(!dev) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FlipperFormat* ff_raw = NULL;
    SubGhzEnvironment* env = subghz_env_alloc();
    SubGhzTransmitter* tx = NULL;
    FuriString* tmp = furi_string_alloc();
    uint32_t version = 0, frequency = 0;
    bool sent = false;

    /* Files saved by Bruce get the Flipper header first (Bruce still reads
     * them), as the Sub-GHz app does. */
    subghz_bruce_fix_file(storage, path);

    do {
        if(!flipper_format_file_open_existing(ff, path)) break;
        if(!flipper_format_read_header(ff, tmp, &version)) break;
        if(strcmp(furi_string_get_cstr(tmp), SUBGHZ_KEY_FILE_TYPE) != 0 &&
           strcmp(furi_string_get_cstr(tmp), SUBGHZ_RAW_FILE_TYPE) != 0) {
            break;
        }
        if(!flipper_format_read_uint32(ff, "Frequency", &frequency, 1)) break;
        if(!subghz_devices_is_frequency_valid(dev, frequency)) break;
        if(!flipper_format_read_string(ff, "Preset", tmp)) break;
        FuriHalSubGhzPreset preset = preset_from_name(furi_string_get_cstr(tmp));
        if(preset == FuriHalSubGhzPresetIDLE) break;
        if(preset == FuriHalSubGhzPresetCustom) {
            uint32_t n = 0;
            if(!flipper_format_get_value_count(ff, "Custom_preset_data", &n) || !n || (n % 2)) break;
            uint8_t* data = malloc(n);
            bool ok = flipper_format_read_hex(ff, "Custom_preset_data", data, n);
            if(ok) subghz_devices_load_preset(dev, preset, data);
            free(data);
            if(!ok) break;
        } else {
            subghz_devices_load_preset(dev, preset, NULL);
        }
        subghz_devices_set_frequency(dev, frequency);
        if(!flipper_format_read_string(ff, "Protocol", tmp)) break;
        bool is_raw = furi_string_equal(tmp, "RAW");
        if(is_raw) {
            ff_raw = flipper_format_string_alloc();
            subghz_protocol_raw_gen_fff_data(ff_raw, path, subghz_devices_get_name(dev));
        } else {
            uint32_t repeat = 10;
            flipper_format_insert_or_update_uint32(ff, "Repeat", &repeat, 1);
        }
        tx = subghz_transmitter_alloc_init(env, furi_string_get_cstr(tmp));
        if(!tx) break;
        if(subghz_transmitter_deserialize(tx, is_raw ? ff_raw : ff) != SubGhzProtocolStatusOk) break;
        flipper_format_file_close(ff);

        furi_hal_power_suppress_charge_enter();
        subghz_devices_set_tx(dev);
        if(subghz_devices_start_async_tx(dev, subghz_transmitter_yield, tx)) {
            while(!subghz_devices_is_async_complete_tx(dev)) furi_delay_ms(50);
            subghz_devices_stop_async_tx(dev);
            sent = true;
        }
        subghz_transmitter_stop(tx);
        furi_hal_power_suppress_charge_exit();
    } while(false);

    subghz_devices_idle(dev);
    if(tx) subghz_transmitter_free(tx);
    furi_string_free(tmp);
    subghz_environment_free(env);
    if(ff_raw) flipper_format_free(ff_raw);
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);
    subghz_close(dev);
    return sent;
}

typedef struct {
    FuriStreamBuffer* stream;
    volatile bool overrun;
    FlipperFormat* result;
    SubGhzRadioPreset* preset;
} SubGhzReadCtx;

static void subghz_capture(bool level, uint32_t duration, void* context) {
    SubGhzReadCtx* c = context;
    LevelDuration ld = level_duration_make(level, duration);
    if(c->overrun) {
        c->overrun = false;
        ld = level_duration_reset();
    }
    if(furi_stream_buffer_send(c->stream, &ld, sizeof(ld), 0) != sizeof(ld)) c->overrun = true;
}

static void subghz_decoded(SubGhzReceiver* receiver, SubGhzProtocolDecoderBase* decoder, void* context) {
    UNUSED(receiver);
    SubGhzReadCtx* c = context;
    if(c->result) return;
    FlipperFormat* ff = flipper_format_string_alloc();
    if(subghz_protocol_decoder_base_serialize(decoder, ff, c->preset) == SubGhzProtocolStatusOk) {
        c->result = ff;
    } else {
        flipper_format_free(ff);
    }
}

#define RAW_MAX_SAMPLES 2048

/* read(): first decoded signal as a .sub key file. readRaw(): the first
 * burst as a RAW .sub file. */
char* bjs_port_subghz_read(int timeout_s, bool raw) {
    const SubGhzDevice* dev = subghz_open();
    if(!dev) return NULL;
    SubGhzReadCtx c = {
        .stream = furi_stream_buffer_alloc(sizeof(LevelDuration) * 1024, sizeof(LevelDuration)),
    };
    SubGhzRadioPreset preset = {
        .name = furi_string_alloc_set("FuriHalSubGhzPresetOok650Async"),
        .frequency = subghz_frequency,
    };
    c.preset = &preset;
    SubGhzEnvironment* env = subghz_env_alloc();
    SubGhzReceiver* receiver = subghz_receiver_alloc_init(env);
    subghz_receiver_set_filter(receiver, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(receiver, subghz_decoded, &c);

    int32_t* samples = raw ? bjs_port_malloc_large(RAW_MAX_SAMPLES * sizeof(int32_t)) : NULL;
    size_t sample_count = 0;
    uint32_t last_pulse = 0;

    subghz_devices_begin(dev);
    subghz_devices_reset(dev);
    subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(dev, subghz_frequency);
    furi_hal_power_suppress_charge_enter();
    subghz_devices_start_async_rx(dev, subghz_capture, &c);

    uint32_t start = bjs_port_millis();
    while((uint32_t)(bjs_port_millis() - start) < (uint32_t)timeout_s * 1000) {
        LevelDuration ld;
        if(furi_stream_buffer_receive(c.stream, &ld, sizeof(ld), 10) != sizeof(ld)) {
            /* A RAW capture ends after 300 ms without pulses. */
            if(raw && sample_count >= 64 && (uint32_t)(bjs_port_millis() - last_pulse) > 300) break;
            continue;
        }
        if(level_duration_is_reset(ld)) {
            subghz_receiver_reset(receiver);
            continue;
        }
        bool level = level_duration_get_level(ld);
        uint32_t duration = level_duration_get_duration(ld);
        if(raw) {
            if(duration < 10000 && sample_count < RAW_MAX_SAMPLES && samples) {
                if(sample_count || level) {
                    samples[sample_count++] = level ? (int32_t)duration : -(int32_t)duration;
                    last_pulse = bjs_port_millis();
                }
            }
            if(sample_count >= RAW_MAX_SAMPLES) break;
        } else {
            subghz_receiver_decode(receiver, level, duration);
            if(c.result) break;
        }
    }

    subghz_devices_stop_async_rx(dev);
    furi_hal_power_suppress_charge_exit();
    subghz_devices_end(dev);

    char* text = NULL;
    if(raw && sample_count >= 16) {
        size_t cap = 160 + sample_count * 8 + (sample_count / 512 + 1) * 12;
        text = bjs_port_malloc_large(cap);
        if(text) {
            size_t n = snprintf(
                text,
                cap,
                "Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\n"
                "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: RAW\n",
                (unsigned long)subghz_frequency);
            for(size_t i = 0; i < sample_count && n < cap; i++) {
                if(i % 512 == 0) n += snprintf(text + n, cap - n, "%sRAW_Data:", i ? "\n" : "");
                n += snprintf(text + n, cap - n, " %ld", (long)samples[i]);
            }
            if(n < cap) snprintf(text + n, cap - n, "\n");
        }
    } else if(c.result) {
        FlipperFormat* out = flipper_format_string_alloc();
        flipper_format_write_header_cstr(out, SUBGHZ_KEY_FILE_TYPE, SUBGHZ_KEY_FILE_VERSION);
        char* header = stream_to_text(out);
        char* body = stream_to_text(c.result);
        if(header && body) {
            size_t hl = strlen(header), bl = strlen(body);
            text = bjs_port_malloc_large(hl + bl + 1);
            if(text) {
                memcpy(text, header, hl);
                memcpy(text + hl, body, bl + 1);
            }
        }
        if(header) bjs_port_free_large(header);
        if(body) bjs_port_free_large(body);
        flipper_format_free(out);
        flipper_format_free(c.result);
    }

    if(samples) bjs_port_free_large(samples);
    subghz_receiver_free(receiver);
    subghz_environment_free(env);
    furi_string_free(preset.name);
    furi_stream_buffer_free(c.stream);
    subghz_close(dev);
    return text;
}

/* ---- Wi-Fi ---- */

static const char* auth_name(wifi_auth_mode_t mode) {
    static const char* const names[] = {
        "OPEN",
        "WEP",
        "WPA_PSK",
        "WPA2_PSK",
        "WPA_WPA2_PSK",
        "ENTERPRISE",
        "WPA3_PSK",
        "WPA2_WPA3_PSK",
        "WAPI_PSK",
    };
    if((unsigned)mode < sizeof(names) / sizeof(names[0])) return names[mode];
    return "UNKNOWN";
}

bool bjs_port_wifi_connected(void) {
    Wifi* wifi = furi_record_open(RECORD_WIFI);
    bool connected = wifi_is_connected(wifi);
    furi_record_close(RECORD_WIFI);
    return connected;
}

int bjs_port_wifi_scan(BjsWifiNetwork* out, int max) {
    if(!wlan_hal_is_started() && !wlan_hal_start()) return -1;
    wifi_ap_record_t* records = NULL;
    uint16_t count = 0;
    if(!wlan_hal_scan(&records, &count, (uint16_t)max)) return -1;
    int n = count < max ? count : max;
    for(int i = 0; i < n; i++) {
        snprintf(out[i].ssid, sizeof(out[i].ssid), "%s", (const char*)records[i].ssid);
        snprintf(
            out[i].mac,
            sizeof(out[i].mac),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            records[i].bssid[0],
            records[i].bssid[1],
            records[i].bssid[2],
            records[i].bssid[3],
            records[i].bssid[4],
            records[i].bssid[5]);
        out[i].encryption = auth_name(records[i].authmode);
        out[i].rssi = records[i].rssi;
        out[i].channel = records[i].primary;
    }
    free(records);
    return n;
}

bool bjs_port_wifi_connect(const char* ssid, const char* password, int timeout_s) {
    if(!wlan_hal_is_started() && !wlan_hal_start()) return false;
    if(!wlan_hal_connect(ssid, password ? password : "", NULL, 0)) return false;
    uint32_t start = bjs_port_millis();
    bool ok = false;
    while((uint32_t)(bjs_port_millis() - start) < (uint32_t)(timeout_s > 0 ? timeout_s : 10) * 1000) {
        if(wlan_hal_is_connected()) {
            ok = true;
            break;
        }
        furi_delay_ms(250);
    }
    if(ok) {
        Wifi* wifi = furi_record_open(RECORD_WIFI);
        wifi_mark_connected(wifi, ssid);
        furi_record_close(RECORD_WIFI);
        if(password && password[0]) wlan_password_save(ssid, password);
    } else {
        wlan_hal_disconnect();
    }
    return ok;
}

bool bjs_port_wifi_connect_saved(const char* ssid, int timeout_s) {
    char password[65] = "";
    if(!wlan_password_read(ssid, password, sizeof(password))) return false;
    return bjs_port_wifi_connect(ssid, password, timeout_s);
}

void bjs_port_wifi_disconnect(void) {
    wlan_hal_disconnect();
}

bool bjs_port_wifi_mac(char out[18]) {
    uint8_t m[6];
    if(!wlan_hal_get_own_mac(m)) return false;
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    return true;
}

bool bjs_port_wifi_ip(char out[16]) {
    uint32_t ip = wlan_hal_get_own_ip();
    if(!ip) return false;
    /* lwIP keeps addresses in network order: first octet in the low byte. */
    snprintf(
        out,
        16,
        "%lu.%lu.%lu.%lu",
        (unsigned long)(ip & 0xFF),
        (unsigned long)((ip >> 8) & 0xFF),
        (unsigned long)((ip >> 16) & 0xFF),
        (unsigned long)((ip >> 24) & 0xFF));
    return true;
}

/* ---- HTTP ---- */

#define HTTP_MAX_BODY (512 * 1024)
#define HTTP_MAX_HEADERS_TEXT 2048

typedef struct {
    char* text;
    size_t len;
} HeaderText;

static esp_err_t http_event(esp_http_client_event_t* evt) {
    HeaderText* h = evt->user_data;
    if(evt->event_id != HTTP_EVENT_ON_HEADER || !h || !h->text) return ESP_OK;
    int n = snprintf(
        h->text + h->len, HTTP_MAX_HEADERS_TEXT - h->len, "%s: %s\n", evt->header_key, evt->header_value);
    if(n > 0 && h->len + n < HTTP_MAX_HEADERS_TEXT) h->len += n;
    return ESP_OK;
}

static esp_http_client_method_t http_method(const char* m) {
    if(!strcasecmp(m, "POST")) return HTTP_METHOD_POST;
    if(!strcasecmp(m, "PUT")) return HTTP_METHOD_PUT;
    if(!strcasecmp(m, "PATCH")) return HTTP_METHOD_PATCH;
    if(!strcasecmp(m, "DELETE")) return HTTP_METHOD_DELETE;
    if(!strcasecmp(m, "HEAD")) return HTTP_METHOD_HEAD;
    if(!strcasecmp(m, "OPTIONS")) return HTTP_METHOD_OPTIONS;
    return HTTP_METHOD_GET;
}

bool bjs_port_http(const BjsHttpRequest* request, BjsHttpResponse* response) {
    memset(response, 0, sizeof(*response));
    HeaderText headers = {.text = bjs_port_malloc_large(HTTP_MAX_HEADERS_TEXT), .len = 0};
    if(headers.text) headers.text[0] = '\0';

    esp_http_client_config_t cfg = {
        .url = request->url,
        .timeout_ms = 30000,
        .buffer_size = 2048,
        .event_handler = http_event,
        .user_data = &headers,
        /* Same TLS settings as the rest of this firmware's HTTP clients. */
        .skip_cert_common_name_check = true,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if(!client) {
        snprintf(response->error, sizeof(response->error), "client init failed");
        bjs_port_free_large(headers.text);
        return false;
    }
    esp_http_client_set_method(client, http_method(request->method ? request->method : "GET"));
    for(size_t i = 0; i < request->header_count; i++) {
        esp_http_client_set_header(client, request->headers[i * 2], request->headers[i * 2 + 1]);
    }

    bool ok = false;
    esp_err_t err = esp_http_client_open(client, (int)request->body_len);
    if(err != ESP_OK) {
        snprintf(response->error, sizeof(response->error), "%s", esp_err_to_name(err));
    } else {
        if(request->body_len) esp_http_client_write(client, request->body, (int)request->body_len);
        int64_t length = esp_http_client_fetch_headers(client);
        response->status = esp_http_client_get_status_code(client);
        size_t cap = length > 0 ? (size_t)length + 1 : 16 * 1024;
        if(cap > HTTP_MAX_BODY) cap = HTTP_MAX_BODY;
        response->body = bjs_port_malloc_large(cap);
        size_t total = 0;
        if(!response->body) {
            snprintf(response->error, sizeof(response->error), "out of memory");
        } else {
            for(;;) {
                if(total + 1 >= cap) {
                    if(cap >= HTTP_MAX_BODY) break;
                    size_t next = cap * 2 > HTTP_MAX_BODY ? HTTP_MAX_BODY : cap * 2;
                    char* grown = bjs_port_realloc_large(response->body, next);
                    if(!grown) break;
                    response->body = grown;
                    cap = next;
                }
                int r = esp_http_client_read(client, response->body + total, (int)(cap - 1 - total));
                if(r <= 0) break;
                total += (size_t)r;
            }
            response->body[total] = '\0';
            response->body_len = total;
            response->content_length = length > 0 ? length : (int64_t)total;
            ok = response->status > 0;
        }
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    response->headers = headers.text;
    return ok;
}
