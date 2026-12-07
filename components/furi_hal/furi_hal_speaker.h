/**
 * @file furi_hal_speaker.h
 * Speaker HAL — I2S tone generation (T-Embed) / no-op stubs (other boards)
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <common_defines.h>
#include "furi_hal_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Init speaker */
void furi_hal_speaker_init(void);

/** Deinit speaker */
void furi_hal_speaker_deinit(void);

/** Acquire speaker ownership
 *
 * @warning    You must acquire speaker ownership before use
 *
 * @param      timeout  Timeout during which speaker ownership must be acquired
 *
 * @return     bool  returns true on success
 */
FURI_WARN_UNUSED bool furi_hal_speaker_acquire(uint32_t timeout);

/** Release speaker ownership
 *
 * @warning    You must release speaker ownership after use
 */
void furi_hal_speaker_release(void);

/** Check current process speaker ownership
 *
 * @warning    always returns true if called from ISR
 *
 * @return     bool returns true if process owns speaker
 */
bool furi_hal_speaker_is_mine(void);

/** Play a note
 *
 * @warning    no ownership check if called from ISR
 *
 * @param      frequency  The frequency
 * @param      volume     The volume
 */
void furi_hal_speaker_start(float frequency, float volume);

/** Set volume
 *
 * @warning    no ownership check if called from ISR
 *
 * @param      volume  The volume
 */
void furi_hal_speaker_set_volume(float volume);

/** Stop playback
 *
 * @warning    no ownership check if called from ISR
 */
void furi_hal_speaker_stop(void);

/** Play caller-supplied PCM instead of a generated tone.
 *
 * Samples are mono 16-bit at the speaker's own rate (44100 Hz); they are
 * duplicated to both channels on the way out. Acquire the speaker first,
 * exactly as for tones.
 */
bool furi_hal_speaker_pcm_start(void);

/** Write mono samples. Blocks until they are queued or the timeout expires.
 * @return samples actually written */
size_t furi_hal_speaker_pcm_write(const int16_t* mono, size_t samples, uint32_t timeout_ms);

/** Stop PCM playback. */
void furi_hal_speaker_pcm_stop(void);

/** Mirror a GPIO pin (e.g. CC1101 GDO0) onto the speaker as 1-bit audio.
 *
 * Replaces the STM32 hardware TIM-bridge that wired the demodulator output
 * straight to the speaker PWM pin. On ESP32 we sample the pin in software at
 * a fixed rate and emit ±amplitude PCM via the existing I2S writer thread.
 *
 * Caller must hold speaker ownership (acquire) before calling.
 *
 * @param      gdo_pin  GPIO pin to mirror (must be a valid input pin)
 * @param      volume   Output volume 0.0–1.0 (cubic-curve scaled, like _start)
 */
void furi_hal_speaker_start_gdo_mirror(const GpioPin* gdo_pin, float volume);

/* ---- Sound policy ----
 *
 * The system volume and Stealth mode are a hard ceiling for every sound.
 * Tones, PCM and the GDO mirror are scaled here, so a caller cannot play
 * louder than the settings allow. Apps that drive I2S themselves (games)
 * must scale their samples by furi_hal_speaker_policy_output_gain(), read
 * per buffer so changes apply while they play.
 *
 * The alarm has its own volume, independent of the system volume, and is
 * silenced by Stealth unless the user allows it to ring through.
 */
typedef enum {
    FuriHalSpeakerCategoryNormal,
    FuriHalSpeakerCategoryAlarm,
} FuriHalSpeakerCategory;

/** Point the policy at the stored system volume (0.0-1.0). Read live, so
 * every change to the setting applies at once. NULL means full volume. */
void furi_hal_speaker_policy_bind_system_volume(const volatile float* volume);

/** Set the alarm volume (0.0-1.0) and whether the alarm rings in Stealth. */
void furi_hal_speaker_policy_set_alarm(float volume, bool ring_in_stealth);

/** Linear volume (0.0-1.0) the policy allows for a category right now. */
float furi_hal_speaker_policy_volume(FuriHalSpeakerCategory category);

/** Sample multiplier (0.0-1.0, loudness curve applied) for normal sound. */
float furi_hal_speaker_policy_output_gain(void);

/** Set the category of the sound the current owner plays. Reset to Normal
 * on release. Caller must hold speaker ownership. */
void furi_hal_speaker_set_category(FuriHalSpeakerCategory category);

#ifdef __cplusplus
}
#endif
