#pragma once

#include <cstdint>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

enum class FtEventType : uint8_t {
    TapShort,
    TapLong,
    BtnOkShort,
    BtnOkLong,
    BtnUpShort,
    BtnUpLong,
    BtnDownShort,
    BtnDownLong,
    OrientationChanged,
    TimerTick,
    SensorTick,
    SaveConfig,
};

struct FtEvent {
    FtEventType type = FtEventType::TimerTick;
    uint16_t x = 0;
    uint16_t y = 0;
};

esp_err_t ft_events_init();
bool ft_events_post(FtEventType type, uint16_t x = 0, uint16_t y = 0);
bool ft_events_wait(FtEvent &event, TickType_t timeout);
