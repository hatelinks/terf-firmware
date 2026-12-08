#pragma once

#include <stdint.h>
#include <stdbool.h>

/* Balanced is 0 so zeroed settings start on the default profile. */
typedef enum {
    PowerProfileBalanced = 0,
    PowerProfileEconomy,
    PowerProfileGames,
    PowerProfileManual,
    PowerProfileCount,
} PowerProfile;

typedef struct {
    uint32_t auto_poweroff_delay_ms;
    uint8_t charge_supress_percent;
    uint8_t profile; /* PowerProfile */
    uint8_t manual_cpu_mhz_div; /* Manual CPU clock / 10 MHz (8, 16, 24) */
} PowerSettings;

/** CPU clock in MHz that a profile runs at. */
uint32_t power_profile_cpu_mhz(const PowerSettings* settings, PowerProfile profile);

/** Short profile name for menus and tiles. */
const char* power_profile_name(PowerProfile profile);

#ifdef __cplusplus
extern "C" {
#endif

void power_settings_load(PowerSettings* settings);
void power_settings_save(const PowerSettings* settings);

#ifdef __cplusplus
}
#endif
