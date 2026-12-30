#include "ft_buzzer.h"

#include <atomic>
#include <cstdint>

#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "pin_config.h"

namespace {

constexpr char kTag[] = "ft_buzzer";
constexpr uint32_t kDutyHalf = 512;  // 10-bit resolution (0..1023)

QueueHandle_t s_sound_queue = nullptr;
std::atomic<bool> s_muted{false};
std::atomic<bool> s_cancel_alarm{false};
bool s_ready = false;

void set_tone(uint32_t freq_hz)
{
    if (!s_ready) {
        return;
    }
    if (freq_hz == 0) {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
        return;
    }
    ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, freq_hz);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, kDutyHalf);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void play_beep(uint32_t freq_hz, uint32_t duration_ms, uint32_t gap_ms = 0)
{
    set_tone(freq_hz);
    vTaskDelay(pdMS_TO_TICKS(duration_ms));
    set_tone(0);
    if (gap_ms > 0) {
        vTaskDelay(pdMS_TO_TICKS(gap_ms));
    }
}

void buzzer_task(void *)
{
    FtSound sound;
    while (true) {
        if (xQueueReceive(s_sound_queue, &sound, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (s_muted.load()) {
            continue;
        }
        switch (sound) {
        case FtSound::Tick:
            play_beep(1800, 22);
            break;
        case FtSound::ModeChange:
            play_beep(1320, 40, 35);
            play_beep(1760, 50);
            break;
        case FtSound::Start:
            play_beep(880, 55, 35);
            play_beep(1320, 75);
            break;
        case FtSound::Pause:
            play_beep(660, 80);
            break;
        case FtSound::Reset:
            play_beep(520, 50, 30);
            play_beep(440, 70);
            break;
        case FtSound::Alarm:
            s_cancel_alarm.store(false);
            for (int round = 0; round < 3 && !s_cancel_alarm.load(); ++round) {
                play_beep(1047, 110, 70);
                if (s_cancel_alarm.load()) break;
                play_beep(1319, 110, 70);
                if (s_cancel_alarm.load()) break;
                play_beep(1568, 200, 260);
            }
            set_tone(0);
            break;
        }
    }
}

}  // namespace

esp_err_t ft_buzzer_init()
{
    if (s_ready) {
        return ESP_OK;
    }

    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.timer_num = LEDC_TIMER_0;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.freq_hz = 2000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), kTag, "timer config");

    ledc_channel_config_t channel = {};
    channel.gpio_num = PIN_BUZZER;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    channel.duty = 0;
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel), kTag, "channel config");

    s_sound_queue = xQueueCreate(8, sizeof(FtSound));
    if (s_sound_queue == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    s_ready = true;
    if (xTaskCreate(buzzer_task, "ft_buzzer", 2560, nullptr, 3, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(kTag, "Buzzer ready on GPIO%d", PIN_BUZZER);
    return ESP_OK;
}

void ft_buzzer_set_muted(bool muted)
{
    s_muted.store(muted);
    if (muted) {
        ft_buzzer_stop_alarm();
    }
}

bool ft_buzzer_is_muted()
{
    return s_muted.load();
}

void ft_buzzer_play(FtSound sound)
{
    if (!s_ready || s_sound_queue == nullptr || s_muted.load()) {
        return;
    }
    xQueueSend(s_sound_queue, &sound, 0);
}

void ft_buzzer_stop_alarm()
{
    s_cancel_alarm.store(true);
    set_tone(0);
}
