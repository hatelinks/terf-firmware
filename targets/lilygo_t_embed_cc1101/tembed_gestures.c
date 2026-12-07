/**
 * @file tembed_gestures.c
 * Gesture state machine for the T-Embed wheel + back key. See tembed_gestures.h.
 *
 * Everything here works on plain millisecond timestamps (uint32_t, wrap-safe
 * subtraction) so it can be driven from the input task and from host tests.
 */

#include "tembed_gestures.h"

#include <string.h>

/* ---- defaults ------------------------------------------------------------ */

void tg_config_default(TgConfig* cfg) {
    cfg->debounce_ms = 6;
    cfg->long_press_ms = 500;
    /* Pushing the shaft jostles the A/B contacts; a turn only counts as the
     * wheel Left/Right modifier once the press has been held this long. */
    cfg->ok_modifier_grace_ms = 80;
    /* A press that lands inside an ongoing turn is a nudge of the shaft, not a
     * click. Traced on hardware by the Momentum port: deliberate clicks follow
     * the last detent by >= 285 ms, nudges by ~30-45 ms. */
    cfg->rotation_guard_ms = 150;
    cfg->accum_decay_ms = 200;
    cfg->steps_per_detent = 2;
    /* The back key is not on the shaft, so it needs no jostle filter, only a
     * short grace so that the tail of a scroll landing right as back goes down
     * stays a scroll instead of becoming a stray Left/Right. */
    cfg->back_lr_grace_ms = 40;
    cfg->poweroff_hint_ms = 1500;
    cfg->poweroff_ms = 5000;
    cfg->double_tap_ms = 300;
    cfg->triple_tap_ms = 450;
    /* Off: mashing Back in an app that ignores it must never end in a
     * silent button lock. */
    cfg->triple_tap_lock = false;
    cfg->accel_window_ms = 50;
    cfg->accel_x2_streak = 5;
    cfg->accel_x4_window_ms = 25;
    cfg->accel_x4_streak = 10;
}

/* ---- small helpers ------------------------------------------------------- */

/* Elapsed time, wrap-safe. A timestamp slightly in the future (an encoder
 * step stamped in the interrupt just before a key poll) counts as 0. */
static inline uint32_t since(uint32_t now, uint32_t then) {
    int32_t d = (int32_t)(now - then);
    return d > 0 ? (uint32_t)d : 0;
}

static void key(TgState* s, TgKey k, TgType t) {
    if(s->cb.key) s->cb.key(s->cb.ctx, k, t);
}

static void click(TgState* s, TgKey k) {
    key(s, k, TgTypePress);
    key(s, k, TgTypeShort);
    key(s, k, TgTypeRelease);
}

static void action(TgState* s, TgAction a) {
    if(s->cb.action) s->cb.action(s->cb.ctx, a);
}

static void hint(TgState* s, TgHint h, uint32_t arg) {
    if(h == s->hint && arg == s->hint_arg) return;
    s->hint = h;
    s->hint_arg = arg;
    if(s->cb.hint) s->cb.hint(s->cb.ctx, h, arg);
}

/* Debounce one key. Returns +1 on a confirmed press, -1 on a confirmed
 * release, 0 otherwise. */
static int button_update(TgButton* b, bool raw, uint32_t now, uint32_t debounce_ms) {
    if(raw != b->raw) {
        b->raw = raw;
        b->raw_since = now;
    }
    if(b->raw == b->stable) return 0;
    if(since(now, b->raw_since) < debounce_ms) return 0;
    b->stable = b->raw;
    if(b->stable) {
        b->pressed_at = now;
        return 1;
    }
    return -1;
}

/* ---- init ---------------------------------------------------------------- */

void tg_init(TgState* s, const TgConfig* cfg, const TgCallbacks* cb, uint32_t now) {
    memset(s, 0, sizeof(*s));
    if(cfg) {
        s->cfg = *cfg;
    } else {
        tg_config_default(&s->cfg);
    }
    if(cb) s->cb = *cb;
    s->accel_enabled = true;
    s->back.raw_since = now;
    s->ok.raw_since = now;
}

void tg_set_accel(TgState* s, bool enabled) {
    s->accel_enabled = enabled;
    s->streak = 0;
}

bool tg_is_locked(const TgState* s) {
    return s->locked;
}

/* ---- encoder ------------------------------------------------------------- */

typedef enum {
    RotScroll,
    RotWheelModifier,
    RotBackModifier,
    RotJostle,
    RotLocked,
} RotMode;

