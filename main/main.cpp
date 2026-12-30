#include <algorithm>
#include <cstdint>

#include "board.h"
#include "canvas.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "ft_buttons.h"
#include "ft_buzzer.h"
#include "ft_events.h"
#include "ft_imu.h"
#include "ft_storage.h"
#include "ft_touch.h"
#include "ft_ui.h"
#include "sticky_battery.h"
#include "sticky_display.h"
#include "sticky_sht40.h"

namespace {

constexpr char kTag[] = "flip_timer";
constexpr int64_t kSecondUs = 1000 * 1000LL;
constexpr int64_t kSensorPeriodUs = 60 * 1000 * 1000LL;
constexpr int64_t kSaveDelayUs = 3 * 1000 * 1000LL;
constexpr TickType_t kIdleStandbyWait = pdMS_TO_TICKS(1500);

FtConfig s_cfg;
FtUiState s_ui;
esp_timer_handle_t s_tick_timer = nullptr;
esp_timer_handle_t s_sensor_timer = nullptr;
esp_timer_handle_t s_save_timer = nullptr;
bool s_save_pending = false;

void tick_cb(void *)
{
    ft_events_post(FtEventType::TimerTick);
}

void sensor_cb(void *)
{
    ft_events_post(FtEventType::SensorTick);
}

void schedule_nvs_save()
{
    if (s_save_timer == nullptr) return;
    esp_timer_stop(s_save_timer);
    esp_timer_start_once(s_save_timer, kSaveDelayUs);
    s_save_pending = true;
}

void save_cb(void *)
{
    ft_events_post(FtEventType::SaveConfig);
}

void read_sensors()
{
    Sht40Reading env = {};
    if (sticky_sht40_read(env) == ESP_OK) {
        s_ui.env_valid = true;
        s_ui.temperature_c = env.temperature_c;
        s_ui.humidity_pct = env.humidity_percent;
    }
    BatteryReading bat = {};
    if (sticky_battery_read(bat) == ESP_OK) {
        s_ui.battery_valid = true;
        s_ui.battery_pct = bat.percent;
    }
}

uint8_t orientation_to_face(FtOrientation ori)
{
    const int idx = static_cast<int>(ori);
    if (idx < 0 || idx >= kFtFaceCount) return 0;
    return static_cast<uint8_t>(idx);
}

void load_face_preset(FtOrientation ori)
{
    const uint8_t face = orientation_to_face(ori);
    const uint8_t preset = s_cfg.face_preset[face];
    s_ui.orientation = ori;
    s_ui.preset_id = preset;
    s_ui.clock_style = s_cfg.clock_style;
    s_ui.show_guide_on_boot = s_cfg.show_guide_on_boot;
    s_ui.inverted = s_cfg.inverted;
    s_ui.preset_minutes = s_cfg.preset_minutes[preset];
    s_ui.completed_count = s_cfg.completed_count;
    s_ui.completed_minutes = s_cfg.completed_minutes;
    s_ui.total_sec = static_cast<uint32_t>(s_ui.preset_minutes) * 60U;
    s_ui.remaining_sec = s_ui.total_sec;
    s_ui.run_state = FtRunState::Idle;
    s_ui.muted = s_cfg.muted;
}

void cycle_clock_style()
{
    const uint8_t next = static_cast<uint8_t>((s_cfg.clock_style + 1U) % kFtStyleCount);
    s_cfg.clock_style = next;
    s_ui.clock_style = next;
    schedule_nvs_save();
    ft_buzzer_play(FtSound::ModeChange);
    ESP_LOGI(kTag, "Clock style -> %s (%u)", ft_style_name(next), next);
}

void start_countdown()
{
    if (s_ui.remaining_sec == 0) {
        s_ui.remaining_sec = s_ui.total_sec;
    }
    s_ui.run_state = FtRunState::Running;
    esp_timer_stop(s_tick_timer);
    esp_timer_start_periodic(s_tick_timer, kSecondUs);
    ft_buzzer_play(FtSound::Start);
}

void pause_countdown()
{
    esp_timer_stop(s_tick_timer);
    s_ui.run_state = FtRunState::Paused;
    ft_buzzer_play(FtSound::Pause);
}

void reset_countdown(bool play_sound = true)
{
    esp_timer_stop(s_tick_timer);
    ft_buzzer_stop_alarm();
    s_ui.total_sec = static_cast<uint32_t>(s_ui.preset_minutes) * 60U;
    s_ui.remaining_sec = s_ui.total_sec;
    s_ui.run_state = FtRunState::Idle;
    if (play_sound) {
        ft_buzzer_play(FtSound::Reset);
    }
}

void cycle_current_face_preset()
{
    esp_timer_stop(s_tick_timer);
    ft_buzzer_stop_alarm();
    const uint8_t face = orientation_to_face(s_ui.orientation);
    const uint8_t next = static_cast<uint8_t>((s_cfg.face_preset[face] + 1U) % kFtPresetCount);
    s_cfg.face_preset[face] = next;
    load_face_preset(s_ui.orientation);
    schedule_nvs_save();
    ft_buzzer_play(FtSound::ModeChange);
    ESP_LOGI(kTag, "Face %u -> preset %s (%um)", face, ft_preset_name(next), s_ui.preset_minutes);
}

void adjust_minutes(int delta_min)
{
    const uint8_t preset = s_ui.preset_id;
    const int new_min = std::clamp<int>(
        static_cast<int>(s_cfg.preset_minutes[preset]) + delta_min,
        kFtMinMinutes, kFtMaxMinutes);
    if (new_min == static_cast<int>(s_cfg.preset_minutes[preset])) {
        return;
    }
    const int actual_delta_sec = (new_min - static_cast<int>(s_cfg.preset_minutes[preset])) * 60;
    s_cfg.preset_minutes[preset] = static_cast<uint16_t>(new_min);
    s_ui.preset_minutes = static_cast<uint16_t>(new_min);

    if (s_ui.run_state == FtRunState::Idle || s_ui.run_state == FtRunState::Done) {
        ft_buzzer_stop_alarm();
        s_ui.total_sec = static_cast<uint32_t>(new_min) * 60U;
        s_ui.remaining_sec = s_ui.total_sec;
        s_ui.run_state = FtRunState::Idle;
    } else {
        const int64_t rem = static_cast<int64_t>(s_ui.remaining_sec) + actual_delta_sec;
        const int64_t tot = static_cast<int64_t>(s_ui.total_sec) + actual_delta_sec;
        s_ui.remaining_sec = static_cast<uint32_t>(std::max<int64_t>(1, rem));
        s_ui.total_sec = static_cast<uint32_t>(std::max<int64_t>(s_ui.remaining_sec, tot));
    }
    schedule_nvs_save();
    ft_buzzer_play(FtSound::Tick);
    ESP_LOGI(kTag, "Preset %s duration -> %d min", ft_preset_name(preset), new_min);
}

void paint(Canvas &canvas, bool full_refresh)
{
    ft_ui_render(canvas, s_ui);
    const esp_err_t err = full_refresh
                              ? sticky_display_refresh_monochrome()
                              : sticky_display_refresh_partial();
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "Display refresh failed: %s", esp_err_to_name(err));
    }
}

