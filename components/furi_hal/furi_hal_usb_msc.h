#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * USB Mass Storage Class (MSC) — exposes the SD card as a USB-Stick to the
 * host PC. Sits on top of the TinyUSB Composite Device (HID + CDC + MSC)
 * defined in furi_hal_usb_tinyusb_composite.c.
 *
 * The composite descriptor always includes an MSC interface (the descriptor
 * cannot be reconfigured at runtime). When MSC is *not* started, the SCSI
 * callbacks reply "no medium" and the host sees the drive as offline.
 *
 * Concurrency: the caller MUST ensure no firmware code is accessing the SD
 * while MSC is active. Typical flow:
 *   1) storage_sd_unmount() — close all files, unmount FATFS in storage svc
 *   2) furi_hal_sd_release_fatfs() — release FATFS in HAL, keep card alive
 *   3) furi_hal_usb_msc_start()
 *   ... host reads/writes the card ...
 *   4) furi_hal_usb_msc_stop()
 *   5) storage_sd_mount() — re-mount FATFS
 */

/** Activate the MSC layer. SD card must already be initialized.
 * @return true if MSC is now exposing the SD to the host.
 */
bool furi_hal_usb_msc_start(void);

/** Deactivate the MSC layer. Host will see the drive go offline.
 * After this returns, the SD card may be re-mounted by the firmware.
 */
void furi_hal_usb_msc_stop(void);

/** @return true if MSC is currently active. */
bool furi_hal_usb_msc_is_active(void);

/** @return true if the host has sent SCSI Prevent Medium Removal — i.e. the
 * host considers the volume mounted and probably has dirty cache for it.
 * Apps should warn the user to eject from the host before stopping MSC. */
bool furi_hal_usb_msc_is_removal_locked(void);

/** @return true once the host has ejected the medium in this session; the
 * drive then reports "no medium" and it is safe to Disconnect. */
bool furi_hal_usb_msc_is_host_ejected(void);

/** Host traffic counters since the last furi_hal_usb_msc_start(). */
typedef struct {
    uint32_t test_unit_ready;
    uint32_t reads;
    uint32_t read_errors;
    uint32_t writes;
    uint32_t write_errors;
    uint32_t max_read_us;
    uint32_t last_lba;
    int32_t last_sd_error;
} FuriHalUsbMscStats;

/** Copy the current counters into out. */
void furi_hal_usb_msc_get_stats(FuriHalUsbMscStats* out);

#ifdef __cplusplus
}
#endif
