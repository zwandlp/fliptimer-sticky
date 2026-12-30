#pragma once

#include <cstdint>

#include "esp_err.h"

constexpr uint8_t kFtFaceCount = 4;
constexpr uint8_t kFtPresetCount = 6;
constexpr uint8_t kFtStyleCount = 3;
constexpr uint16_t kFtMinMinutes = 1;
constexpr uint16_t kFtMaxMinutes = 180;

enum FtPresetId : uint8_t {
    PRESET_FOCUS = 0,
    PRESET_BREAK = 1,
    PRESET_BREW = 2,
    PRESET_STRETCH = 3,
    PRESET_MEAL = 4,
    PRESET_MEETING = 5,
};

enum FtClockStyle : uint8_t {
    STYLE_FLIP_CARD = 0,  // Retro black rounded flip-clock cards + center seam
    STYLE_DIN_CLEAN = 1,  // Clean industrial DIN bold on white
    STYLE_SERIF = 2,      // Classic editorial serif on white
};

struct FtConfig {
    uint8_t face_preset[kFtFaceCount];
    uint16_t preset_minutes[kFtPresetCount];
    uint8_t clock_style;
    bool show_guide_on_boot;
    bool inverted;
    bool muted;
    uint32_t completed_count;
    uint32_t completed_minutes;
};

void ft_storage_set_defaults(FtConfig &cfg);
esp_err_t ft_storage_init();
esp_err_t ft_storage_load(FtConfig &cfg);
esp_err_t ft_storage_save(const FtConfig &cfg);