void handle_toggle_action()
{
    if (s_ui.run_state == FtRunState::Done) {
        reset_countdown(false);
        ft_buzzer_play(FtSound::Tick);
    } else if (s_ui.run_state == FtRunState::Running) {
        pause_countdown();
    } else {
        start_countdown();
    }
}

}  // namespace

extern "C" void app_main()
{
    esp_log_level_set("gpio", ESP_LOG_WARN);
    ESP_LOGI(kTag, "Starting FlipTimer v1.0 for reTerminal Sticky");

    ESP_ERROR_CHECK(board_init());
    ESP_ERROR_CHECK(ft_storage_init());
    ft_storage_load(s_cfg);

    if (sticky_sht40_init(board_sensor_i2c_bus()) != ESP_OK) {
        ESP_LOGW(kTag, "SHT40 unavailable");
    }
    ESP_ERROR_CHECK(sticky_display_init());
    if (sticky_battery_init(board_sensor_i2c_bus()) != ESP_OK) {
        ESP_LOGW(kTag, "BQ27220 unavailable");
    }
    ESP_ERROR_CHECK(ft_events_init());
    if (ft_buzzer_init() != ESP_OK) {
        ESP_LOGW(kTag, "Buzzer unavailable");
    }
    ft_buzzer_set_muted(s_cfg.muted);
    ESP_ERROR_CHECK(ft_buttons_init());
    if (ft_touch_init() != ESP_OK) {
        ESP_LOGW(kTag, "Touch unavailable (buttons still work)");
    }
    if (ft_imu_init(board_sensor_i2c_bus()) != ESP_OK) {
        ESP_LOGW(kTag, "IMU unavailable (staying on 0 deg)");
    }

    const esp_timer_create_args_t tick_args = {tick_cb, nullptr, ESP_TIMER_TASK, "ft_tick", true};
    const esp_timer_create_args_t sensor_args = {sensor_cb, nullptr, ESP_TIMER_TASK, "ft_sensor", true};
    const esp_timer_create_args_t save_args = {save_cb, nullptr, ESP_TIMER_TASK, "ft_save", true};
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &s_tick_timer));
    ESP_ERROR_CHECK(esp_timer_create(&sensor_args, &s_sensor_timer));
    ESP_ERROR_CHECK(esp_timer_create(&save_args, &s_save_timer));

    Canvas *canvas = sticky_display_canvas();
    ESP_ERROR_CHECK(canvas != nullptr ? ESP_OK : ESP_ERR_INVALID_STATE);

    read_sensors();
    load_face_preset(ft_imu_get_orientation());
    s_ui.show_guide = s_cfg.show_guide_on_boot;
    paint(*canvas, true);

    esp_timer_start_periodic(s_sensor_timer, kSensorPeriodUs);
    ft_imu_start();

    while (true) {
        FtEvent ev = {};
        if (!ft_events_wait(ev, kIdleStandbyWait)) {
            if (s_ui.run_state != FtRunState::Running) {
                sticky_display_standby();
            }
            continue;
        }

        bool need_paint = false;
        bool need_full = false;

        switch (ev.type) {
        case FtEventType::OrientationChanged: {
            const FtOrientation next_ori = ft_imu_get_orientation();
            if (next_ori != FtOrientation::Unknown && next_ori != s_ui.orientation) {
                if (s_ui.show_guide || s_ui.run_state == FtRunState::Running) {
                    // Scheme A: while running (or reading help), ONLY rotate the screen
                    // so active countdown progress is never accidentally wiped!
                    s_ui.orientation = next_ori;
                } else {
                    esp_timer_stop(s_tick_timer);
                    ft_buzzer_stop_alarm();
                    load_face_preset(next_ori);
                    ft_buzzer_play(FtSound::Tick);
                }
                need_paint = true;
                need_full = true;
            }
            break;
        }

        case FtEventType::TapShort: {
            const FtHitZone zone = ft_ui_hit_test(s_ui.orientation, s_ui.show_guide, ev.x, ev.y);
            if (s_ui.show_guide) {
                if (zone == FtHitZone::GuideClose) {
                    s_ui.show_guide = false;
                    ft_buzzer_play(FtSound::Tick);
                    need_paint = true;
                    need_full = true;
                } else if (zone == FtHitZone::GuideNoMore) {
                    s_cfg.show_guide_on_boot = !s_cfg.show_guide_on_boot;
                    s_ui.show_guide_on_boot = s_cfg.show_guide_on_boot;
                    s_ui.show_guide = false;
                    schedule_nvs_save();
                    ft_buzzer_play(FtSound::ModeChange);
                    need_paint = true;
                    need_full = true;
                }
                break;
            }
            if (zone == FtHitZone::MuteBadge) {
                s_cfg.muted = !s_cfg.muted;
                s_ui.muted = s_cfg.muted;
                ft_buzzer_set_muted(s_cfg.muted);
                schedule_nvs_save();
                if (!s_cfg.muted) {
                    ft_buzzer_play(FtSound::Tick);
                }
                need_paint = true;
                need_full = false;
            } else if (zone == FtHitZone::InvertBadge) {
                s_cfg.inverted = !s_cfg.inverted;
                s_ui.inverted = s_cfg.inverted;
                schedule_nvs_save();
                ft_buzzer_play(FtSound::Tick);
                need_paint = true;
                need_full = true;
            } else if (zone == FtHitZone::HelpIcon) {
                s_ui.show_guide = true;
                ft_buzzer_play(FtSound::Tick);
                need_paint = true;
                need_full = true;
            } else if (zone == FtHitZone::StyleBadge) {
                cycle_clock_style();
                need_paint = true;
                need_full = true;
            } else if (zone == FtHitZone::ModeBadge &&
                       s_ui.run_state != FtRunState::Running &&
                       s_ui.run_state != FtRunState::Done) {
                cycle_current_face_preset();
                need_paint = true;
                need_full = true;
            } else {
                const bool was_done = (s_ui.run_state == FtRunState::Done);
                handle_toggle_action();
                need_paint = true;
                need_full = was_done;
            }
            break;
        }

        case FtEventType::TapLong:
            if (!s_ui.show_guide) {
                reset_countdown(true);
                need_paint = true;
                need_full = false;
            }
            break;

        case FtEventType::BtnOkShort: {
            if (s_ui.show_guide) {
                s_ui.show_guide = false;
                ft_buzzer_play(FtSound::Tick);
                need_paint = true;
                need_full = true;
                break;
            }
            const bool was_done = (s_ui.run_state == FtRunState::Done);
            handle_toggle_action();
            need_paint = true;
            need_full = was_done;
            break;
        }

        case FtEventType::BtnOkLong:
            if (!s_ui.show_guide) {
                cycle_current_face_preset();
                need_paint = true;
                need_full = true;
            }
            break;

        case FtEventType::BtnUpShort:
            if (!s_ui.show_guide) {
                adjust_minutes(+1);
                need_paint = true;
            }
            break;

        case FtEventType::BtnUpLong:
            if (!s_ui.show_guide) {
                adjust_minutes(+5);
                need_paint = true;
            }
            break;

        case FtEventType::BtnDownShort:
            if (s_ui.show_guide) {
                s_cfg.show_guide_on_boot = !s_cfg.show_guide_on_boot;
                s_ui.show_guide_on_boot = s_cfg.show_guide_on_boot;
                s_ui.show_guide = false;
                schedule_nvs_save();
                ft_buzzer_play(FtSound::ModeChange);
                need_paint = true;
                need_full = true;
                break;
            }
            adjust_minutes(-1);
            need_paint = true;
            break;

        case FtEventType::BtnDownLong:
            if (!s_ui.show_guide) {
                adjust_minutes(-5);
                need_paint = true;
            }
            break;

        case FtEventType::TimerTick:
            if (s_ui.run_state == FtRunState::Running) {
                if (s_ui.remaining_sec > 1U) {
                    --s_ui.remaining_sec;
                    if (!s_ui.show_guide) {
                        need_paint = true;
                        need_full = false;
                    }
                } else {
                    s_ui.remaining_sec = 0U;
                    esp_timer_stop(s_tick_timer);
                    s_ui.run_state = FtRunState::Done;
                    s_ui.show_guide = false;
                    ++s_cfg.completed_count;
                    s_cfg.completed_minutes += s_ui.preset_minutes;
                    s_ui.completed_count = s_cfg.completed_count;
                    s_ui.completed_minutes = s_cfg.completed_minutes;
                    schedule_nvs_save();
                    ft_buzzer_play(FtSound::Alarm);
                    need_paint = true;
                    need_full = true;
                }
            }
            break;

        case FtEventType::SensorTick:
            read_sensors();
            if (!s_ui.show_guide) {
                need_paint = true;
                need_full = false;
            }
            break;

        case FtEventType::SaveConfig:
            if (s_save_pending) {
                s_save_pending = false;
                ft_storage_save(s_cfg);
            }
            break;
        }

        if (need_paint) {
            paint(*canvas, need_full);
        }
    }
}
