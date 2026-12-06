#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Label of the running app partition ("factory" on this firmware). */
const char* fw_reboot_running_partition_label(void);

/** One-shot flag "restart the qFlipper bridge after the next reboot".
 *  Lives in RTC no-init RAM: survives esp_restart(), not a power cycle.
 *  take = read and clear. */
void fw_reboot_set_resume_qflipper(bool set);
bool fw_reboot_take_resume_qflipper(void);

/** Restart after delay_ms from a task with an internal stack.
 *  Safe from any context, including PSRAM-stacked FuriThreads and RPC. */
void fw_reboot_async(uint32_t delay_ms);

/** Restart into the ROM serial download mode (esptool over USB-Serial-JTAG)
 *  after delay_ms. Returns false if the task could not be started. */
bool fw_reboot_to_download_mode_async(uint32_t delay_ms);

#ifdef __cplusplus
}
#endif
