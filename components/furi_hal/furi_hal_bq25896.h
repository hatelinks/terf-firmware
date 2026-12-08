/**
 * @file furi_hal_bq25896.h
 * BQ25896 charger driver (I2C) — ported from STM32 Flipper firmware
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool furi_hal_bq25896_init(void);
bool furi_hal_bq25896_is_present(void);

/** Stop continuous ADC conversion before deep sleep. init() turns it back on. */
void furi_hal_bq25896_prepare_shutdown(void);

bool furi_hal_bq25896_is_charging(void);
bool furi_hal_bq25896_is_charging_done(void);

void furi_hal_bq25896_enable_charging(void);
void furi_hal_bq25896_disable_charging(void);

uint16_t furi_hal_bq25896_get_vbus_voltage_mv(void);
uint16_t furi_hal_bq25896_get_vbat_voltage_mv(void);
uint16_t furi_hal_bq25896_get_vbat_current_ma(void);
int32_t furi_hal_bq25896_get_temperature_mc(void); /* milli-celsius */

uint16_t furi_hal_bq25896_get_vreg_voltage_mv(void);
void furi_hal_bq25896_set_vreg_voltage_mv(uint16_t vreg_mv);

/** Read consecutive registers starting at reg. Returns false on I2C error. */
bool furi_hal_bq25896_read_regs(uint8_t reg, uint8_t* out, uint8_t count);

void furi_hal_bq25896_enable_otg(void);
void furi_hal_bq25896_disable_otg(void);
bool furi_hal_bq25896_is_otg_enabled(void);

/** Boost (USB power out) current limit, rounded down to a chip step, 500..2150 mA. */
void furi_hal_bq25896_set_boost_limit_ma(uint16_t limit_ma);

/** True if the boost converter reported a fault (overload, short). */
bool furi_hal_bq25896_boost_fault(void);

#ifdef __cplusplus
}
#endif
