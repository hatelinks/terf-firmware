#include "power_settings.h"
#include "power_settings_filename.h"

#include <saved_struct.h>
#include <storage/storage.h>

#include <stddef.h>

#define TAG "PowerSettings"

#define POWER_SETTINGS_VER_1 (1)
#define POWER_SETTINGS_VER_2 (2)
#define POWER_SETTINGS_VER   (3)

#define POWER_SETTINGS_PATH     INT_PATH(POWER_SETTINGS_FILE_NAME)
#define POWER_SETTINGS_MAGIC_V1 (0x19)
#define POWER_SETTINGS_MAGIC    (0x21)

typedef struct {
    uint32_t auto_poweroff_delay_ms;
} PowerSettingsPrevious;

/* v2 is the v3 layout without the profile fields, so it loads into the
 * start of PowerSettings. */
#define POWER_SETTINGS_V2_SIZE (offsetof(PowerSettings, profile))

uint32_t power_profile_cpu_mhz(const PowerSettings* settings, PowerProfile profile) {
    switch(profile) {
    case PowerProfileEconomy:
        return 80;
    case PowerProfileGames:
        return 240;
    case PowerProfileManual: {
        const uint32_t mhz = settings ? settings->manual_cpu_mhz_div * 10u : 0;
        return (mhz == 80 || mhz == 240) ? mhz : 160;
    }
    default:
        return 160;
    }
}

const char* power_profile_name(PowerProfile profile) {
    switch(profile) {
    case PowerProfileEconomy:
        return "Economy";
    case PowerProfileGames:
        return "Games";
    case PowerProfileManual:
        return "Manual";
    default:
        return "Balanced";
    }
}

static void power_settings_profile_defaults(PowerSettings* settings) {
    settings->profile = PowerProfileBalanced;
    settings->manual_cpu_mhz_div = 16;
}

void power_settings_load(PowerSettings* settings) {
    furi_assert(settings);

    bool success = false;

    do {
        uint8_t version;
        if(!saved_struct_get_metadata(POWER_SETTINGS_PATH, NULL, &version, NULL)) break;

        if(version == POWER_SETTINGS_VER) {
            success = saved_struct_load(
                POWER_SETTINGS_PATH,
                settings,
                sizeof(PowerSettings),
                POWER_SETTINGS_MAGIC,
                POWER_SETTINGS_VER);

            if(success && settings->profile >= PowerProfileCount) {
                power_settings_profile_defaults(settings);
            }
        } else if(version == POWER_SETTINGS_VER_2) {
            power_settings_profile_defaults(settings);
            success = saved_struct_load(
                POWER_SETTINGS_PATH,
                settings,
                POWER_SETTINGS_V2_SIZE,
                POWER_SETTINGS_MAGIC,
                POWER_SETTINGS_VER_2);
        } else if(version == POWER_SETTINGS_VER_1) {
            PowerSettingsPrevious* settings_previous = malloc(sizeof(PowerSettingsPrevious));

            success = saved_struct_load(
                POWER_SETTINGS_PATH,
                settings_previous,
                sizeof(PowerSettingsPrevious),
                POWER_SETTINGS_MAGIC_V1,
                POWER_SETTINGS_VER_1);
            // new settings initialization
            if(success) {
                settings->auto_poweroff_delay_ms = settings_previous->auto_poweroff_delay_ms;
                settings->charge_supress_percent = 0;
                power_settings_profile_defaults(settings);
            }

            free(settings_previous);
        }

    } while(false);

    if(!success) {
        FURI_LOG_W(TAG, "Failed to load file, using defaults");
        memset(settings, 0, sizeof(PowerSettings));
        power_settings_profile_defaults(settings);
        power_settings_save(settings);
    }
}

void power_settings_save(const PowerSettings* settings) {
    furi_assert(settings);

    const bool success = saved_struct_save(
        POWER_SETTINGS_PATH,
        settings,
        sizeof(PowerSettings),
        POWER_SETTINGS_MAGIC,
        POWER_SETTINGS_VER);

    if(!success) {
        FURI_LOG_E(TAG, "Failed to save file");
    }
}
