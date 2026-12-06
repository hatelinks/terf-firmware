/**
 * @file button_probe.c
 * Finds out whether a key (PWR in particular) is visible to the firmware.
 *
 * Watches every GPIO input level (raw GPIO_IN registers, read-only, no pin is
 * reconfigured except the free GPIO45 which gets its input buffer enabled) and
 * the BQ25896 charger registers. The first seconds learn which pins and
 * registers change on their own (buses, ADC); after that every other change is
 * listed on screen, written to the log and saved to /ext/button_probe.log.
 *
 * Usage: open, wait for "Press keys now", press PWR a few times, then hold
 * back and release to exit.
 */

#include <furi.h>
#include <furi_hal_bq25896.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>

#include <driver/gpio.h>
#include <soc/gpio_reg.h>
#include <soc/soc.h>

#include <stdio.h>
#include <string.h>

#define TAG "ButtonProbe"

#define LEARN_MS        3000U
#define SAMPLE_MS       5U
#define BQ_EVERY        10U /* charger poll every 10 samples = 50 ms */
#define BQ_FIRST_REG    0x00
#define BQ_REG_COUNT    0x15
#define EVENT_LINES     4U
#define EVENT_LINE_LEN  26U
#define LOG_PATH        EXT_PATH("button_probe.log")
#define FREE_GPIO       45

/* Keys that are already known: reported by name, never learned as noise. */
static const struct {
    uint8_t pin;
    const char* name;
} known_keys[] = {
    {0, "wheel push"},
    {4, "wheel A"},
    {5, "wheel B"},
    {6, "back key"},
};

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* input_queue;
    ViewPort* view_port;

    bool learning;
    uint32_t started;
    uint64_t gpio_last;
    uint64_t gpio_noise;
    bool bq_ok;
    uint8_t bq_last[BQ_REG_COUNT];
    uint8_t bq_noise[BQ_REG_COUNT]; /* bits that changed while learning */
    uint32_t event_count;
    char lines[EVENT_LINES][EVENT_LINE_LEN];
    FuriString* log;
} ButtonProbe;

static uint64_t read_gpio_in(void) {
    uint64_t low = REG_READ(GPIO_IN_REG);
    uint64_t high = REG_READ(GPIO_IN1_REG) & 0x3FFFFF; /* GPIO32..53 */
    return low | (high << 32);
}

static const char* known_name(uint8_t pin) {
    for(size_t i = 0; i < COUNT_OF(known_keys); i++) {
        if(known_keys[i].pin == pin) return known_keys[i].name;
    }
    return NULL;
}

static bool is_known(uint8_t pin) {
    return known_name(pin) != NULL;
}

static void add_event(ButtonProbe* app, const char* text) {
    memmove(app->lines[1], app->lines[0], (EVENT_LINES - 1) * EVENT_LINE_LEN);
    strlcpy(app->lines[0], text, EVENT_LINE_LEN);
    app->event_count++;
    uint32_t t = furi_get_tick() - app->started;
    furi_string_cat_printf(app->log, "%lu ms: %s\n", (unsigned long)t, text);
    FURI_LOG_I(TAG, "%s", text);
}

static void draw_callback(Canvas* canvas, void* context) {
    ButtonProbe* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 10, "Button probe");
    canvas_set_font(canvas, FontSecondary);
    if(app->learning) {
        canvas_draw_str(canvas, 0, 22, "Learning noise, hands off");
    } else {
        char status[32];
        snprintf(
            status,
            sizeof(status),
            "Press keys now  [%lu]",
            (unsigned long)app->event_count);
        canvas_draw_str(canvas, 0, 22, status);
    }
    for(uint32_t i = 0; i < EVENT_LINES; i++) {
        canvas_draw_str(canvas, 0, 33 + i * 9, app->lines[i]);
    }
    if(!app->bq_ok) canvas_draw_str(canvas, 92, 10, "no BQ");

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* context) {
    ButtonProbe* app = context;
    furi_message_queue_put(app->input_queue, event, 0);
}

