/*
 * Host tests for the T-Embed gesture state machine
 * (targets/lilygo_t_embed_cc1101/tembed_gestures.c).
 *
 * Build and run:  tests/host/run_tembed_gestures_test.sh
 *
 * The simulator drives the core the way target_input.c does: quarter-steps
 * from the encoder interrupt are fed in time order, and the keys are sampled
 * every 4 ms (INPUT_POLL_MS). Mechanical bounce on the keys and contact wobble
 * from pushing the shaft are injected to mimic real hardware.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tembed_gestures.h"

#define POLL_MS 4U
#define MAX_EV  20000

typedef enum {
    EvKey,
    EvAction,
    EvHint,
} EvKind;

typedef struct {
    EvKind kind;
    int a;
    int b;
    uint32_t arg;
    uint32_t t;
} Ev;

static Ev evs[MAX_EV];
static int ev_count;
static uint32_t sim_now;

static void on_key(void* ctx, TgKey k, TgType t) {
    (void)ctx;
    assert(ev_count < MAX_EV);
    evs[ev_count++] = (Ev){EvKey, k, t, 0, sim_now};
}
static void on_action(void* ctx, TgAction a) {
    (void)ctx;
    assert(ev_count < MAX_EV);
    evs[ev_count++] = (Ev){EvAction, a, 0, 0, sim_now};
}
static void on_hint(void* ctx, TgHint h, uint32_t arg) {
    (void)ctx;
    assert(ev_count < MAX_EV);
    evs[ev_count++] = (Ev){EvHint, h, 0, arg, sim_now};
}

/* ---- simulator ----------------------------------------------------------- */

static TgState st;
static bool back_level;
static bool ok_level;

static void sim_reset_cfg(const TgConfig* cfg) {
    TgCallbacks cb = {on_key, on_action, on_hint, NULL};
    ev_count = 0;
    sim_now = 1000;
    back_level = false;
    ok_level = false;
    tg_init(&st, cfg, &cb, sim_now);
}

static void sim_reset(void) {
    sim_reset_cfg(NULL);
}

static void sim_reset_with_lock(void) {
    TgConfig cfg;
    tg_config_default(&cfg);
    cfg.triple_tap_lock = true;
    sim_reset_cfg(&cfg);
}

/* Advance time in poll-sized steps, sampling keys at each poll. */
static void run_ms(uint32_t ms) {
    while(ms) {
        uint32_t step = ms < POLL_MS ? ms : POLL_MS;
        ms -= step;
        sim_now += step;
        tg_poll(&st, sim_now, back_level, ok_level);
    }
}

/* A level change with optional contact bounce (sub-poll toggles that the
 * sampler may or may not see). */
static void set_key(bool* level, bool pressed, int bounces) {
    for(int i = 0; i < bounces; i++) {
        *level = !pressed;
        tg_poll(&st, sim_now, back_level, ok_level);
        sim_now += 1;
        *level = pressed;
        tg_poll(&st, sim_now, back_level, ok_level);
        sim_now += 1;
    }
    *level = pressed;
}

/* One full detent: steps_per_detent quarter-steps, 2 ms apart. */
static void detent(bool cw) {
    for(int i = 0; i < 2; i++) {
        tg_encoder_step(&st, cw ? 1 : -1, sim_now);
        sim_now += 2;
        tg_poll(&st, sim_now, back_level, ok_level);
    }
}

/* ---- event queries ------------------------------------------------------- */

static int count_key(TgKey k, TgType t) {
    int n = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvKey && evs[i].a == (int)k && evs[i].b == (int)t) n++;
    return n;
}
static int count_key_any(TgKey k) {
    int n = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvKey && evs[i].a == (int)k) n++;
    return n;
}
static int count_action(TgAction a) {
    int n = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvAction && evs[i].a == (int)a) n++;
    return n;
}
static int count_hint(TgHint h) {
    int n = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvHint && evs[i].a == (int)h) n++;
    return n;
}
static int first_action_index(TgAction a) {
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvAction && evs[i].a == (int)a) return i;
    return -1;
}

/* Every Press must be closed by exactly one Release of the same key, and
 * Short/Long/Repeat may only appear between them. This is what the GUI's
 * "complementary input" check relies on. */
static void assert_balanced(void) {
    int held[6] = {0};
    for(int i = 0; i < ev_count; i++) {
        if(evs[i].kind != EvKey) continue;
        int k = evs[i].a;
        switch(evs[i].b) {
        case TgTypePress:
            assert(!held[k]);
            held[k] = 1;
            break;
        case TgTypeRelease:
            assert(held[k]);
            held[k] = 0;
            break;
        default:
            assert(held[k]);
            break;
        }
    }
    for(int k = 0; k < 6; k++) assert(!held[k]);
}

