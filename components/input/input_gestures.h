/**
 * @file input_gestures.h
 * System gestures published by the input driver (actions and on-screen hints).
 *
 * Targets that implement gestures create the RECORD_INPUT_GESTURES pubsub in
 * target_input_init(). The input_gestures service subscribes to it, performs
 * the actions and draws the hints.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RECORD_INPUT_GESTURES "input_gestures"

typedef enum {
    InputGestureActionHome,
    InputGestureActionLock,
    InputGestureActionUnlock,
    InputGestureActionScreenshot,
    InputGestureActionPowerOff,
    InputGestureActionLockedNotice,
} InputGestureAction;

typedef enum {
    InputGestureHintNone,
    InputGestureHintBackHeld,
    InputGestureHintPowerOff, /* arg = milliseconds left */
    InputGestureHintLeftRight,
    InputGestureHintChord,
} InputGestureHint;

typedef enum {
    InputGestureEventTypeAction,
    InputGestureEventTypeHint,
} InputGestureEventType;

typedef struct {
    InputGestureEventType type;
    union {
        InputGestureAction action;
        InputGestureHint hint;
    };
    uint32_t arg;
} InputGestureEvent;

/** Enable or disable scroll acceleration (no-op on targets without it). */
void input_gestures_set_scroll_accel(bool enabled);

#ifdef __cplusplus
}
#endif
