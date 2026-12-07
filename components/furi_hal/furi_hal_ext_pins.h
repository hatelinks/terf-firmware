/**
 * @file furi_hal_ext_pins.h
 * Owner of GPIO43/44, shared by the nRF24 (CE/CSN) and the UART0 log.
 *
 * Default is nRF24: both pins are parked for it at boot and the log stays on
 * USB. In UART-log mode UART0 gets the pins back and the nRF24 is refused.
 * The choice is kept in NVS and applied right away.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Load the saved owner and apply it. Called once from furi_hal_init(). */
void furi_hal_ext_pins_init(void);

/** True while UART0 (log) owns GPIO43/44 and the nRF24 must not be used. */
bool furi_hal_ext_pins_uart_log(void);

/** Switch the owner, apply it now and save it. */
void furi_hal_ext_pins_set_uart_log(bool enable);

#ifdef __cplusplus
}
#endif
