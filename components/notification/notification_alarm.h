/**
 * @file notification_alarm.h
 * Alarm sound settings. The alarm has its own volume and sound, separate
 * from the system volume, and only the alarm and its settings change them.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "notification.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NotificationAlarmSoundClassic,
    NotificationAlarmSoundBeeps,
    NotificationAlarmSoundRising,
    NotificationAlarmSoundCount,
} NotificationAlarmSound;

typedef struct {
    float volume; /* 0.0-1.0, independent of the system volume */
    bool ring_in_stealth; /* ring even when Stealth is on */
    uint8_t sound; /* NotificationAlarmSound */
} NotificationAlarmSettings;

/** Load the alarm settings, or defaults if none are stored. */
void notification_alarm_settings_load(NotificationAlarmSettings* settings);

/** Store the alarm settings. */
bool notification_alarm_settings_save(const NotificationAlarmSettings* settings);

/** Hand the alarm volume and Stealth choice to the speaker policy. */
void notification_alarm_settings_apply(const NotificationAlarmSettings* settings);

/** One ring of the chosen alarm sound. */
const NotificationSequence* notification_alarm_sequence(uint8_t sound);

/** Display name of an alarm sound. */
const char* notification_alarm_sound_name(uint8_t sound);

#ifdef __cplusplus
}
#endif