static RotMode rotation_mode(TgState* s, uint32_t now) {
    if(s->locked) return RotLocked;

    /* Back held: the turn is Left/Right (release rule, point 2). */
    if(s->back.stable && !s->back_poweroff_sent &&
       since(now, s->back.pressed_at) >= s->cfg.back_lr_grace_ms) {
        return RotBackModifier;
    }

    /* Wheel released, or long press latched (Doom walks on Ok Long and still
     * wants Up/Down): plain scrolling. */
    if(!s->ok.raw && !s->ok.stable) return RotScroll;
    if(s->ok_long_sent) return RotScroll;
    if(s->ok_chord) return RotJostle;

    /* Press or release still bouncing: the shaft is on its way. */
    if(s->ok.raw != s->ok.stable) return RotJostle;
    if(since(now, s->ok.pressed_at) < s->cfg.ok_modifier_grace_ms) return RotJostle;

    return RotWheelModifier;
}

static uint8_t scroll_multiplier(TgState* s, int8_t dir, uint32_t now) {
    uint32_t dt = since(now, s->last_scroll_at);
    if(s->streak && dir == s->streak_dir && dt <= s->cfg.accel_window_ms) {
        if(s->streak < 255) s->streak++;
    } else {
        s->streak = 1;
        s->streak_dir = dir;
    }
    s->last_scroll_at = now;

    if(!s->accel_enabled) return 1;
    if(s->streak >= s->cfg.accel_x4_streak && dt <= s->cfg.accel_x4_window_ms) return 4;
    if(s->streak >= s->cfg.accel_x2_streak) return 2;
    return 1;
}

static void detent(TgState* s, bool cw, uint32_t now) {
    RotMode mode = rotation_mode(s, now);

    if(mode != RotJostle) {
        s->last_detent_at = now;
        s->had_detent = true;
    }
    /* A turn between back clicks breaks the multi-click. */
    s->taps = 0;

    switch(mode) {
    case RotLocked:
        action(s, TgActionLockedNotice);
        break;
    case RotBackModifier:
        click(s, cw ? TgKeyRight : TgKeyLeft);
        s->back_consumed = true;
        s->back_lr = true;
        /* A wheel held in a back+click chord is no longer a screenshot. */
        if(s->ok.stable) s->ok_rotated = true;
        hint(s, TgHintLeftRight, 0);
        break;
    case RotWheelModifier:
        /* Ok Press first so views can tell "Ok held" (archive browser). */
        if(!s->ok_press_emitted) {
            key(s, TgKeyOk, TgTypePress);
            s->ok_press_emitted = true;
        }
        click(s, cw ? TgKeyRight : TgKeyLeft);
        s->ok_rotated = true;
        break;
    case RotScroll: {
        uint8_t n = scroll_multiplier(s, cw ? 1 : -1, now);
        for(uint8_t i = 0; i < n; i++) click(s, cw ? TgKeyDown : TgKeyUp);
        break;
    }
    case RotJostle:
        break;
    }
}

void tg_encoder_step(TgState* s, int8_t delta, uint32_t now) {
    if(delta == 0) return;
    /* Leftover quarter-steps from an earlier turn would let a single contact
     * wobble complete a detent: drop them once the wheel has been still. */
    if(s->accum != 0 && since(now, s->last_step_at) >= s->cfg.accum_decay_ms) {
        s->accum = 0;
    }
    s->accum += delta;
    s->last_step_at = now;

    if(s->accum >= s->cfg.steps_per_detent) {
        s->accum = 0;
        detent(s, true, now);
    } else if(s->accum <= -s->cfg.steps_per_detent) {
        s->accum = 0;
        detent(s, false, now);
    }
}

/* ---- wheel button -------------------------------------------------------- */

static void ok_pressed(TgState* s, uint32_t now) {
    s->ok_press_emitted = false;
    s->ok_long_sent = false;
    s->ok_rotated = false;
    s->ok_chord = false;
    s->ok_locked = s->locked;
    s->ok_guarded = s->had_detent && since(now, s->last_detent_at) < s->cfg.rotation_guard_ms;
    s->taps = 0;

    if(s->ok_locked) {
        action(s, TgActionLockedNotice);
        return;
    }
    /* Back already held: this click is the screenshot chord. */
    if(s->back.stable && !s->back_poweroff_sent) {
        s->ok_chord = true;
        s->back_consumed = true;
        hint(s, TgHintChord, 0);
    }
}

static void ok_released(TgState* s) {
    if(s->ok_locked) {
        s->ok_locked = false;
        return;
    }
    if(s->ok_chord) {
        s->ok_chord = false;
        if(!s->ok_rotated) action(s, TgActionScreenshot);
        hint(s, s->back.stable ? (s->back_lr ? TgHintLeftRight : TgHintNone) : TgHintNone, 0);
        return;
    }
    if(s->ok_press_emitted) {
        key(s, TgKeyOk, TgTypeRelease);
    } else if(!s->ok_rotated && !s->ok_guarded) {
        click(s, TgKeyOk);
    }
    s->ok_press_emitted = false;
}

