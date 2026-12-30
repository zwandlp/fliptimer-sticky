#pragma once

#include "esp_err.h"

enum class FtSound {
    Tick,
    ModeChange,
    Start,
    Pause,
    Reset,
    Alarm,
};

esp_err_t ft_buzzer_init();
void ft_buzzer_set_muted(bool muted);
bool ft_buzzer_is_muted();
void ft_buzzer_play(FtSound sound);
void ft_buzzer_stop_alarm();
