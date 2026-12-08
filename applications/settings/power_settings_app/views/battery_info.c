#include "battery_info.h"
#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <locale/locale.h>
#include <math.h>

#define LOW_CHARGE_THRESHOLD         (10)
#define HIGH_DRAIN_CURRENT_THRESHOLD (-200)

struct BatteryInfo {
    View* view;
};

static void draw_stat(Canvas* canvas, int x, int y, const Icon* icon, char* val) {
    canvas_draw_frame(canvas, x - 7, y + 7, 30, 13);
    canvas_draw_icon(canvas, x, y, icon);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 4, y + 16, 24, 6);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(canvas, x + 8, y + 22, AlignCenter, AlignBottom, val);
}

static void draw_battery(Canvas* canvas, BatteryInfoModel* data, int x, int y) {
    char emote[20] = {};
    char header[20] = {};
    char value[20] = {};

    int32_t current = 1000.0f * data->gauge_current;

    // Draw battery
    canvas_draw_icon(canvas, x, y, &I_BatteryBody_52x28);
    if(current > 0) {
        canvas_draw_icon(canvas, x + 16, y + 7, &I_FaceCharging_29x14);
    } else if(current < HIGH_DRAIN_CURRENT_THRESHOLD) {
        canvas_draw_icon(canvas, x + 16, y + 7, &I_FaceConfused_29x14);
    } else if(data->charge < LOW_CHARGE_THRESHOLD) {
        canvas_draw_icon(canvas, x + 16, y + 7, &I_FaceNopower_29x14);
    } else {
        canvas_draw_icon(canvas, x + 16, y + 7, &I_FaceNormal_29x14);
    }

    // Draw bubble
    elements_bubble(canvas, 53, 0, 71, 39);

    // Set text
    if(current > 0) {
        snprintf(emote, sizeof(emote), "%s", "Yummy!");
        snprintf(header, sizeof(header), "%s", "Charging at");
        snprintf(
            value,
            sizeof(value),
            "%lu.%luV   %lumA",
            (uint32_t)(data->vbus_voltage),
            (uint32_t)(data->vbus_voltage * 10) % 10,
            current);
    } else if(current < -5) {
        // 0-5ma deadband
        snprintf(
            emote,
            sizeof(emote),
            "%s",
            current < HIGH_DRAIN_CURRENT_THRESHOLD ? "Oh no!" : "Om-nom-nom!");
        snprintf(header, sizeof(header), "%s", "Consumption is");
        snprintf(
            value,
            sizeof(value),
            "%ld %s",
            ABS(current),
            current < HIGH_DRAIN_CURRENT_THRESHOLD ? "mA!" : "mA");
    } else if(data->vbus_voltage > 0) {
        if(data->charge_voltage_limit < 4.2f) {
            // Non-default battery charging limit, mention it
            snprintf(emote, sizeof(emote), "Charged!");
            snprintf(header, sizeof(header), "Limited to");
            snprintf(
                value,
                sizeof(value),
                "%lu.%luV",
                (uint32_t)(data->charge_voltage_limit),
                (uint32_t)(data->charge_voltage_limit * 10) % 10);
        } else {
            snprintf(header, sizeof(header), "Charged!");
        }
    } else {
        snprintf(header, sizeof(header), "Napping...");
    }

    canvas_draw_str_aligned(canvas, 92, y + 3, AlignCenter, AlignCenter, emote);
    canvas_draw_str_aligned(canvas, 92, y + 15, AlignCenter, AlignCenter, header);
    canvas_draw_str_aligned(canvas, 92, y + 27, AlignCenter, AlignCenter, value);
}

static void format_minutes(char* out, size_t size, uint32_t minutes) {
    if(minutes >= UINT16_MAX) {
        snprintf(out, size, "--");
    } else {
        snprintf(out, size, "%luh %02lum", minutes / 60, minutes % 60);
    }
}

static void format_temperature(char* out, size_t size, float celsius) {
    if(isnan(celsius)) {
        snprintf(out, size, "--");
    } else if(locale_get_measurement_unit() == LocaleMeasurementUnitsMetric) {
        snprintf(out, size, "%ld C", (int32_t)celsius);
    } else {
        snprintf(out, size, "%ld F", (int32_t)locale_celsius_to_fahrenheit(celsius));
    }
}

