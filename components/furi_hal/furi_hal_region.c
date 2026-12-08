#include "furi_hal_region.h"

#include <stddef.h>
#include <string.h>

#include <core/common_defines.h>
#include <freertos/FreeRTOS.h>
#include <freertos/atomic.h>
#include <toolbox/saved_struct.h>
#include <nimble_glue.h>

#define RADIO_SETTINGS_PATH    "/int/.radio.settings"
#define RADIO_SETTINGS_MAGIC   0x52
#define RADIO_SETTINGS_VERSION 1

typedef struct {
    uint8_t region;
    uint8_t wifi_tx_max;
    uint8_t ble_tx_max;
} RadioSettings;

static RadioSettings radio_settings = {
    .region = FuriHalRegionIdOff,
    .wifi_tx_max = 0,
    .ble_tx_max = 0,
};
static bool radio_settings_ready = false;
static volatile uint32_t tx_boost_count = 0;

#define TX_LISTENERS_MAX 4
static struct {
    FuriHalRegionTxCallback callback;
    void* context;
} tx_listeners[TX_LISTENERS_MAX];

/* Off: everything the CC1101 tunes to, no limits. */
static const FuriHalRegion region_off = {
    .country_code = "00",
    .bands_count = 1,
    .bands = {{.start = 0, .end = 1000000000, .power_limit = 12, .duty_cycle = 50}},
};

/* Switzerland follows the CEPT SRD plan (ERC Rec 70-03), same as the EU. */
static const FuriHalRegion region_ch = {
    .country_code = "CH",
    .bands_count = 3,
    .bands =
        {
            {.start = 433050000, .end = 434790000, .power_limit = 10, .duty_cycle = 10},
            {.start = 863000000, .end = 868600000, .power_limit = 14, .duty_cycle = 1},
            {.start = 868700000, .end = 869650000, .power_limit = 14, .duty_cycle = 10},
        },
};

static const FuriHalRegion region_eu = {
    .country_code = "EU",
    .bands_count = 3,
    .bands =
        {
            {.start = 433050000, .end = 434790000, .power_limit = 10, .duty_cycle = 10},
            {.start = 863000000, .end = 868600000, .power_limit = 14, .duty_cycle = 1},
            {.start = 868700000, .end = 869650000, .power_limit = 14, .duty_cycle = 10},
        },
};

static const FuriHalRegion region_us = {
    .country_code = "US",
    .bands_count = 3,
    .bands =
        {
            {.start = 304100000, .end = 321950000, .power_limit = 12, .duty_cycle = 50},
            {.start = 433050000, .end = 434790000, .power_limit = 12, .duty_cycle = 50},
            {.start = 915000000, .end = 928000000, .power_limit = 12, .duty_cycle = 50},
        },
};

static const FuriHalRegion region_jp = {
    .country_code = "JP",
    .bands_count = 2,
    .bands =
        {
            {.start = 312000000, .end = 315250000, .power_limit = 10, .duty_cycle = 50},
            {.start = 920500000, .end = 923500000, .power_limit = 10, .duty_cycle = 50},
        },
};

static const FuriHalRegion* const regions[FuriHalRegionIdCount] = {
    [FuriHalRegionIdOff] = &region_off,
    [FuriHalRegionIdCh] = &region_ch,
    [FuriHalRegionIdEu] = &region_eu,
    [FuriHalRegionIdUs] = &region_us,
    [FuriHalRegionIdJp] = &region_jp,
};

static const char* const region_names[FuriHalRegionIdCount] = {
    [FuriHalRegionIdOff] = "Off",
    [FuriHalRegionIdCh] = "CH",
    [FuriHalRegionIdEu] = "EU",
    [FuriHalRegionIdUs] = "US",
    [FuriHalRegionIdJp] = "JP",
};

static void radio_settings_save(void) {
    if(!radio_settings_ready) return;
    saved_struct_save(
        RADIO_SETTINGS_PATH,
        &radio_settings,
        sizeof(radio_settings),
        RADIO_SETTINGS_MAGIC,
        RADIO_SETTINGS_VERSION);
}

static void tx_notify(void) {
    nimble_glue_set_tx_max(furi_hal_region_tx_is_max(FuriHalRadioBle));
    for(size_t i = 0; i < TX_LISTENERS_MAX; i++) {
        if(tx_listeners[i].callback) tx_listeners[i].callback(tx_listeners[i].context);
    }
}

