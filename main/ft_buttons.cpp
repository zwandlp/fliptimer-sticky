#include "ft_buttons.h"

#include <atomic>
#include <cstdint>

#include "button_gpio.h"
#include "driver/gpio.h"
#include "ft_events.h"
#include "iot_button.h"
#include "pin_config.h"

namespace {

constexpr uint16_t kShortPressMs = 150;
constexpr uint16_t kLongPressMs = 850;

button_handle_t s_btn_ok = nullptr;
button_handle_t s_btn_up = nullptr;
button_handle_t s_btn_down = nullptr;
std::atomic<bool> s_ok_armed{false};
std::atomic<bool> s_ok_press_allowed{false};
std::atomic<bool> s_ok_long_fired{false};
std::atomic<bool> s_up_long_fired{false};
std::atomic<bool> s_down_long_fired{false};

void ok_down_cb(void *, void *)
{
    s_ok_press_allowed.store(s_ok_armed.load());
    s_ok_long_fired.store(false);
}

void ok_up_cb(void *, void *)
{
    s_ok_armed.store(true);
}

void ok_click_cb(void *, void *)
{
    if (!s_ok_press_allowed.load() || s_ok_long_fired.load()) {
        return;
    }
    ft_events_post(FtEventType::BtnOkShort);
}

void ok_long_cb(void *, void *)
{
    if (!s_ok_press_allowed.load()) {
        return;
    }
    s_ok_long_fired.store(true);
    ft_events_post(FtEventType::BtnOkLong);
}

void up_down_cb(void *, void *)
{
    s_up_long_fired.store(false);
}

void up_click_cb(void *, void *)
{
    if (s_up_long_fired.load()) {
        return;
    }
    ft_events_post(FtEventType::BtnUpShort);
}

void up_long_cb(void *, void *)
{
    s_up_long_fired.store(true);
    ft_events_post(FtEventType::BtnUpLong);
}

void down_down_cb(void *, void *)
{
    s_down_long_fired.store(false);
}

void down_click_cb(void *, void *)
{
    if (s_down_long_fired.load()) {
        return;
    }
    ft_events_post(FtEventType::BtnDownShort);
}

void down_long_cb(void *, void *)
{
    s_down_long_fired.store(true);
    ft_events_post(FtEventType::BtnDownLong);
}

esp_err_t make_button(int gpio, button_handle_t *handle)
{
    button_config_t cfg = {};
    cfg.short_press_time = kShortPressMs;
    cfg.long_press_time = kLongPressMs;

    button_gpio_config_t gpio_cfg = {};
    gpio_cfg.gpio_num = gpio;
    gpio_cfg.active_level = 0;
    gpio_cfg.enable_power_save = false;
    gpio_cfg.disable_pull = false;

    return iot_button_new_gpio_device(&cfg, &gpio_cfg, handle);
}

}  // namespace

esp_err_t ft_buttons_init()
{
    const bool ok_released = gpio_get_level(static_cast<gpio_num_t>(PIN_BTN_OK)) != 0;
    s_ok_armed.store(ok_released);
    s_ok_press_allowed.store(ok_released);

    esp_err_t err = make_button(PIN_BTN_OK, &s_btn_ok);
    if (err != ESP_OK) return err;
    iot_button_register_cb(s_btn_ok, BUTTON_PRESS_DOWN, nullptr, ok_down_cb, nullptr);
    iot_button_register_cb(s_btn_ok, BUTTON_PRESS_UP, nullptr, ok_up_cb, nullptr);
    iot_button_register_cb(s_btn_ok, BUTTON_SINGLE_CLICK, nullptr, ok_click_cb, nullptr);
    iot_button_register_cb(s_btn_ok, BUTTON_LONG_PRESS_START, nullptr, ok_long_cb, nullptr);

    err = make_button(PIN_BTN_UP, &s_btn_up);
    if (err != ESP_OK) return err;
    iot_button_register_cb(s_btn_up, BUTTON_PRESS_DOWN, nullptr, up_down_cb, nullptr);
    iot_button_register_cb(s_btn_up, BUTTON_SINGLE_CLICK, nullptr, up_click_cb, nullptr);
    iot_button_register_cb(s_btn_up, BUTTON_LONG_PRESS_START, nullptr, up_long_cb, nullptr);

    err = make_button(PIN_BTN_DOWN, &s_btn_down);
    if (err != ESP_OK) return err;
    iot_button_register_cb(s_btn_down, BUTTON_PRESS_DOWN, nullptr, down_down_cb, nullptr);
    iot_button_register_cb(s_btn_down, BUTTON_SINGLE_CLICK, nullptr, down_click_cb, nullptr);
    iot_button_register_cb(s_btn_down, BUTTON_LONG_PRESS_START, nullptr, down_long_cb, nullptr);

    return ESP_OK;
}