#define TEST(name) static void name(void)
#define RUN(name)                   \
    do {                            \
        sim_reset();                \
        name();                     \
        printf("  ok  %s\n", #name); \
    } while(0)

/* ---- wheel --------------------------------------------------------------- */

TEST(wheel_click_is_ok_on_release) {
    set_key(&ok_level, true, 2);
    run_ms(80);
    assert(count_key_any(TgKeyOk) == 0); /* nothing before release */
    set_key(&ok_level, false, 2);
    run_ms(20);
    assert(count_key(TgKeyOk, TgTypeShort) == 1);
    assert_balanced();
}

/* Acceptance criterion of the input stream: 200 clicks in a row, none lost,
 * no stray Left/Right. Random human timing, contact bounce on the switch, and
 * shaft wobble (quarter-steps, sometimes a full false detent) while pressing. */
TEST(wheel_200_clicks_no_miss_no_left_right) {
    srand(12345);
    for(int i = 0; i < 200; i++) {
        run_ms(300 + rand() % 300); /* pause between clicks */
        set_key(&ok_level, true, rand() % 4);
        /* shaft wobble during the first ~50 ms of the press */
        int wobble = rand() % 4;
        for(int w = 0; w < wobble; w++) {
            run_ms(5 + rand() % 10);
            int8_t d = (rand() & 1) ? 1 : -1;
            tg_encoder_step(&st, d, sim_now);
            if(rand() % 3 == 0) tg_encoder_step(&st, d, sim_now); /* false detent */
            else tg_encoder_step(&st, (int8_t)-d, sim_now);
        }
        run_ms(40 + rand() % 120); /* hold 40-160 ms + wobble time */
        set_key(&ok_level, false, rand() % 4);
        run_ms(20);
    }
    assert(count_key(TgKeyOk, TgTypeShort) == 200);
    assert(count_key_any(TgKeyLeft) == 0);
    assert(count_key_any(TgKeyRight) == 0);
    assert(count_key(TgKeyOk, TgTypeLong) == 0);
    assert_balanced();
}

TEST(wheel_turn_scrolls) {
    for(int i = 0; i < 3; i++) {
        detent(true);
        run_ms(120);
    }
    for(int i = 0; i < 2; i++) {
        detent(false);
        run_ms(120);
    }
    assert(count_key(TgKeyDown, TgTypeShort) == 3);
    assert(count_key(TgKeyUp, TgTypeShort) == 2);
    assert_balanced();
}

TEST(half_detent_decays) {
    tg_encoder_step(&st, 1, sim_now); /* half a detent */
    run_ms(300); /* idle longer than the decay */
    tg_encoder_step(&st, 1, sim_now); /* lone wobble must not complete it */
    run_ms(10);
    assert(count_key_any(TgKeyDown) == 0);
}

TEST(rotation_guard_swallows_nudge_but_not_click) {
    detent(true);
    run_ms(40);
    set_key(&ok_level, true, 1); /* nudge inside the turn */
    run_ms(60);
    set_key(&ok_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyOk, TgTypeShort) == 0);

    run_ms(300);
    set_key(&ok_level, true, 1); /* deliberate click later */
    run_ms(60);
    set_key(&ok_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyOk, TgTypeShort) == 1);
    assert_balanced();
}

TEST(wheel_long_press_while_held) {
    set_key(&ok_level, true, 1);
    run_ms(520);
    assert(count_key(TgKeyOk, TgTypeLong) == 1);
    run_ms(300);
    set_key(&ok_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyOk, TgTypeShort) == 0);
    assert(count_key(TgKeyOk, TgTypeRelease) == 1);
    assert_balanced();
}

TEST(wheel_hold_turn_is_left_right_modifier) {
    set_key(&ok_level, true, 1);
    run_ms(200);
    detent(true);
    run_ms(50);
    detent(false);
    run_ms(400); /* no Ok Long after a modifier turn */
    set_key(&ok_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyRight, TgTypeShort) == 1);
    assert(count_key(TgKeyLeft, TgTypeShort) == 1);
    assert(count_key(TgKeyOk, TgTypePress) == 1);
    assert(count_key(TgKeyOk, TgTypeShort) == 0);
    assert(count_key(TgKeyOk, TgTypeLong) == 0);
    assert_balanced();
}