/* Second page: the gauge extras and chip state, one line each. */
static void battery_info_draw_details(Canvas* canvas, BatteryInfoModel* model) {
    char line[40];
    char value[20];
    int y = 10;
    const int step = 10;

    canvas_set_font(canvas, FontSecondary);

    snprintf(line, sizeof(line), "Cycles: %lu", model->cycles);
    canvas_draw_str(canvas, 2, y, line);
    y += step;

    const bool charging = model->gauge_current > 0.0f;
    format_minutes(value, sizeof(value), charging ? model->time_to_full_min : model->time_to_empty_min);
    snprintf(line, sizeof(line), "%s %s", charging ? "To full:" : "To empty:", value);
    canvas_draw_str(canvas, 2, y, line);
    y += step;

    snprintf(line, sizeof(line), "Avg power: %ld mW", model->avg_power_mw);
    canvas_draw_str(canvas, 2, y, line);
    y += step;

    format_temperature(value, sizeof(value), model->gauge_temperature);
    snprintf(line, sizeof(line), "Battery: %s%s", value, model->overheat ? " HOT, paused" : "");
    canvas_draw_str(canvas, 2, y, line);
    y += step;

    format_temperature(value, sizeof(value), model->chip_temperature);
    snprintf(line, sizeof(line), "Chip: %s  CPU %lu MHz", value, model->cpu_mhz);
    canvas_draw_str(canvas, 2, y, line);
    y += step;

    canvas_draw_str(canvas, 2, y + 2, "< > page");
}

static void battery_info_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    BatteryInfoModel* model = context;

    canvas_clear(canvas);
    if(model->page) {
        canvas_set_color(canvas, ColorBlack);
        battery_info_draw_details(canvas, model);
        return;
    }
    canvas_set_color(canvas, ColorBlack);
    draw_battery(canvas, model, 0, 5);

    char batt_level[10];
    char temperature[10];
    char voltage[10];
    char health[10];

    snprintf(batt_level, sizeof(batt_level), "%lu%%", (uint32_t)model->charge);
    if(locale_get_measurement_unit() == LocaleMeasurementUnitsMetric) {
        snprintf(temperature, sizeof(temperature), "%lu C", (uint32_t)model->gauge_temperature);
    } else {
        snprintf(
            temperature,
            sizeof(temperature),
            "%lu F",
            (uint32_t)locale_celsius_to_fahrenheit(model->gauge_temperature));
    }
    snprintf(
        voltage,
        sizeof(voltage),
        "%lu.%01lu V",
        (uint32_t)model->gauge_voltage,
        (uint32_t)(model->gauge_voltage * 10) % 10UL);
    snprintf(health, sizeof(health), "%d%%", model->health);

    draw_stat(canvas, 8, 42, &I_Battery_16x16, batt_level);
    draw_stat(canvas, 40, 42, &I_Temperature_16x16, temperature);
    draw_stat(canvas, 72, 42, &I_Voltage_16x16, voltage);
    draw_stat(canvas, 104, 42, &I_Health_16x16, health);
}

static bool battery_info_input_callback(InputEvent* event, void* context) {
    BatteryInfo* battery_info = context;
    if(event->type != InputTypeShort) return false;
    if(event->key != InputKeyLeft && event->key != InputKeyRight && event->key != InputKeyOk) {
        return false;
    }
    with_view_model(
        battery_info->view, BatteryInfoModel * model, { model->page = !model->page; }, true);
    return true;
}

BatteryInfo* battery_info_alloc(void) {
    BatteryInfo* battery_info = malloc(sizeof(BatteryInfo));
    battery_info->view = view_alloc();
    view_set_context(battery_info->view, battery_info);
    view_allocate_model(battery_info->view, ViewModelTypeLocking, sizeof(BatteryInfoModel));
    view_set_draw_callback(battery_info->view, battery_info_draw_callback);
    view_set_input_callback(battery_info->view, battery_info_input_callback);

    return battery_info;
}

void battery_info_free(BatteryInfo* battery_info) {
    furi_assert(battery_info);
    view_free(battery_info->view);
    free(battery_info);
}

View* battery_info_get_view(BatteryInfo* battery_info) {
    furi_assert(battery_info);
    return battery_info->view;
}

void battery_info_set_data(BatteryInfo* battery_info, BatteryInfoModel* data) {
    furi_assert(battery_info);
    furi_assert(data);
    with_view_model(
        battery_info->view,
        BatteryInfoModel * model,
        {
            const uint8_t page = model->page;
            memcpy(model, data, sizeof(BatteryInfoModel));
            model->page = page;
        },
        true);
}
