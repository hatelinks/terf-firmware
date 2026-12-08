#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t start;
    uint32_t end;
    int8_t power_limit;
    uint8_t duty_cycle;
} FuriHalRegionBand;

typedef struct {
    char country_code[4];
    uint16_t bands_count;
    FuriHalRegionBand bands[];
} FuriHalRegion;

/** Radio region chosen in Settings > System. Off lifts every band limit. */
typedef enum {
    FuriHalRegionIdOff,
    FuriHalRegionIdCh,
    FuriHalRegionIdEu,
    FuriHalRegionIdUs,
    FuriHalRegionIdJp,
    FuriHalRegionIdCount,
} FuriHalRegionId;

/** Load the stored radio settings. Called once from furi_hal_init(). */
void furi_hal_region_init(void);

FuriHalRegionId furi_hal_region_get_id(void);
void furi_hal_region_set_id(FuriHalRegionId id);
const char* furi_hal_region_id_name(FuriHalRegionId id);

/** ISO country code for the Wi-Fi driver, or NULL when the region is Off. */
const char* furi_hal_region_wifi_country(void);

const FuriHalRegion* furi_hal_region_get(void);
void furi_hal_region_set(FuriHalRegion* region);
bool furi_hal_region_is_provisioned(void);
const char* furi_hal_region_get_name(void);
bool furi_hal_region_is_frequency_allowed(uint32_t frequency);
const FuriHalRegionBand* furi_hal_region_get_band(uint32_t frequency);

/* ---- Wi-Fi and BLE transmit power ----
 *
 * Normal is the default. Max is either chosen in settings or held by an app
 * for as long as it needs it (boost); the status bar shows an icon then.
 */

typedef enum {
    FuriHalRadioWifi,
    FuriHalRadioBle,
} FuriHalRadio;

bool furi_hal_region_tx_max_get(FuriHalRadio radio);
void furi_hal_region_tx_max_set(FuriHalRadio radio, bool max);

/** Apps that need full power hold a boost while they run. */
void furi_hal_region_tx_boost_acquire(void);
void furi_hal_region_tx_boost_release(void);
bool furi_hal_region_tx_boost_active(void);

/** True if the radio should transmit at full power right now. */
bool furi_hal_region_tx_is_max(FuriHalRadio radio);

/** Called (from the caller's thread) whenever the effective power changes. */
typedef void (*FuriHalRegionTxCallback)(void* context);

/** Register a listener; up to four. */
void furi_hal_region_tx_subscribe(FuriHalRegionTxCallback callback, void* context);

#ifdef __cplusplus
}
#endif