TEST(scroll_acceleration_default_on) {
    for(int i = 0; i < 30; i++) {
        detent(true);
        run_ms(16);
    }
    assert(count_key(TgKeyDown, TgTypeShort) > 30);
    assert_balanced();
}

TEST(scroll_acceleration_off) {
    tg_set_accel(&st, false);
    for(int i = 0; i < 30; i++) {
        detent(true);
        run_ms(16);
    }
    assert(count_key(TgKeyDown, TgTypeShort) == 30);
}

TEST(slow_scroll_is_not_accelerated) {
    for(int i = 0; i < 30; i++) {
        detent(true);
        run_ms(120);
    }
    assert(count_key(TgKeyDown, TgTypeShort) == 30);
}

/* ---- back ---------------------------------------------------------------- */

TEST(back_click_on_release_without_delay) {
    set_key(&back_level, true, 3);
    run_ms(100);
    assert(count_key_any(TgKeyBack) == 0);
    set_key(&back_level, false, 3);
    run_ms(POLL_MS * 3); /* debounce only, no double-click wait */
    assert(count_key(TgKeyBack, TgTypeShort) == 1);
    assert_balanced();
}

TEST(back_long_is_sent_on_release) {
    set_key(&back_level, true, 1);
    run_ms(900);
    assert(count_key_any(TgKeyBack) == 0); /* release rule: nothing yet */
    assert(count_hint(TgHintBackHeld) == 1); /* hint at 0.5 s */
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyBack, TgTypeLong) == 1);
    assert(count_key(TgKeyBack, TgTypeShort) == 0);
    assert(count_key(TgKeyBack, TgTypeRepeat) == 0);
    assert(evs[ev_count - 1].kind == EvHint || count_hint(TgHintNone) >= 1);
    assert_balanced();
}

TEST(back_hold_turn_is_left_right_only) {
    set_key(&back_level, true, 1);
    run_ms(150);
    detent(true);
    run_ms(60);
    detent(true);
    run_ms(60);
    detent(false);
    run_ms(800); /* well past 0.5 s and the power-off hint time */
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyRight, TgTypeShort) == 2);
    assert(count_key(TgKeyLeft, TgTypeShort) == 1);
    assert(count_key_any(TgKeyBack) == 0);
    assert(count_key_any(TgKeyUp) == 0 && count_key_any(TgKeyDown) == 0);
    assert(count_action(TgActionPowerOff) == 0);
    assert_balanced();
}

TEST(back_hold_turn_after_long_hint_still_left_right) {
    set_key(&back_level, true, 1);
    run_ms(700); /* "release = long back" hint is up */
    detent(false);
    run_ms(100);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyLeft, TgTypeShort) == 1);
    assert(count_key_any(TgKeyBack) == 0);
}

TEST(scroll_tail_at_back_press_is_not_left_right) {
    detent(true);
    set_key(&back_level, true, 0);
    run_ms(8); /* back now stable */
    detent(true); /* lands within the grace: still a scroll */
    run_ms(60);
    set_key(&back_level, false, 0);
    run_ms(20);
    assert(count_key_any(TgKeyLeft) == 0 && count_key_any(TgKeyRight) == 0);
    assert(count_key(TgKeyDown, TgTypeShort) == 2);
    assert(count_key(TgKeyBack, TgTypeShort) == 1);
}

TEST(back_5s_powers_off_with_countdown) {
    set_key(&back_level, true, 1);
    run_ms(1400);
    assert(count_hint(TgHintPowerOff) == 0);
    run_ms(200);
    assert(count_hint(TgHintPowerOff) >= 1);
    run_ms(3500);
    assert(count_action(TgActionPowerOff) == 1);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key_any(TgKeyBack) == 0);
    assert(count_action(TgActionPowerOff) == 1);
    /* countdown hint values only go down */
    uint32_t last = 0xFFFFFFFF;
    for(int i = 0; i < ev_count; i++) {
        if(evs[i].kind == EvHint && evs[i].a == TgHintPowerOff) {
            assert(evs[i].arg <= last);
            last = evs[i].arg;
        }
    }
}

TEST(back_release_cancels_poweroff) {
    set_key(&back_level, true, 1);
    run_ms(3000);
    set_key(&back_level, false, 1);
    run_ms(4000);
    assert(count_action(TgActionPowerOff) == 0);
    assert(count_key(TgKeyBack, TgTypeLong) == 1); /* 0.5-5 s = long back */
}

TEST(turn_cancels_poweroff) {
    set_key(&back_level, true, 1);
    run_ms(2500);
    detent(true);
    run_ms(4000);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_action(TgActionPowerOff) == 0);
    assert(count_key(TgKeyRight, TgTypeShort) == 1);
    assert(count_key_any(TgKeyBack) == 0);
}

