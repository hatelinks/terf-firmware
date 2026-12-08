/**
 * Daily alarm (hour:minute, local time) for the Clock & Alarm app.
 *
 * A 1 s timer compares the local time and calls the registered callback once
 * per matching minute. Before deep sleep the next alarm is armed as a timer
 * wake-up, so the alarm also rings when the device is off; on that wake the
 * callback runs as soon as the alarm app registers it.
 */
#include "furi_hal_rtc.h"

#include <furi.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <toolbox/saved_struct.h>

#define TAG "RtcAlarm"

#define ALARM_PATH    "/int/.alarm.settings"
#define ALARM_MAGIC   0x4C
#define ALARM_VERSION 1

/* A timer wake-up within this window of the alarm time counts as the alarm. */
#define ALARM_WAKE_WINDOW_S 120

typedef struct {
    uint8_t hour;
    uint8_t minute;
    uint8_t enabled;
} AlarmSettings;

static AlarmSettings alarm = {.hour = 7, .minute = 0, .enabled = 0};
static FuriHalRtcAlarmCallback alarm_callback = NULL;
static void* alarm_context = NULL;
static esp_timer_handle_t alarm_timer = NULL;
static volatile bool alarm_pending = false;
/* Minute of the day (plus day) that already fired, so it fires once. */
static uint32_t alarm_fired_key = UINT32_MAX;

static uint32_t alarm_minute_key(const DateTime* dt) {
    return ((uint32_t)dt->year * 400u + dt->month * 32u + dt->day) * 1440u +
           dt->hour * 60u + dt->minute;
}

static void alarm_fire(void) {
    FuriHalRtcAlarmCallback cb = alarm_callback;
    if(cb) {
        cb(alarm_context);
    } else {
        alarm_pending = true;
    }
}

static void alarm_timer_callback(void* arg) {
    UNUSED(arg);
    if(!alarm.enabled) return;
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    if(now.hour != alarm.hour || now.minute != alarm.minute) return;
    const uint32_t key = alarm_minute_key(&now);
    if(key == alarm_fired_key) return;
    alarm_fired_key = key;
    FURI_LOG_I(TAG, "Alarm %02u:%02u", alarm.hour, alarm.minute);
    alarm_fire();
}

/* Seconds from now to the next alarm time, 1..86400. */
static uint32_t alarm_seconds_until_next(void) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    const int32_t now_s = now.hour * 3600 + now.minute * 60 + now.second;
    const int32_t alarm_s = alarm.hour * 3600 + alarm.minute * 60;
    int32_t delta = alarm_s - now_s;
    if(delta <= 0) delta += 24 * 3600;
    return (uint32_t)delta;
}

void furi_hal_rtc_alarm_init(void) {
    AlarmSettings stored;
    if(saved_struct_load(ALARM_PATH, &stored, sizeof(stored), ALARM_MAGIC, ALARM_VERSION) &&
       stored.hour < 24 && stored.minute < 60) {
        alarm = stored;
    }

    /* Woken by the alarm timer: ring once the alarm app is up. */
    if(alarm.enabled && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
        DateTime now;
        furi_hal_rtc_get_datetime(&now);
        const int32_t now_s = now.hour * 3600 + now.minute * 60 + now.second;
        int32_t diff = now_s - (alarm.hour * 3600 + alarm.minute * 60);
        if(diff < -12 * 3600) diff += 24 * 3600;
        if(diff > 12 * 3600) diff -= 24 * 3600;
        if(diff >= -ALARM_WAKE_WINDOW_S && diff <= ALARM_WAKE_WINDOW_S) {
            alarm_pending = true;
            if(now.hour == alarm.hour && now.minute == alarm.minute) {
                alarm_fired_key = alarm_minute_key(&now);
            }
        }
    }

    const esp_timer_create_args_t args = {
        .callback = alarm_timer_callback,
        .name = "rtc_alarm",
        .skip_unhandled_events = true,
    };
    if(esp_timer_create(&args, &alarm_timer) == ESP_OK) {
        esp_timer_start_periodic(alarm_timer, 1000000);
    }
}

void furi_hal_rtc_set_alarm(const DateTime* datetime, bool enabled) {
    if(datetime) {
        alarm.hour = datetime->hour < 24 ? datetime->hour : 0;
        alarm.minute = datetime->minute < 60 ? datetime->minute : 0;
    }
    alarm.enabled = enabled ? 1 : 0;
    alarm_fired_key = UINT32_MAX;
    saved_struct_save(ALARM_PATH, &alarm, sizeof(alarm), ALARM_MAGIC, ALARM_VERSION);
}

bool furi_hal_rtc_get_alarm(DateTime* datetime) {
    if(datetime) {
        furi_hal_rtc_get_datetime(datetime);
        datetime->hour = alarm.hour;
        datetime->minute = alarm.minute;
        datetime->second = 0;
    }
    return alarm.enabled;
}

void furi_hal_rtc_set_alarm_callback(FuriHalRtcAlarmCallback callback, void* context) {
    alarm_context = context;
    alarm_callback = callback;
    if(callback && alarm_pending) {
        alarm_pending = false;
        callback(context);
    }
}

void furi_hal_rtc_alarm_prepare_sleep(void) {
    if(!alarm.enabled) return;
    const uint32_t seconds = alarm_seconds_until_next();
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    FURI_LOG_I(TAG, "Wake for alarm in %lu s", (unsigned long)seconds);
}
