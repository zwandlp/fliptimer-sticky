#pragma once

#include <cstdint>

#include "ft_imu.h"
#include "ft_storage.h"

class Canvas;

enum class FtRunState : uint8_t {
    Idle = 0,
    Running,
    Paused,
    Done,
};

enum class FtHitZone : uint8_t {
    Main = 0,     // Start / Pause / Stop alarm
    ModeBadge,    // Top-left mode pill -> cycle scenario
    StyleBadge,   // Top style pill -> cycle digit skin
    MuteBadge,    // Mute toggle '音' / '静'
    InvertBadge,  // Global display invert toggle '反'
    HelpIcon,     // Top '?' icon -> open guide/help page
    GuideClose,   // Guide page: enter timer
    GuideNoMore,  // Guide page: toggle don't show on boot & enter timer
};

struct FtUiState {
    FtOrientation orientation = FtOrientation::Deg0;
    uint8_t preset_id = PRESET_FOCUS;
    uint8_t clock_style = STYLE_FLIP_CARD;
    bool show_guide = false;
    bool show_guide_on_boot = true;
    bool inverted = false;
    FtRunState run_state = FtRunState::Idle;
    uint32_t remaining_sec = 25 * 60;
    uint32_t total_sec = 25 * 60;
    uint16_t preset_minutes = 25;
    uint32_t completed_count = 0;
    uint32_t completed_minutes = 0;
    bool muted = false;
    bool env_valid = false;
    float temperature_c = 0.0F;
    float humidity_pct = 0.0F;
    bool battery_valid = false;
    int battery_pct = 0;
};

const char *ft_preset_name(uint8_t preset_id);
const char *ft_preset_tag(uint8_t preset_id);
const char *ft_style_name(uint8_t style_id);
void ft_ui_render(Canvas &canvas, const FtUiState &state);
FtHitZone ft_ui_hit_test(FtOrientation ori, bool show_guide, uint16_t phys_x, uint16_t phys_y);