static void back_tap(uint32_t hold_ms) {
    set_key(&back_level, true, 1);
    run_ms(hold_ms);
    set_key(&back_level, false, 1);
}

TEST(double_back_goes_home_without_delay) {
    back_tap(60);
    run_ms(100);
    assert(count_key(TgKeyBack, TgTypeShort) == 1); /* first one already fired */
    back_tap(60);
    run_ms(12);
    assert(count_action(TgActionHome) == 1);
    assert(count_key(TgKeyBack, TgTypeShort) == 1); /* second did not send Back */
    assert_balanced();
}

TEST(slow_double_back_is_two_backs) {
    back_tap(60);
    run_ms(400);
    back_tap(60);
    run_ms(20);
    assert(count_key(TgKeyBack, TgTypeShort) == 2);
    assert(count_action(TgActionHome) == 0);
}

TEST(triple_back_is_home_without_lock) {
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(20);
    assert(count_action(TgActionLock) == 0);
    assert(count_action(TgActionHome) == 1);
    assert(!tg_is_locked(&st));
    run_ms(600);
    detent(true);
    run_ms(20);
    assert(count_key(TgKeyDown, TgTypeShort) == 1);
}

TEST(triple_back_locks_and_unlocks) {
    sim_reset_with_lock();
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(20);
    assert(count_action(TgActionLock) == 1);
    assert(tg_is_locked(&st));

    int keys_before = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvKey) keys_before++;

    /* while locked: wheel, clicks, single back and long back do nothing */
    run_ms(600);
    detent(true);
    run_ms(200);
    set_key(&ok_level, true, 1);
    run_ms(80);
    set_key(&ok_level, false, 1);
    run_ms(600);
    back_tap(60);
    run_ms(600);
    back_tap(900);
    run_ms(600);
    int keys_after = 0;
    for(int i = 0; i < ev_count; i++)
        if(evs[i].kind == EvKey) keys_after++;
    assert(keys_after == keys_before);
    assert(count_action(TgActionLockedNotice) >= 3);

    /* same gesture unlocks */
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(20);
    assert(count_action(TgActionUnlock) == 1);
    assert(!tg_is_locked(&st));

    run_ms(600);
    detent(true);
    run_ms(20);
    assert(count_key(TgKeyDown, TgTypeShort) == 1);
    assert_balanced();
}

TEST(locked_still_allows_poweroff) {
    sim_reset_with_lock();
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(70);
    back_tap(50);
    run_ms(600);
    set_key(&back_level, true, 1);
    run_ms(5100);
    assert(count_action(TgActionPowerOff) == 1);
}

TEST(back_plus_wheel_click_is_screenshot) {
    set_key(&back_level, true, 1);
    run_ms(120);
    set_key(&ok_level, true, 2);
    run_ms(90);
    set_key(&ok_level, false, 2);
    run_ms(30);
    assert(count_action(TgActionScreenshot) == 1);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key_any(TgKeyOk) == 0);
    assert(count_key_any(TgKeyBack) == 0);
    assert(count_action(TgActionScreenshot) == 1);
    assert(count_hint(TgHintChord) >= 1);
}

TEST(screenshot_chord_survives_long_hold) {
    set_key(&back_level, true, 1);
    run_ms(100);
    set_key(&ok_level, true, 1);
    run_ms(900); /* wheel held past long-press time: no Ok Long in a chord */
    set_key(&ok_level, false, 1);
    run_ms(30);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_action(TgActionScreenshot) == 1);
    assert(count_key_any(TgKeyOk) == 0);
    assert(count_key_any(TgKeyBack) == 0);
}

TEST(back_release_before_wheel_still_screenshot) {
    set_key(&back_level, true, 1);
    run_ms(100);
    set_key(&ok_level, true, 1);
    run_ms(60);
    set_key(&back_level, false, 1);
    run_ms(40);
    set_key(&ok_level, false, 1);
    run_ms(20);
    assert(count_action(TgActionScreenshot) == 1);
    assert(count_key_any(TgKeyOk) == 0);
    assert(count_key_any(TgKeyBack) == 0);
}

TEST(screenshot_not_counted_as_tap) {
    set_key(&back_level, true, 1);
    run_ms(60);
    set_key(&ok_level, true, 1);
    run_ms(40);
    set_key(&ok_level, false, 1);
    run_ms(20);
    set_key(&back_level, false, 1);
    run_ms(60);
    back_tap(50); /* would be a "double" if the chord counted as a tap */
    run_ms(20);
    assert(count_action(TgActionHome) == 0);
    assert(count_key(TgKeyBack, TgTypeShort) == 1);
}

