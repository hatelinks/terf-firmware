/**
 * @file desktop_cc_tiles.h
 * Control Center tiles: which ones the T-Embed list shows, and in what order.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CcBluetooth,
    CcWifi,
    CcDarkMode,
    CcWake,
    CcPcLink,
    CcLock,
    CcSettings,
    CcUsbStorage,
    CcWebFs,
    CcMesh,
    CcBattery,
    CcBrightness,
    CcVolume,
    CcFastSpi,
    CcStealth,
    CcLedRing,
    CcFlashlight,
    CcAirplane,
    CcProfile,
    CcIdCount,
} CcId;

/** Position per tile: 0 = hidden, 1..CcIdCount = place in the list. */
typedef struct {
    uint8_t position[CcIdCount];
} DesktopCcTiles;

/** Load the stored layout, or the default one. */
void desktop_cc_tiles_load(DesktopCcTiles* tiles);

/** Store the layout. */
void desktop_cc_tiles_save(const DesktopCcTiles* tiles);

/** Fill the default layout. */
void desktop_cc_tiles_default(DesktopCcTiles* tiles);

/** Tile name as shown in settings and in the Control Center. */
const char* desktop_cc_tile_name(CcId id);

#ifdef __cplusplus
}
#endif
