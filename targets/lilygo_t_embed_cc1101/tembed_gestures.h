/**
 * @file tembed_gestures.h
 * Gesture state machine for the LilyGo T-Embed CC1101 (Plus): rotary wheel
 * (A/B + push = Ok) and the side "back" key.
 *
 * Pure C: no furi, no ESP-IDF. The hardware adapter (target_input.c) feeds it
 * quadrature quarter-steps and raw button levels with millisecond timestamps,
 * and it calls back with Flipper key events, system actions and on-screen
 * hints. The same code runs in the host tests (tests/host/tembed_gestures_test.c).
 *
 * Gesture map
 *   wheel turn ................ Up / Down (optional scroll acceleration)
 *   wheel click ............... Ok, on release, no double-click wait
 *   wheel hold >= 0.5 s ....... Ok Long while held (Flipper/Doom compatible)
 *   wheel hold + turn ......... Left / Right (legacy modifier, kept)
 *   back click ................ Back, on release
 *   back hold + turn .......... Left / Right; no Back event at all
 *   back hold 0.5-5 s ......... Back Long, sent on RELEASE (release rule)
 *   back hold 5 s ............. power off (countdown hint from 1.5 s)
 *   back x2 ................... Home (the first click already went Back)
 *   back x3 ................... lock / unlock buttons (only if triple_tap_lock)
 *   back hold + wheel click ... screenshot
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Numerically identical to InputKey / InputType from input.h. */
typedef enum {
    TgKeyUp,
    TgKeyDown,
    TgKeyRight,
    TgKeyLeft,
    TgKeyOk,
    TgKeyBack,
} TgKey;

typedef enum {
    TgTypePress,
    TgTypeRelease,
    TgTypeShort,
    TgTypeLong,
    TgTypeRepeat,
} TgType;

typedef enum {
    TgActionHome,
    TgActionLock,
    TgActionUnlock,
    TgActionScreenshot,
    TgActionPowerOff,
    TgActionLockedNotice, /* input arrived while locked: flash "locked" */
} TgAction;

/* Persistent hint: stays on screen until the core sends another one. */
typedef enum {
    TgHintNone,
    TgHintBackHeld, /* "release = long back, turn = left/right" */
    TgHintPowerOff, /* arg = milliseconds left until power off */
    TgHintLeftRight, /* back held, wheel now gives left/right */
    TgHintChord, /* back held + wheel down: "release wheel = screenshot" */
} TgHint;

typedef struct {
    void (*key)(void* ctx, TgKey key, TgType type);
    void (*action)(void* ctx, TgAction action);
    void (*hint)(void* ctx, TgHint hint, uint32_t arg);
    void* ctx;
} TgCallbacks;

typedef struct {
    uint32_t debounce_ms; /* level must be stable this long */
    uint32_t long_press_ms; /* short/long border for both keys */
    uint32_t ok_modifier_grace_ms; /* wheel held this long before turn = L/R */
    uint32_t rotation_guard_ms; /* INPUT_ROTATION_GUARD_MS */
    uint32_t accum_decay_ms; /* drop half detents after this idle time */
    int8_t steps_per_detent;
    uint32_t back_lr_grace_ms; /* back held this long before turn = L/R */
    uint32_t poweroff_hint_ms; /* countdown appears */
    uint32_t poweroff_ms; /* power off */
    uint32_t double_tap_ms; /* 2nd back release within this of the 1st */
    uint32_t triple_tap_ms; /* 3rd back release within this of the 1st */
    bool triple_tap_lock; /* back x3 locks the buttons; off: x3 is just Home */
    uint32_t accel_window_ms; /* detents closer than this build a streak */
    uint8_t accel_x2_streak;
    uint32_t accel_x4_window_ms;
    uint8_t accel_x4_streak;
} TgConfig;

typedef struct {
    bool raw;
    bool stable;
    uint32_t raw_since;
    uint32_t pressed_at;
} TgButton;

typedef struct {
    TgConfig cfg;
    TgCallbacks cb;
    bool accel_enabled;
    bool locked;

    TgButton back;
    TgButton ok;

    /* encoder */
    int8_t accum;
    uint32_t last_step_at;
    uint32_t last_detent_at;
    bool had_detent;
    int8_t streak_dir;
    uint8_t streak;
    uint32_t last_scroll_at;

    /* wheel button */
    bool ok_press_emitted;
    bool ok_long_sent;
    bool ok_rotated;
    bool ok_guarded;
    bool ok_chord;
    bool ok_locked;

    /* back key */
    bool back_consumed;
    bool back_poweroff_sent;
    bool back_lr;
    uint8_t taps;
    uint32_t first_tap_at;

    /* hint de-duplication */
    TgHint hint;
    uint32_t hint_arg;
} TgState;

void tg_config_default(TgConfig* cfg);

void tg_init(TgState* s, const TgConfig* cfg, const TgCallbacks* cb, uint32_t now);

/** One quadrature quarter-step (+1 = clockwise, -1 = counter-clockwise). */
void tg_encoder_step(TgState* s, int8_t delta, uint32_t now);

/** Sample both keys (true = pressed) and run the timers. Call every few ms
 * while tg_is_busy(), otherwise whenever a key edge interrupt fires. */
void tg_poll(TgState* s, uint32_t now, bool back_raw, bool ok_raw);

/** True while something time-based is pending (key held or debouncing,
 * multi-tap window open, half detent in the accumulator). */
bool tg_is_busy(const TgState* s, uint32_t now);

void tg_set_accel(TgState* s, bool enabled);
bool tg_is_locked(const TgState* s);

#ifdef __cplusplus
}
#endif
