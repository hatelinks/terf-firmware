#pragma once

#include <gui/view.h>

typedef struct BatteryInfo BatteryInfo;

typedef struct {
    float vbus_voltage;
    float gauge_voltage;
    float gauge_current;
    float gauge_temperature;
    float charge_voltage_limit;
    uint8_t charge;
    uint8_t health;
    /* Details page */
    uint8_t page;
    uint32_t cycles;
    uint32_t time_to_empty_min;
    uint32_t time_to_full_min;
    int32_t avg_power_mw;
    float chip_temperature;
    uint32_t cpu_mhz;
    bool overheat;
} BatteryInfoModel;

BatteryInfo* battery_info_alloc(void);

void battery_info_free(BatteryInfo* battery_info);

View* battery_info_get_view(BatteryInfo* battery_info);

void battery_info_set_data(BatteryInfo* battery_info, BatteryInfoModel* data);