static void ok_held(TgState* s, uint32_t now) {
    if(s->ok_locked || s->ok_chord || s->ok_long_sent || s->ok_rotated) return;
    if(since(now, s->ok.pressed_at) < s->cfg.long_press_ms) return;
    s->ok_long_sent = true;
    if(!s->ok_press_emitted) {
        key(s, TgKeyOk, TgTypePress);
        s->ok_press_emitted = true;
    }
    key(s, TgKeyOk, TgTypeLong);
}

/* ---- back key ------------------------------------------------------------ */

static void back_pressed(TgState* s) {
    s->back_consumed = false;
    s->back_poweroff_sent = false;
    s->back_lr = false;
}

static void back_tap(TgState* s, uint32_t now) {
    bool chained = (s->taps == 1 && since(now, s->first_tap_at) <= s->cfg.double_tap_ms) ||
                   (s->taps == 2 && since(now, s->first_tap_at) <= s->cfg.triple_tap_ms);
    if(chained) {
        s->taps++;
    } else {
        s->taps = 1;
        s->first_tap_at = now;
    }

    if(s->locked) {
        if(s->taps == 3) {
            s->locked = false;
            s->taps = 0;
            action(s, TgActionUnlock);
        } else {
            action(s, TgActionLockedNotice);
        }
        return;
    }

    switch(s->taps) {
    case 1:
        click(s, TgKeyBack);
        break;
    case 2:
        action(s, TgActionHome);
        break;
    default:
        s->taps = 0;
        /* Without the lock a third tap is absorbed by the Home it extends. */
        if(s->cfg.triple_tap_lock) {
            s->locked = true;
            action(s, TgActionLock);
        }
        break;
    }
}

static void back_released(TgState* s, uint32_t now) {
    uint32_t held = since(now, s->back.pressed_at);
    hint(s, s->ok_chord ? TgHintChord : TgHintNone, 0);

    if(s->back_poweroff_sent || s->back_consumed) {
        s->taps = 0;
        return;
    }
    if(held < s->cfg.long_press_ms) {
        back_tap(s, now);
        return;
    }
    s->taps = 0;
    if(s->locked) {
        action(s, TgActionLockedNotice);
        return;
    }
    /* Release rule, point 3: 0.5-5 s without a turn = long back, delivered
     * now as the usual Press -> Long -> Release sequence. */
    key(s, TgKeyBack, TgTypePress);
    key(s, TgKeyBack, TgTypeLong);
    key(s, TgKeyBack, TgTypeRelease);
}

static void back_held(TgState* s, uint32_t now) {
    if(s->back_poweroff_sent || s->back_consumed) return;
    uint32_t held = since(now, s->back.pressed_at);

    if(held >= s->cfg.poweroff_ms) {
        s->back_poweroff_sent = true;
        hint(s, TgHintNone, 0);
        action(s, TgActionPowerOff);
    } else if(held >= s->cfg.poweroff_hint_ms) {
        /* 100 ms granularity keeps redraws cheap. */
        uint32_t left = s->cfg.poweroff_ms - held;
        hint(s, TgHintPowerOff, ((left + 99) / 100) * 100);
    } else if(held >= s->cfg.long_press_ms && !s->locked) {
        hint(s, TgHintBackHeld, 0);
    }
}

/* ---- poll ---------------------------------------------------------------- */

void tg_poll(TgState* s, uint32_t now, bool back_raw, bool ok_raw) {
    int ok_edge = button_update(&s->ok, ok_raw, now, s->cfg.debounce_ms);
    int back_edge = button_update(&s->back, back_raw, now, s->cfg.debounce_ms);

    /* Releases first, so a simultaneous release of both keys does not look
     * like a new chord. */
    if(ok_edge < 0) ok_released(s);
    if(back_edge < 0) back_released(s, now);
    if(back_edge > 0) back_pressed(s);
    if(ok_edge > 0) ok_pressed(s, now);

    if(s->ok.stable) ok_held(s, now);
    if(s->back.stable) back_held(s, now);
}

bool tg_is_busy(const TgState* s, uint32_t now) {
    if(s->ok.raw != s->ok.stable || s->back.raw != s->back.stable) return true;
    if(s->ok.stable || s->back.stable) return true;
    if(s->taps && since(now, s->first_tap_at) <= s->cfg.triple_tap_ms) return true;
    if(s->accum != 0 && since(now, s->last_step_at) < s->cfg.accum_decay_ms) return true;
    return false;
}