static void sample_gpio(ButtonProbe* app) {
    uint64_t now = read_gpio_in();
    uint64_t changed = now ^ app->gpio_last;
    app->gpio_last = now;
    if(!changed) return;

    for(uint8_t pin = 0; pin < 54; pin++) {
        uint64_t bit = 1ULL << pin;
        if(!(changed & bit)) continue;
        if(app->learning) {
            if(!is_known(pin)) app->gpio_noise |= bit;
            continue;
        }
        if(app->gpio_noise & bit) continue;
        /* encoder lines are chatty; one line per turn is enough */
        if(pin == 5) continue;
        char text[EVENT_LINE_LEN];
        const char* name = known_name(pin);
        if(name) {
            snprintf(text, sizeof(text), "%s -> %d", name, (now & bit) ? 1 : 0);
        } else {
            snprintf(text, sizeof(text), "GPIO%u -> %d  NEW", pin, (now & bit) ? 1 : 0);
        }
        add_event(app, text);
    }
}

static void sample_bq(ButtonProbe* app) {
    uint8_t regs[BQ_REG_COUNT];
    if(!furi_hal_bq25896_read_regs(BQ_FIRST_REG, regs, BQ_REG_COUNT)) {
        app->bq_ok = false;
        return;
    }
    if(!app->bq_ok) {
        memcpy(app->bq_last, regs, sizeof(regs));
        app->bq_ok = true;
        return;
    }
    for(uint8_t r = 0; r < BQ_REG_COUNT; r++) {
        uint8_t diff = regs[r] ^ app->bq_last[r];
        if(!diff) continue;
        if(app->learning) {
            app->bq_noise[r] |= diff;
        } else if(diff & ~app->bq_noise[r]) {
            char text[EVENT_LINE_LEN];
            snprintf(
                text, sizeof(text), "BQ REG%02X %02X->%02X  NEW", r, app->bq_last[r], regs[r]);
            add_event(app, text);
        }
    }
    memcpy(app->bq_last, regs, sizeof(regs));
}

static void save_log(ButtonProbe* app) {
    if(furi_string_empty(app->log)) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        storage_file_write(file, furi_string_get_cstr(app->log), furi_string_size(app->log));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

int32_t button_probe_app(void* p) {
    UNUSED(p);

    ButtonProbe* app = malloc(sizeof(ButtonProbe));
    memset(app, 0, sizeof(ButtonProbe));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->log = furi_string_alloc_set("--- button probe ---\n");
    app->learning = true;
    app->started = furi_get_tick();

    /* GPIO45 is not used on this board: enable its input buffer only. */
    gpio_input_enable((gpio_num_t)FREE_GPIO);

    app->gpio_last = read_gpio_in();

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);

    uint32_t tick = 0;
    bool running = true;
    while(running) {
        InputEvent event;
        if(furi_message_queue_get(app->input_queue, &event, SAMPLE_MS) == FuriStatusOk) {
            if(event.key == InputKeyBack && event.type == InputTypeLong) running = false;
        }

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        uint32_t before = app->event_count;
        bool was_learning = app->learning;
        sample_gpio(app);
        if(++tick % BQ_EVERY == 0) sample_bq(app);
        if(app->learning && furi_get_tick() - app->started >= furi_ms_to_ticks(LEARN_MS)) {
            app->learning = false;
            furi_string_cat_printf(
                app->log,
                "noise gpio mask %08lX%08lX\n",
                (unsigned long)(app->gpio_noise >> 32),
                (unsigned long)app->gpio_noise);
        }
        bool redraw = before != app->event_count || was_learning != app->learning;
        furi_mutex_release(app->mutex);
        if(redraw) view_port_update(app->view_port);
    }

    save_log(app);

    gui_remove_view_port(gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);
    furi_string_free(app->log);
    free(app);
    return 0;
}
