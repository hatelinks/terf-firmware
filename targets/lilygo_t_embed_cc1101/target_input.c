/**
 * @file target_input.c
 * Input driver for LilyGo T-Embed CC1101 (Plus): rotary wheel + side key.
 *
 * Hardware
 *   wheel A/B ...... GPIO4 / GPIO5, quadrature, 2 quarter-steps per detent
 *   wheel push ..... GPIO0 (also BOOT), active low
 *   side "back" .... GPIO6, active low
 *   PWR ............ not wired to a GPIO (power path controller only)
 *   RST ............ chip EN pin, cannot be read
 *
 * The A/B lines are decoded in a GPIO interrupt, so fast turns no longer lose
 * quarter-steps between polls. Each step is queued with its timestamp and
 * replayed in order by the input task through the gesture state machine in
 * tembed_gestures.c, which owns all timing rules (see tembed_gestures.h).
 * Key edges also raise an interrupt, which wakes the input task early; while
 * nothing is pending the task sleeps instead of polling every 4 ms.
 *
 * Rescue: key events are delivered synchronously to app callbacks, so an app
 * that blocks in its callback (or starves this task) would freeze every
 * gesture, power off included. A separate esp_timer watches the raw back
 * key: held for RESCUE_HOLD_MS while the input task has not finished a poll
 * for RESCUE_STALL_MS, the chip restarts. A healthy system never gets there,
 * because the 5 s power-off gesture fires first.
 */

#include "target_input.h"
#include "input_gestures.h"
#include "tembed_gestures.h"

#include <furi_hal_resources.h>
#include <boards/board.h>
#include <driver/gpio.h>
#include <hal/gpio_ll.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <perf_probe.h>

#define TAG "InputEncoder"

/* Longest sleep while idle. Edges wake the task immediately. */
#define INPUT_IDLE_WAIT_MS 50U

/* Rescue watchdog (see file header). */
#define RESCUE_PERIOD_US 100000U
#define RESCUE_HOLD_MS   6000U
#define RESCUE_STALL_MS  2000U

/* Quadrature transition table, indexed by (old_AB << 2 | new_AB):
 * 0 = no movement or invalid (bounce), +1 = CW, -1 = CCW quarter-step. */
static const int8_t enc_table[16] = {
    /*          new: 00  01  10  11 */
    /* old 00 */ 0, -1, +1, 0,
    /* old 01 */ +1, 0, 0, -1,
    /* old 10 */ -1, 0, 0, +1,
    /* old 11 */ 0, +1, -1, 0,
};

#define STEP_RING_SIZE 64U /* power of two */

typedef struct {
    int8_t delta;
    uint32_t at_ms;
} EncoderStep;

static struct {
    EncoderStep ring[STEP_RING_SIZE];
    volatile uint32_t head; /* written by ISR */
    volatile uint32_t tail; /* written by input task */
    volatile uint32_t dropped;
    volatile uint8_t ab_state;
} encoder;

static SemaphoreHandle_t wake_sem;
static StaticSemaphore_t wake_sem_buf;

static TgState gestures;

/* Time the input task last finished a poll; read by the rescue timer. */
static volatile uint32_t poll_done_ms;
static esp_timer_handle_t rescue_timer;
static uint32_t rescue_back_since;
static FuriPubSub* gesture_pubsub;

/* Publishing context for the gesture callbacks, valid during a poll. */
static FuriPubSub* poll_pubsub;
static uint32_t* poll_sequence;
static uint32_t key_sequence[InputKeyMAX];

/* --- time --- */

static inline uint32_t IRAM_ATTR now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* --- interrupts --- */

static inline uint8_t IRAM_ATTR encoder_read_ab(void) {
    uint32_t in = gpio_ll_get_level(&GPIO, BOARD_PIN_ENCODER_A) << 1 |
                  gpio_ll_get_level(&GPIO, BOARD_PIN_ENCODER_B);
    return (uint8_t)in;
}

