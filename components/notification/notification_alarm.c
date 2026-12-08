#include "notification_alarm.h"
#include "notification_messages.h"

#include <furi.h>
#include <furi_hal_speaker.h>
#include <saved_struct.h>
#include <storage/storage.h>

#define TAG "NotificationAlarm"

#define ALARM_SETTINGS_PATH    INT_PATH(".alarm_sound.settings")
#define ALARM_SETTINGS_MAGIC   0x41
#define ALARM_SETTINGS_VERSION 0x01

static const NotificationSequence alarm_classic = {
    &message_sound_alarm,
    &message_force_display_brightness_setting_1f,
    &message_display_backlight_on,
    &message_note_c7,
    &message_delay_250,
    &message_display_backlight_off,
    &message_note_c4,
    &message_delay_250,
    &message_display_backlight_on,
    &message_note_c7,
    &message_delay_250,
    &message_display_backlight_off,
    &message_note_c4,
    &message_delay_250,
    &message_sound_off,
    &message_display_backlight_on,
    NULL,
};

static const NotificationSequence alarm_beeps = {
    &message_sound_alarm,
    &message_force_display_brightness_setting_1f,
    &message_display_backlight_on,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_delay_100,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_delay_100,
    &message_display_backlight_off,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_delay_100,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_display_backlight_on,
    NULL,
};

static const NotificationSequence alarm_rising = {
    &message_sound_alarm,
    &message_force_display_brightness_setting_1f,
    &message_display_backlight_on,
    &message_note_c5,
    &message_delay_250,
    &message_note_e5,
    &message_delay_250,
    &message_display_backlight_off,
    &message_note_g5,
    &message_delay_250,
    &message_note_c6,
    &message_delay_250,
    &message_sound_off,
    &message_display_backlight_on,
    NULL,
};

static const NotificationSequence* const alarm_sequences[NotificationAlarmSoundCount] = {
    [NotificationAlarmSoundClassic] = &alarm_classic,
    [NotificationAlarmSoundBeeps] = &alarm_beeps,
    [NotificationAlarmSoundRising] = &alarm_rising,
};

static const char* const alarm_sound_names[NotificationAlarmSoundCount] = {
    [NotificationAlarmSoundClassic] = "Classic",
    [NotificationAlarmSoundBeeps] = "Beeps",
    [NotificationAlarmSoundRising] = "Rising",
};

static void notification_alarm_settings_defaults(NotificationAlarmSettings* settings) {
    settings->volume = 1.0f;
    settings->ring_in_stealth = false;
    settings->sound = NotificationAlarmSoundClassic;
}

void notification_alarm_settings_load(NotificationAlarmSettings* settings) {
    furi_check(settings);
    NotificationAlarmSettings tmp;
    if(saved_struct_load(
           ALARM_SETTINGS_PATH,
           &tmp,
           sizeof(tmp),
           ALARM_SETTINGS_MAGIC,
           ALARM_SETTINGS_VERSION)) {
        if(tmp.sound >= NotificationAlarmSoundCount) tmp.sound = NotificationAlarmSoundClassic;
        if(!(tmp.volume >= 0.0f && tmp.volume <= 1.0f)) tmp.volume = 1.0f;
        *settings = tmp;
    } else {
        notification_alarm_settings_defaults(settings);
    }
}

bool notification_alarm_settings_save(const NotificationAlarmSettings* settings) {
    furi_check(settings);
    const bool ok = saved_struct_save(
        ALARM_SETTINGS_PATH,
        settings,
        sizeof(*settings),
        ALARM_SETTINGS_MAGIC,
        ALARM_SETTINGS_VERSION);
    if(!ok) FURI_LOG_E(TAG, "save failed");
    return ok;
}

void notification_alarm_settings_apply(const NotificationAlarmSettings* settings) {
    furi_check(settings);
    furi_hal_speaker_policy_set_alarm(settings->volume, settings->ring_in_stealth);
}

const NotificationSequence* notification_alarm_sequence(uint8_t sound) {
    if(sound >= NotificationAlarmSoundCount) sound = NotificationAlarmSoundClassic;
    return alarm_sequences[sound];
}

const char* notification_alarm_sound_name(uint8_t sound) {
    if(sound >= NotificationAlarmSoundCount) sound = NotificationAlarmSoundClassic;
    return alarm_sound_names[sound];
}
