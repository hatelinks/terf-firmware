#include "desktop_cc_tiles.h"

#include <furi.h>
#include <string.h>
#include <saved_struct.h>
#include <storage/storage.h>

#define CC_TILES_PATH    INT_PATH(".cc_tiles.settings")
#define CC_TILES_MAGIC   0x43
#define CC_TILES_VERSION 1

static const char* const cc_tile_names[CcIdCount] = {
    [CcBluetooth] = "Bluetooth",
    [CcWifi] = "WiFi",
    [CcDarkMode] = "Dark mode",
    [CcWake] = "Wake",
    [CcPcLink] = "PC Link",
    [CcLock] = "Lock",
    [CcSettings] = "Settings",
    [CcUsbStorage] = "USB storage",
    [CcWebFs] = "Web files",
    [CcMesh] = "Mesh clients",
    [CcBattery] = "Battery",
    [CcBrightness] = "Brightness",
    [CcVolume] = "Volume",
    [CcFastSpi] = "Display 80 MHz",
    [CcStealth] = "Sound",
    [CcLedRing] = "LED ring",
    [CcFlashlight] = "Flashlight",
    [CcAirplane] = "Radio off",
};

/* Default order: the previous fixed list, then the new tiles. */
static const CcId cc_tiles_default_order[] = {
    CcBrightness,
    CcVolume,
    CcStealth,
    CcPcLink,
    CcUsbStorage,
    CcBluetooth,
    CcWifi,
    CcAirplane,
    CcLedRing,
    CcWebFs,
    CcMesh,
    CcWake,
    CcFastSpi,
};

void desktop_cc_tiles_default(DesktopCcTiles* tiles) {
    furi_check(tiles);
    memset(tiles, 0, sizeof(*tiles));
    for(size_t i = 0; i < COUNT_OF(cc_tiles_default_order); i++) {
        tiles->position[cc_tiles_default_order[i]] = (uint8_t)(i + 1);
    }
}

void desktop_cc_tiles_load(DesktopCcTiles* tiles) {
    furi_check(tiles);
    if(!saved_struct_load(CC_TILES_PATH, tiles, sizeof(*tiles), CC_TILES_MAGIC, CC_TILES_VERSION)) {
        desktop_cc_tiles_default(tiles);
        return;
    }
    for(size_t i = 0; i < CcIdCount; i++) {
        if(tiles->position[i] > CcIdCount) tiles->position[i] = 0;
    }
}

void desktop_cc_tiles_save(const DesktopCcTiles* tiles) {
    furi_check(tiles);
    saved_struct_save(CC_TILES_PATH, tiles, sizeof(*tiles), CC_TILES_MAGIC, CC_TILES_VERSION);
}

const char* desktop_cc_tile_name(CcId id) {
    return id < CcIdCount ? cc_tile_names[id] : "";
}
