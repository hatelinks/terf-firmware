#include "pn532_link.h"

#include <stddef.h>
#include <string.h>

static bool wait_for_address(const Pn532LinkOps* ops) {
    for(uint32_t i = 0; i < PN532_LINK_PROBE_TRIES; i++) {
        if(ops->probe(ops->ctx)) return true;
        ops->delay_ms(ops->ctx, PN532_LINK_PROBE_STEP_MS);
    }
    return false;
}

bool pn532_link_bring_up(const Pn532LinkOps* ops, Pn532LinkReport* report) {
    Pn532LinkReport local;
    if(!report) report = &local;
    memset(report, 0, sizeof(*report));
    report->result = Pn532LinkNoAck;

    if(!ops || !ops->probe || !ops->get_firmware || !ops->delay_ms) return false;

    for(uint8_t attempt = 0; attempt < PN532_LINK_MAX_ATTEMPTS; attempt++) {
        report->attempts = attempt + 1;

        if(attempt > 0 && ops->bus_recover) {
            ops->bus_recover(ops->ctx);
            report->bus_recovered = true;
        }

        if(ops->rst_set) {
            ops->rst_set(ops->ctx, true);
            ops->delay_ms(ops->ctx, 2);
            ops->rst_set(ops->ctx, false);
            ops->delay_ms(ops->ctx, PN532_LINK_RESET_LOW_MS);
            ops->rst_set(ops->ctx, true);
        }
        /* Later attempts give the chip more time. */
        ops->delay_ms(ops->ctx, PN532_LINK_BOOT_MS * (attempt + 1U));

        if(!wait_for_address(ops)) {
            report->result = Pn532LinkNoAck;
            continue;
        }

        if(ops->get_firmware(ops->ctx, report->fw)) {
            report->result = Pn532LinkOk;
            return true;
        }
        report->result = Pn532LinkNoReply;
    }
    return false;
}

const char* pn532_link_result_text(Pn532LinkResult result) {
    switch(result) {
    case Pn532LinkOk: return "ok";
    case Pn532LinkNoAck: return "no ACK at 0x24 (power, wiring or stuck bus)";
    case Pn532LinkNoReply: return "address ACKed, no firmware reply";
    default: return "unknown";
    }
}
