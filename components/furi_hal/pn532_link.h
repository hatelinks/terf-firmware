/**
 * @file pn532_link.h
 * @brief PN532 bring-up sequence: hardware reset, bus recovery, probe, retries.
 *
 * Pure logic with no hardware access: every pin and bus operation goes through
 * Pn532LinkOps, so the sequence runs unchanged on the device and in host tests.
 *
 * The sequence follows the reset and wake-up order used by Adafruit_PN532
 * (BSD-3-Clause) and by the PN532 module in Bruce (AGPL-3.0), written here
 * from scratch for the Furi HAL.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Why bring-up stopped. */
typedef enum {
    Pn532LinkOk = 0,
    Pn532LinkNoAck, /**< Nothing acknowledged the PN532 address: wiring, power or bus lock-up. */
    Pn532LinkNoReply, /**< The address answered but GetFirmwareVersion did not. */
} Pn532LinkResult;

typedef struct {
    void* ctx;
    /** Drive the RST line (true = released/high). May be NULL when RST is not wired. */
    void (*rst_set)(void* ctx, bool level);
    /** True when the PN532 address is acknowledged on the I2C bus. */
    bool (*probe)(void* ctx);
    /** Free a bus held low by a half-finished transfer (clock out pulses, issue STOP). */
    void (*bus_recover)(void* ctx);
    /** GetFirmwareVersion; fills ic, ver, rev, support. */
    bool (*get_firmware)(void* ctx, uint8_t fw[4]);
    void (*delay_ms)(void* ctx, uint32_t ms);
} Pn532LinkOps;

typedef struct {
    Pn532LinkResult result;
    uint8_t attempts; /**< Attempts used, 1-based. */
    uint8_t fw[4]; /**< IC, version, revision, support; valid when result is Pn532LinkOk. */
    bool bus_recovered; /**< The bus had to be freed at least once. */
} Pn532LinkReport;

#define PN532_LINK_MAX_ATTEMPTS 4U

/** RST held low for this long; the datasheet minimum is far lower. */
#define PN532_LINK_RESET_LOW_MS 20U
/** Time after RST release before the first I2C access (boot of the PN532 core). */
#define PN532_LINK_BOOT_MS 60U
/** Pause between address probes while the chip wakes up. */
#define PN532_LINK_PROBE_STEP_MS 10U
#define PN532_LINK_PROBE_TRIES 5U

/**
 * Bring the PN532 to a state where it answers GetFirmwareVersion.
 *
 * Each attempt pulses RST, waits for the chip to boot, waits for the address to
 * be acknowledged and asks for the firmware version. Attempts after the first
 * also free the bus and wait longer. The report says how far it got, so the
 * caller can log a useful reason instead of a bare "not found".
 */
bool pn532_link_bring_up(const Pn532LinkOps* ops, Pn532LinkReport* report);

/** Short stable text for logs and the diagnostic screen. */
const char* pn532_link_result_text(Pn532LinkResult result);

#ifdef __cplusplus
}
#endif
