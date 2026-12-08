#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <core/common_defines.h>
#include <property.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FuriHalPowerICCharger,
    FuriHalPowerICFuelGauge,
} FuriHalPowerIC;

void furi_hal_power_init(void);
bool furi_hal_power_gauge_is_ok(void);
bool furi_hal_power_is_shutdown_requested(void);

uint16_t furi_hal_power_insomnia_level(void);
void furi_hal_power_insomnia_enter(void);
void furi_hal_power_insomnia_exit(void);
bool furi_hal_power_sleep_available(void);
void furi_hal_power_sleep(void);

uint8_t furi_hal_power_get_pct(void);
uint8_t furi_hal_power_get_bat_health_pct(void);

/** Fix the CPU clock: 80, 160 or 240 MHz. Peripheral clocks do not change.
 * @return true if the clock was applied
 */
bool furi_hal_power_set_cpu_mhz(uint32_t mhz);

/** ESP32-S3 die temperature in C, NAN if the sensor is unavailable. */
float furi_hal_power_get_chip_temperature(void);

/** Gauge extras: charge cycles, minutes to empty / to full (UINT16_MAX when
 * not applicable) and average power in mW (negative while discharging). */
uint32_t furi_hal_power_get_battery_cycles(void);
uint32_t furi_hal_power_get_time_to_empty_min(void);
uint32_t furi_hal_power_get_time_to_full_min(void);
int32_t furi_hal_power_get_avg_power_mw(void);

/** Current CPU clock in MHz. */
uint32_t furi_hal_power_get_cpu_mhz(void);
bool furi_hal_power_is_charging(void);
bool furi_hal_power_is_charging_done(void);

void furi_hal_power_shutdown(void);
void furi_hal_power_off(void);
FURI_NORETURN void furi_hal_power_reset(void);

bool furi_hal_power_enable_otg(void);
void furi_hal_power_disable_otg(void);
bool furi_hal_power_check_otg_fault(void);
void furi_hal_power_check_otg_status(void);
bool furi_hal_power_is_otg_enabled(void);

float furi_hal_power_get_battery_charge_voltage_limit(void);
void furi_hal_power_set_battery_charge_voltage_limit(float voltage);

uint32_t furi_hal_power_get_battery_remaining_capacity(void);

/** Average current drawn during the last deep sleep, in microamps.
 *
 * Measured with the fuel gauge across a real sleep, not estimated: 0 until
 * the device has slept at least ~2 minutes on battery since a cold boot.
 */
uint32_t furi_hal_power_get_sleep_current_ua(void);
uint32_t furi_hal_power_get_battery_full_capacity(void);
uint32_t furi_hal_power_get_battery_design_capacity(void);

float furi_hal_power_get_battery_voltage(FuriHalPowerIC ic);
float furi_hal_power_get_battery_current(FuriHalPowerIC ic);
float furi_hal_power_get_battery_temperature(FuriHalPowerIC ic);
float furi_hal_power_get_usb_voltage(void);

void furi_hal_power_enable_external_3_3v(void);
void furi_hal_power_disable_external_3_3v(void);
void furi_hal_power_suppress_charge_enter(void);
void furi_hal_power_suppress_charge_exit(void);

void furi_hal_power_info_get(PropertyValueCallback callback, char sep, void* context);
void furi_hal_power_debug_get(PropertyValueCallback callback, void* context);

#ifdef __cplusplus
}
#endif
