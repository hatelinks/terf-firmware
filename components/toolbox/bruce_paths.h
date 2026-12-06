/**
 * @file bruce_paths.h
 * @brief SD card folders used by Bruce, so its files work here without moving them.
 *
 * Bruce stores .ir and .sub files in the same text format as Flipper, only in
 * different root folders. The apps open these folders next to their own ones.
 */
#pragma once

#include <storage/storage.h>

/** Infrared remotes and signals (.ir). */
#define BRUCE_IR_FOLDER      EXT_PATH("BruceIR")
/** Sub-GHz signals (.sub). */
#define BRUCE_SUBGHZ_FOLDER  EXT_PATH("BruceRF")
/** RFID and NFC dumps. */
#define BRUCE_RFID_FOLDER    EXT_PATH("BruceRFID")
/** JavaScript apps. */
#define BRUCE_SCRIPTS_FOLDER EXT_PATH("BruceScripts")
