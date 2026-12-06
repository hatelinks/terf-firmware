#include "fw_reboot.h"

#include <furi.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <soc/soc.h>
#include <soc/rtc_cntl_reg.h>

#define TAG "FwReboot"

/* RTC no-init RAM is random after power-on, so a magic value is used
 * instead of a bool. */
#define FW_REBOOT_RESUME_QFLIPPER_MAGIC 0x51464C50u /* 'QFLP' */
static RTC_NOINIT_ATTR uint32_t s_resume_qflipper;

const char* fw_reboot_running_partition_label(void) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    return running ? running->label : "?";
}

void fw_reboot_set_resume_qflipper(bool set) {
    s_resume_qflipper = set ? FW_REBOOT_RESUME_QFLIPPER_MAGIC : 0;
}

bool fw_reboot_take_resume_qflipper(void) {
    bool set = (s_resume_qflipper == FW_REBOOT_RESUME_QFLIPPER_MAGIC);
    s_resume_qflipper = 0;
    return set;
}

static void fw_reboot_task(void* arg) {
    uint32_t delay_ms = (uint32_t)(uintptr_t)arg;
    if(delay_ms) vTaskDelay(pdMS_TO_TICKS(delay_ms));
    FURI_LOG_I(TAG, "rebooting");
    esp_restart();
}

static void fw_reboot_download_mode_task(void* arg) {
    uint32_t delay_ms = (uint32_t)(uintptr_t)arg;
    if(delay_ms) vTaskDelay(pdMS_TO_TICKS(delay_ms));
    FURI_LOG_I(TAG, "rebooting into ROM download mode");
    /* The ROM reads (and clears) this bit on the next boot and stays in the
     * serial bootloader, reachable by esptool over USB-Serial-JTAG. */
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}

bool fw_reboot_to_download_mode_async(uint32_t delay_ms) {
    if(xTaskCreate(
           fw_reboot_download_mode_task,
           "FwDlMode",
           3072,
           (void*)(uintptr_t)delay_ms,
           5,
           NULL) != pdPASS) {
        FURI_LOG_E(TAG, "download-mode task spawn failed");
        return false;
    }
    return true;
}

void fw_reboot_async(uint32_t delay_ms) {
    /* esp_restart() runs with the cache disabled and must not run on a PSRAM
     * stack (FuriThread), hence a dedicated task with an internal stack. */
    if(xTaskCreate(fw_reboot_task, "FwReboot", 3072, (void*)(uintptr_t)delay_ms, 5, NULL) !=
       pdPASS) {
        FURI_LOG_E(TAG, "reboot task spawn failed, restarting inline");
        esp_restart();
    }
}