static void IRAM_ATTR encoder_isr(void* arg) {
    (void)arg;
    uint8_t new_ab = encoder_read_ab();
    uint8_t old_ab = encoder.ab_state;
    if(new_ab != old_ab) {
        int8_t delta = enc_table[(old_ab << 2) | new_ab];
        encoder.ab_state = new_ab;
        if(delta) {
            uint32_t head = encoder.head;
            if(head - encoder.tail < STEP_RING_SIZE) {
                encoder.ring[head & (STEP_RING_SIZE - 1)] = (EncoderStep){delta, now_ms()};
                encoder.head = head + 1;
            } else {
                encoder.dropped++;
            }
        }
    }
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(wake_sem, &woken);
    if(woken) portYIELD_FROM_ISR();
}

static void IRAM_ATTR key_isr(void* arg) {
    (void)arg;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(wake_sem, &woken);
    if(woken) portYIELD_FROM_ISR();
}

/* --- gesture callbacks --- */

static void input_publish(InputKey key, InputType type) {
    if(type == InputTypePress) key_sequence[key] = ++(*poll_sequence);
    InputEvent event = {
        .sequence_source = INPUT_SEQUENCE_SOURCE_HARDWARE,
        .sequence_counter = key_sequence[key],
        .key = key,
        .type = type,
    };
    perf_input_event();
    furi_pubsub_publish(poll_pubsub, &event);
}

static void on_key(void* ctx, TgKey key, TgType type) {
    (void)ctx;
    input_publish((InputKey)key, (InputType)type);
}

static void on_action(void* ctx, TgAction action) {
    (void)ctx;
    InputGestureEvent event = {
        .type = InputGestureEventTypeAction,
        .action = (InputGestureAction)action,
    };
    furi_pubsub_publish(gesture_pubsub, &event);
}

static void on_hint(void* ctx, TgHint hint, uint32_t arg) {
    (void)ctx;
    InputGestureEvent event = {
        .type = InputGestureEventTypeHint,
        .hint = (InputGestureHint)hint,
        .arg = arg,
    };
    furi_pubsub_publish(gesture_pubsub, &event);
}

/* The enums must stay numerically identical. */
_Static_assert((int)TgKeyBack == (int)InputKeyBack, "TgKey != InputKey");
_Static_assert((int)TgTypeRepeat == (int)InputTypeRepeat, "TgType != InputType");
_Static_assert(
    (int)TgActionLockedNotice == (int)InputGestureActionLockedNotice,
    "TgAction != InputGestureAction");
_Static_assert((int)TgHintChord == (int)InputGestureHintChord, "TgHint != InputGestureHint");

/* --- setup --- */

static void input_gpio_init(gpio_num_t pin, gpio_int_type_t intr) {
    gpio_config_t config = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = intr,
    };
    esp_err_t err = gpio_config(&config);
    if(err != ESP_OK) {
        FURI_LOG_E(TAG, "GPIO %d config failed: %s", pin, esp_err_to_name(err));
    }
}

static void input_isr_add(gpio_num_t pin, gpio_isr_t isr) {
    esp_err_t err = gpio_isr_handler_add(pin, isr, NULL);
    if(err != ESP_OK) {
        FURI_LOG_E(TAG, "GPIO %d ISR failed: %s", pin, esp_err_to_name(err));
    }
}

static inline bool key_pressed(gpio_num_t pin) {
    return gpio_get_level(pin) == 0; /* active low */
}

static void rescue_timer_cb(void* arg) {
    (void)arg;
    const uint32_t now = now_ms();
    if(!key_pressed((gpio_num_t)BOARD_PIN_BUTTON_KEY)) {
        rescue_back_since = 0;
        return;
    }
    if(!rescue_back_since) rescue_back_since = now ? now : 1;
    if((now - rescue_back_since) >= RESCUE_HOLD_MS &&
       (now - poll_done_ms) >= RESCUE_STALL_MS) {
        /* Logging could block on the same stall; restart straight away. */
        esp_restart();
    }
}

