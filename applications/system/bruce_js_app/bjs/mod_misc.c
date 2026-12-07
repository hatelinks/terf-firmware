/* serial.*, device.*, notification.*, led.*, audio.*, gpio.* */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BJS_BOARD_NAME "LilyGo T-Embed CC1101"

/* ---- serial (serial_js.cpp) ---- */

static void serial_value(JSContext* ctx, JSValue v) {
    char num[32];
    if(JS_IsUndefined(v)) {
        bjs_port_serial_write("undefined", 9);
    } else if(JS_IsNull(v)) {
        bjs_port_serial_write("null", 4);
    } else if(JS_IsNumber(ctx, v)) {
        double d = bjs_arg_double(ctx, 1, &v, 0, 0);
        int n = snprintf(num, sizeof(num), "%g", d);
        bjs_port_serial_write(num, n);
    } else if(JS_IsBool(v)) {
        if(JS_ToBool(ctx, v)) {
            bjs_port_serial_write("true", 4);
        } else {
            bjs_port_serial_write("false", 5);
        }
    } else {
        JSCStringBuf sb;
        size_t len = 0;
        const char* s = JS_ToCStringLen(ctx, &len, v, &sb);
        if(s) bjs_port_serial_write(s, len);
    }
}

static JSValue serial_print(JSContext* ctx, int argc, JSValue* argv, bool newline) {
    for(int i = 0; i < argc && i < 20; i++) {
        if(i) bjs_port_serial_write(" ", 1);
        serial_value(ctx, argv[i]);
    }
    if(newline) bjs_port_serial_write("\r\n", 2);
    return JS_UNDEFINED;
}

JSValue bjs_serial_print(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return serial_print(ctx, argc, argv, false);
}

JSValue bjs_serial_println(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    return serial_print(ctx, argc, argv, true);
}

JSValue bjs_serial_readln(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int timeout = bjs_arg_int(ctx, argc, argv, 0, 10000);
    if(timeout < 0) timeout = 0;
    char line[256];
    bjs_present(true);
    if(!bjs_port_serial_readln(line, sizeof(line), (uint32_t)timeout)) line[0] = '\0';
    size_t len = strlen(line);
    if(len && line[len - 1] == '\r') line[--len] = '\0';
    return JS_NewString(ctx, line);
}

JSValue bjs_serial_cmd(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char cmd[256];
    if(!bjs_arg_str(ctx, argc, argv, 0, cmd, sizeof(cmd))) return JS_FALSE;
    return JS_NewBool(bjs_port_serial_cmd(cmd));
}

/* ---- device (device_js.cpp) ---- */

JSValue bjs_device_get_name(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    const char* name = bjs_port_device_name();
    return JS_NewString(ctx, name && name[0] ? name : "Bruce");
}

JSValue bjs_device_get_board(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewString(ctx, BJS_BOARD_NAME);
}

JSValue bjs_device_get_version(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewString(ctx, BJS_VERSION);
}

JSValue bjs_device_get_battery_charge(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    BjsBattery b;
    bjs_port_battery(&b);
    return JS_NewInt32(ctx, b.percent);
}

JSValue bjs_device_get_battery_detailed(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    BjsBattery b;
    bjs_port_battery(&b);
    JSGCRef ref;
    JSValue* obj = JS_PushGCRef(ctx, &ref);
    *obj = JS_NewObject(ctx);
    bjs_set_int(ctx, obj, "battery_percent", b.percent);
    if(b.has_gauge) {
        bjs_set_int(ctx, obj, "remaining_capacity", b.remaining_mah);
        bjs_set_int(ctx, obj, "full_capacity", b.full_mah);
        bjs_set_int(ctx, obj, "design_capacity", b.design_mah);
        bjs_set_bool(ctx, obj, "is_charging", b.charging);
        bjs_set_double(ctx, obj, "voltage", b.voltage_mv / 1000.0);
        bjs_set_int(ctx, obj, "current_instant", b.current_ma);
        bjs_set_int(ctx, obj, "time_to_empty", b.time_to_empty_min);
    }
    return JS_PopGCRef(ctx, &ref);
}

JSValue bjs_device_get_free_heap_size(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    BjsHeapInfo h;
    bjs_port_heap_info(&h);
    JSGCRef ref;
    JSValue* obj = JS_PushGCRef(ctx, &ref);
    *obj = JS_NewObject(ctx);
    bjs_set_double(ctx, obj, "ram_free", h.ram_free);
    bjs_set_double(ctx, obj, "ram_min_free", h.ram_min_free);
    bjs_set_double(ctx, obj, "ram_largest_free_block", h.ram_largest_free_block);
    bjs_set_double(ctx, obj, "ram_size", h.ram_size);
    bjs_set_double(ctx, obj, "psram_free", h.psram_free);
    bjs_set_double(ctx, obj, "psram_size", h.psram_size);
    bjs_set_double(ctx, obj, "psram_largest_free_block", h.psram_largest_free_block);
    return JS_PopGCRef(ctx, &ref);
}

JSValue bjs_device_get_eeprom_size(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    (void)argc;
    (void)argv;
    return JS_NewInt32(ctx, 0);
}

/* ---- LEDs (led_js.cpp, notification_js.cpp) ---- */