TEST(scroll_between_back_clicks_breaks_double) {
    back_tap(50);
    run_ms(40);
    detent(true);
    run_ms(40);
    back_tap(50);
    run_ms(20);
    assert(count_action(TgActionHome) == 0);
    assert(count_key(TgKeyBack, TgTypeShort) == 2);
}

TEST(hint_order_on_long_hold) {
    set_key(&back_level, true, 1);
    run_ms(2000);
    int held = -1, power = -1;
    for(int i = 0; i < ev_count; i++) {
        if(evs[i].kind != EvHint) continue;
        if(evs[i].a == TgHintBackHeld && held < 0) held = i;
        if(evs[i].a == TgHintPowerOff && power < 0) power = i;
    }
    assert(held >= 0 && power > held);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(evs[ev_count - 1].kind == EvKey); /* long back after the hint cleared */
    assert(first_action_index(TgActionPowerOff) < 0);
}

TEST(idle_is_not_busy) {
    assert(!tg_is_busy(&st, sim_now));
    set_key(&ok_level, true, 0);
    run_ms(1); /* sampled, still debouncing */
    assert(tg_is_busy(&st, sim_now));
    run_ms(60);
    set_key(&ok_level, false, 0);
    run_ms(20);
    assert(!tg_is_busy(&st, sim_now));
    back_tap(50);
    run_ms(20);
    assert(tg_is_busy(&st, sim_now)); /* multi-tap window open */
    run_ms(500);
    assert(!tg_is_busy(&st, sim_now));
}

/* An interrupt-stamped step can be older than the key edge seen by the poll
 * that replays it. It must count as "no time held", not as a huge interval. */
TEST(step_stamped_before_back_press_is_scroll) {
    set_key(&back_level, true, 0);
    run_ms(8); /* back stable at sim_now */
    tg_encoder_step(&st, 1, sim_now - 3);
    tg_encoder_step(&st, 1, sim_now - 2);
    run_ms(60);
    set_key(&back_level, false, 0);
    run_ms(20);
    assert(count_key_any(TgKeyLeft) == 0 && count_key_any(TgKeyRight) == 0);
    assert(count_key(TgKeyDown, TgTypeShort) == 1);
}

TEST(timer_wraparound) {
    sim_now = 0xFFFFFF00u;
    TgCallbacks cb = {on_key, on_action, on_hint, NULL};
    tg_init(&st, NULL, &cb, sim_now);
    set_key(&back_level, true, 1);
    run_ms(700);
    set_key(&back_level, false, 1);
    run_ms(20);
    assert(count_key(TgKeyBack, TgTypeLong) == 1);
}

int main(void) {
    printf("tembed_gestures:\n");
    RUN(wheel_click_is_ok_on_release);
    RUN(wheel_200_clicks_no_miss_no_left_right);
    RUN(wheel_turn_scrolls);
    RUN(half_detent_decays);
    RUN(rotation_guard_swallows_nudge_but_not_click);
    RUN(wheel_long_press_while_held);
    RUN(wheel_hold_turn_is_left_right_modifier);
    RUN(scroll_acceleration_default_on);
    RUN(scroll_acceleration_off);
    RUN(slow_scroll_is_not_accelerated);
    RUN(back_click_on_release_without_delay);
    RUN(back_long_is_sent_on_release);
    RUN(back_hold_turn_is_left_right_only);
    RUN(back_hold_turn_after_long_hint_still_left_right);
    RUN(scroll_tail_at_back_press_is_not_left_right);
    RUN(back_5s_powers_off_with_countdown);
    RUN(back_release_cancels_poweroff);
    RUN(turn_cancels_poweroff);
    RUN(double_back_goes_home_without_delay);
    RUN(slow_double_back_is_two_backs);
    RUN(triple_back_is_home_without_lock);
    RUN(triple_back_locks_and_unlocks);
    RUN(locked_still_allows_poweroff);
    RUN(back_plus_wheel_click_is_screenshot);
    RUN(screenshot_chord_survives_long_hold);
    RUN(back_release_before_wheel_still_screenshot);
    RUN(screenshot_not_counted_as_tap);
    RUN(scroll_between_back_clicks_breaks_double);
    RUN(hint_order_on_long_hold);
    RUN(idle_is_not_busy);
    RUN(step_stamped_before_back_press_is_scroll);
    RUN(timer_wraparound);
    printf("all passed\n");
    return 0;
}