void input_gestures_set_scroll_accel(bool enabled) {
    /* A bool store is atomic on Xtensa; the input task reads it per detent. */
    gestures.accel_enabled = enabled;
}

void target_input_init(void) {
    wake_sem = xSemaphoreCreateBinaryStatic(&wake_sem_buf);

    gesture_pubsub = furi_pubsub_alloc();
    furi_record_create(RECORD_INPUT_GESTURES, gesture_pubsub);

    TgCallbacks cb = {on_key, on_action, on_hint, NULL};
    tg_init(&gestures, NULL, &cb, now_ms());

    input_gpio_init((gpio_num_t)BOARD_PIN_ENCODER_A, GPIO_INTR_ANYEDGE);
    input_gpio_init((gpio_num_t)BOARD_PIN_ENCODER_B, GPIO_INTR_ANYEDGE);
    input_gpio_init((gpio_num_t)BOARD_PIN_ENCODER_BTN, GPIO_INTR_ANYEDGE);
    input_gpio_init((gpio_num_t)BOARD_PIN_BUTTON_KEY, GPIO_INTR_ANYEDGE);
    encoder.ab_state = encoder_read_ab();

    /* Another driver may already have installed the shared ISR service. */
    esp_err_t err = gpio_install_isr_service(0);
    if(err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        FURI_LOG_E(TAG, "GPIO ISR service failed: %s", esp_err_to_name(err));
    }
    input_isr_add((gpio_num_t)BOARD_PIN_ENCODER_A, encoder_isr);
    input_isr_add((gpio_num_t)BOARD_PIN_ENCODER_B, encoder_isr);
    input_isr_add((gpio_num_t)BOARD_PIN_ENCODER_BTN, key_isr);
    input_isr_add((gpio_num_t)BOARD_PIN_BUTTON_KEY, key_isr);

    poll_done_ms = now_ms();
    const esp_timer_create_args_t rescue_args = {
        .callback = rescue_timer_cb,
        .name = "input_rescue",
    };
    if(esp_timer_create(&rescue_args, &rescue_timer) == ESP_OK) {
        esp_timer_start_periodic(rescue_timer, RESCUE_PERIOD_US);
    } else {
        FURI_LOG_E(TAG, "Rescue timer failed");
    }

    FURI_LOG_I(TAG, "Wheel + keys input initialized (interrupt driven)");
}

void target_input_wait(uint32_t poll_ms) {
    uint32_t wait_ms = tg_is_busy(&gestures, now_ms()) ? poll_ms : INPUT_IDLE_WAIT_MS;
    xSemaphoreTake(wake_sem, pdMS_TO_TICKS(wait_ms));
}

void target_input_poll(FuriPubSub* pubsub, uint32_t* sequence_counter) {
    poll_pubsub = pubsub;
    poll_sequence = sequence_counter;

    /* Replay queued quarter-steps in order, then sample the keys. Steps come
     * first so that "key held + turn" is judged before the key's own edge. */
    uint32_t head = encoder.head;
    while(encoder.tail != head) {
        EncoderStep step = encoder.ring[encoder.tail & (STEP_RING_SIZE - 1)];
        encoder.tail++;
        tg_encoder_step(&gestures, step.delta, step.at_ms);
    }

    tg_poll(
        &gestures,
        now_ms(),
        key_pressed((gpio_num_t)BOARD_PIN_BUTTON_KEY),
        key_pressed((gpio_num_t)BOARD_PIN_ENCODER_BTN));

    poll_done_ms = now_ms();

    if(encoder.dropped) {
        FURI_LOG_W(TAG, "Encoder ring overflow, %lu steps dropped", (unsigned long)encoder.dropped);
        encoder.dropped = 0;
    }
}