void furi_hal_region_init(void) {
    RadioSettings stored;
    if(saved_struct_load(
           RADIO_SETTINGS_PATH,
           &stored,
           sizeof(stored),
           RADIO_SETTINGS_MAGIC,
           RADIO_SETTINGS_VERSION)) {
        if(stored.region >= FuriHalRegionIdCount) stored.region = FuriHalRegionIdOff;
        stored.wifi_tx_max = stored.wifi_tx_max ? 1 : 0;
        stored.ble_tx_max = stored.ble_tx_max ? 1 : 0;
        radio_settings = stored;
    }
    radio_settings_ready = true;
    nimble_glue_set_tx_max(furi_hal_region_tx_is_max(FuriHalRadioBle));
}

FuriHalRegionId furi_hal_region_get_id(void) {
    return (FuriHalRegionId)radio_settings.region;
}

void furi_hal_region_set_id(FuriHalRegionId id) {
    if(id >= FuriHalRegionIdCount || id == radio_settings.region) return;
    radio_settings.region = (uint8_t)id;
    radio_settings_save();
    tx_notify();
}

const char* furi_hal_region_id_name(FuriHalRegionId id) {
    return id < FuriHalRegionIdCount ? region_names[id] : "";
}

const char* furi_hal_region_wifi_country(void) {
    switch(furi_hal_region_get_id()) {
    case FuriHalRegionIdCh:
        return "CH";
    case FuriHalRegionIdEu:
        return "EU";
    case FuriHalRegionIdUs:
        return "US";
    case FuriHalRegionIdJp:
        return "JP";
    default:
        return NULL;
    }
}

const FuriHalRegion* furi_hal_region_get(void) {
    return regions[furi_hal_region_get_id()];
}

void furi_hal_region_set(FuriHalRegion* region) {
    UNUSED(region);
}

bool furi_hal_region_is_provisioned(void) {
    return true;
}

const char* furi_hal_region_get_name(void) {
    return furi_hal_region_get()->country_code;
}

const FuriHalRegionBand* furi_hal_region_get_band(uint32_t frequency) {
    const FuriHalRegion* region = furi_hal_region_get();
    for(uint16_t i = 0; i < region->bands_count; i++) {
        if(frequency >= region->bands[i].start && frequency <= region->bands[i].end) {
            return &region->bands[i];
        }
    }
    return NULL;
}

bool furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    return furi_hal_region_get_band(frequency) != NULL;
}

bool furi_hal_region_tx_max_get(FuriHalRadio radio) {
    return radio == FuriHalRadioWifi ? radio_settings.wifi_tx_max : radio_settings.ble_tx_max;
}

void furi_hal_region_tx_max_set(FuriHalRadio radio, bool max) {
    uint8_t* field = radio == FuriHalRadioWifi ? &radio_settings.wifi_tx_max :
                                                 &radio_settings.ble_tx_max;
    if(*field == (max ? 1 : 0)) return;
    *field = max ? 1 : 0;
    radio_settings_save();
    tx_notify();
}

void furi_hal_region_tx_boost_acquire(void) {
    if(Atomic_Increment_u32(&tx_boost_count) == 0) tx_notify();
}

void furi_hal_region_tx_boost_release(void) {
    uint32_t count = tx_boost_count;
    while(count) {
        if(Atomic_CompareAndSwap_u32(&tx_boost_count, count - 1, count) ==
           ATOMIC_COMPARE_AND_SWAP_SUCCESS) {
            if(count == 1) tx_notify();
            return;
        }
        count = tx_boost_count;
    }
}

bool furi_hal_region_tx_boost_active(void) {
    return tx_boost_count > 0;
}

bool furi_hal_region_tx_is_max(FuriHalRadio radio) {
    return furi_hal_region_tx_boost_active() || furi_hal_region_tx_max_get(radio);
}

void furi_hal_region_tx_subscribe(FuriHalRegionTxCallback callback, void* context) {
    for(size_t i = 0; i < TX_LISTENERS_MAX; i++) {
        if(!tx_listeners[i].callback) {
            tx_listeners[i].context = context;
            tx_listeners[i].callback = callback;
            return;
        }
    }
}
