#include "furi_hal_ext_pins.h"
#include "furi_hal_gpio.h"
#include "boards/board.h"

#include <driver/uart.h>
#include <esp_log.h>
#include <nvs.h>

static const char* TAG = "ExtPins";

#define EXT_PINS_NVS_NAMESPACE "terf"
#define EXT_PINS_NVS_KEY       "uart_log"

static bool ext_pins_uart_log = false;

static void ext_pins_apply(bool uart_log) {
#if defined(BOARD_PIN_NRF24_CE) && defined(BOARD_PIN_NRF24_CSN)
    if(uart_log) {
        /* UART0 TX/RX back on their default pins. */
        uart_set_pin(UART_NUM_0, BOARD_PIN_NRF24_CE, BOARD_PIN_NRF24_CSN, -1, -1);
    } else {
        /* Same parking as at boot: nRF24 deselected and in standby. */
        static const GpioPin csn = {.port = NULL, .pin = BOARD_PIN_NRF24_CSN};
        static const GpioPin ce = {.port = NULL, .pin = BOARD_PIN_NRF24_CE};
        furi_hal_gpio_init_simple(&csn, GpioModeOutputPushPull);
        furi_hal_gpio_write(&csn, true);
        furi_hal_gpio_init_simple(&ce, GpioModeOutputPushPull);
        furi_hal_gpio_write(&ce, false);
    }
#else
    (void)uart_log;
#endif
}

void furi_hal_ext_pins_init(void) {
    nvs_handle_t nvs;
    uint8_t value = 0;
    if(nvs_open(EXT_PINS_NVS_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        nvs_get_u8(nvs, EXT_PINS_NVS_KEY, &value);
        nvs_close(nvs);
    }
    ext_pins_uart_log = value != 0;
    /* nRF24 parking already ran in furi_hal_init_early(). */
    if(ext_pins_uart_log) ext_pins_apply(true);
    ESP_LOGI(TAG, "GPIO43/44: %s", ext_pins_uart_log ? "UART log" : "nRF24");
}

bool furi_hal_ext_pins_uart_log(void) {
    return ext_pins_uart_log;
}

void furi_hal_ext_pins_set_uart_log(bool enable) {
    if(enable == ext_pins_uart_log) return;
    ext_pins_uart_log = enable;
    ext_pins_apply(enable);

    nvs_handle_t nvs;
    if(nvs_open(EXT_PINS_NVS_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, EXT_PINS_NVS_KEY, enable ? 1 : 0);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    ESP_LOGI(TAG, "GPIO43/44: %s", enable ? "UART log" : "nRF24");
}