static uint8_t led_r, led_g, led_b;

static int clamp255(int v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

JSValue bjs_led_set_color(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 3) return JS_UNDEFINED;
    led_r = clamp255(bjs_arg_int(ctx, argc, argv, 0, 0));
    led_g = clamp255(bjs_arg_int(ctx, argc, argv, 1, 0));
    led_b = clamp255(bjs_arg_int(ctx, argc, argv, 2, 0));
    bjs_port_led_set(led_r, led_g, led_b);
    return JS_UNDEFINED;
}

JSValue bjs_led_set_brightness(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    if(argc < 1) return JS_UNDEFINED;
    int b = bjs_arg_int(ctx, argc, argv, 0, 100);
    if(b < 0) b = 0;
    if(b > 100) b = 100;
    bjs_port_led_brightness((uint8_t)b);
    return JS_UNDEFINED;
}

JSValue bjs_led_off(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)ctx;
    (void)this_val;
    (void)argc;
    (void)argv;
    led_r = led_g = led_b = 0;
    bjs_port_led_set(0, 0, 0);
    return JS_UNDEFINED;
}

/* notification.blink(ms | "short" | "long") and led.blink(ms). Bruce
 * pulses GPIO 19, which is USB D- on this board, so the RGB LEDs are used:
 * a lit color blinks off, otherwise they flash white. */
JSValue bjs_notification_blink(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int ms = 500;
    if(argc > 0 && JS_IsNumber(ctx, argv[0])) {
        ms = bjs_arg_int(ctx, argc, argv, 0, 500);
    } else {
        char s[8];
        if(bjs_arg_str(ctx, argc, argv, 0, s, sizeof(s)) && strcmp(s, "long") == 0) ms = 1000;
    }
    if(ms < 10) ms = 10;
    if(ms > 5000) ms = 5000;
    bool lit = led_r || led_g || led_b;
    if(lit) {
        bjs_port_led_set(0, 0, 0);
    } else {
        bjs_port_led_set(255, 255, 255);
    }
    bjs_present(true);
    bjs_port_delay(ms);
    bjs_port_led_set(led_r, led_g, led_b);
    return JS_UNDEFINED;
}

/* ---- audio (audio_js.cpp) ---- */

JSValue bjs_audio_tone(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int freq = bjs_arg_int(ctx, argc, argv, 0, 500);
    int dur = bjs_arg_int(ctx, argc, argv, 1, 1000);
    bool non_blocking = argc > 2 && JS_ToBool(ctx, argv[2]);
    if(freq < 0) freq = 0;
    if(dur < 0) dur = 0;
    if(!non_blocking) bjs_present(true);
    bjs_port_tone((uint32_t)freq, (uint32_t)dur, !non_blocking);
    return JS_UNDEFINED;
}

JSValue bjs_audio_play_file(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    char path[BJS_PATH_MAX];
    if(argc < 1 || !bjs_arg_path(ctx, argv[0], path, sizeof(path))) return JS_FALSE;
    char cmd[BJS_PATH_MAX + 16];
    snprintf(cmd, sizeof(cmd), "music_player %s", path);
    return JS_NewBool(bjs_port_serial_cmd(cmd));
}

/* ---- gpio (gpio_js.cpp) ---- */

static int pin_arg(JSContext* ctx, int argc, JSValue* argv) {
    if(argc > 0 && JS_IsNumber(ctx, argv[0])) return bjs_arg_int(ctx, argc, argv, 0, -1);
    char s[8];
    if(bjs_arg_str(ctx, argc, argv, 0, s, sizeof(s)) && s[0] == 'G') return atoi(s + 1);
    return -1;
}

JSValue bjs_gpio_pin_mode(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int pin = pin_arg(ctx, argc, argv);
    int mode = bjs_arg_int(ctx, argc, argv, 1, 1);
    if(argc > 1 && JS_IsString(ctx, argv[1])) {
        char m[16];
        bjs_arg_str(ctx, argc, argv, 1, m, sizeof(m));
        if(strcmp(m, "input") == 0) mode = 1;
        if(strcmp(m, "output") == 0) mode = 3;
        if(strcmp(m, "input_pullup") == 0) mode = 5;
        if(strcmp(m, "input_pulldown") == 0) mode = 9;
    }
    if(pin >= 0) bjs_port_gpio_mode(pin, mode);
    return JS_UNDEFINED;
}

JSValue bjs_gpio_digital_write(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int pin = pin_arg(ctx, argc, argv);
    bool v = argc > 1 && JS_ToBool(ctx, argv[1]);
    if(pin >= 0) bjs_port_gpio_write(pin, v);
    return JS_UNDEFINED;
}

JSValue bjs_gpio_digital_read(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int pin = pin_arg(ctx, argc, argv);
    return JS_NewInt32(ctx, pin >= 0 ? bjs_port_gpio_read(pin) : 0);
}

JSValue bjs_gpio_analog_read(JSContext* ctx, JSValue* this_val, int argc, JSValue* argv) {
    (void)this_val;
    int pin = pin_arg(ctx, argc, argv);
    return JS_NewInt32(ctx, pin >= 0 ? bjs_port_gpio_analog_read(pin) : 0);
}
