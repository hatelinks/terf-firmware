#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pn532_link.h"

typedef struct {
    bool rst_level;
    int rst_pulses; /* falling edges on RST */
    int probe_calls;
    int recover_calls;
    int fw_calls;
    uint32_t elapsed_ms;
    /* Behaviour knobs. */
    int ack_after_resets; /* probe succeeds once this many resets happened; -1 never */
    int reply_after_resets; /* firmware answers once this many resets happened; -1 never */
    int ack_after_recovers; /* alternative: bus stuck until recovered this many times */
} Sim;

static void sim_rst(void* c, bool level) {
    Sim* s = c;
    if(s->rst_level && !level) s->rst_pulses++;
    s->rst_level = level;
}
static bool sim_probe(void* c) {
    Sim* s = c;
    s->probe_calls++;
    if(s->ack_after_recovers >= 0) return s->recover_calls >= s->ack_after_recovers;
    return s->ack_after_resets >= 0 && s->rst_pulses >= s->ack_after_resets;
}
static void sim_recover(void* c) {
    ((Sim*)c)->recover_calls++;
}
static bool sim_fw(void* c, uint8_t fw[4]) {
    Sim* s = c;
    s->fw_calls++;
    if(s->reply_after_resets < 0 || s->rst_pulses < s->reply_after_resets) return false;
    fw[0] = 0x32;
    fw[1] = 1;
    fw[2] = 6;
    fw[3] = 7;
    return true;
}
static void sim_delay(void* c, uint32_t ms) {
    ((Sim*)c)->elapsed_ms += ms;
}

static Pn532LinkOps ops_for(Sim* s) {
    Pn532LinkOps o = {s, sim_rst, sim_probe, sim_recover, sim_fw, sim_delay};
    return o;
}

static Sim fresh(void) {
    Sim s;
    memset(&s, 0, sizeof(s));
    s.rst_level = true;
    s.ack_after_resets = 1;
    s.reply_after_resets = 1;
    s.ack_after_recovers = -1;
    return s;
}

int main(void) {
    Pn532LinkReport r;

    /* Healthy chip: one attempt, one reset pulse, firmware reported. */
    Sim s = fresh();
    Pn532LinkOps o = ops_for(&s);
    assert(pn532_link_bring_up(&o, &r));
    assert(r.result == Pn532LinkOk && r.attempts == 1 && !r.bus_recovered);
    assert(s.rst_pulses == 1 && s.recover_calls == 0);
    assert(r.fw[0] == 0x32 && r.fw[1] == 1 && r.fw[2] == 6);

    /* Chip left in a bad state: ignores the first reset, answers after the second. */
    s = fresh();
    s.ack_after_resets = 2;
    s.reply_after_resets = 2;
    o = ops_for(&s);
    assert(pn532_link_bring_up(&o, &r));
    assert(r.attempts == 2 && r.bus_recovered && s.recover_calls == 1);

    /* Bus held low: only freeing it helps. */
    s = fresh();
    s.ack_after_recovers = 1;
    o = ops_for(&s);
    assert(pn532_link_bring_up(&o, &r));
    assert(r.result == Pn532LinkOk && r.bus_recovered);

    /* Nothing on the bus: gives up with NoAck after the attempt limit. */
    s = fresh();
    s.ack_after_resets = -1;
    o = ops_for(&s);
    assert(!pn532_link_bring_up(&o, &r));
    assert(r.result == Pn532LinkNoAck && r.attempts == PN532_LINK_MAX_ATTEMPTS);
    assert(s.fw_calls == 0);

    /* Address answers but the chip never replies. */
    s = fresh();
    s.reply_after_resets = -1;
    o = ops_for(&s);
    assert(!pn532_link_bring_up(&o, &r));
    assert(r.result == Pn532LinkNoReply && s.fw_calls == PN532_LINK_MAX_ATTEMPTS);

    /* RST not wired: still works, no pulses. */
    s = fresh();
    s.ack_after_resets = 0;
    s.reply_after_resets = 0;
    o = ops_for(&s);
    o.rst_set = NULL;
    assert(pn532_link_bring_up(&o, &r));
    assert(s.rst_pulses == 0);

    /* Total wait stays bounded so boot is not held up for long. */
    s = fresh();
    s.ack_after_resets = -1;
    o = ops_for(&s);
    pn532_link_bring_up(&o, &r);
    assert(s.elapsed_ms < 2500);

    /* Bad arguments are rejected. */
    assert(!pn532_link_bring_up(NULL, &r));
    assert(strlen(pn532_link_result_text(Pn532LinkNoAck)) > 0);

    puts("pn532_link tests passed");
    return 0;
}
