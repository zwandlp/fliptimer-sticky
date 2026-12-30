#include "ft_touch.h"

#include <algorithm>
#include <cstdint>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ft_events.h"
#include "gt911.h"
#include "pin_config.h"

namespace {

constexpr char kTag[] = "ft_touch";
constexpr uint16_t kDisplayWidth = 800;
constexpr uint16_t kDisplayHeight = 480;
constexpr uint16_t kPortraitWidth = 480;
constexpr uint16_t kPortraitHeight = 800;
constexpr int64_t kLongPressUs = 800 * 1000LL;
constexpr TickType_t kPollInterval = pdMS_TO_TICKS(35);

i2c_master_bus_handle_t s_touch_bus = nullptr;
GT911 s_gt911;

uint16_t scale_coord(uint16_t value, uint16_t src_max, uint16_t dst_max)
{
    const uint16_t clamped = std::min(value, src_max);
    return static_cast<uint16_t>(
        (static_cast<uint32_t>(clamped) * dst_max + src_max / 2U) / src_max);
}

// Exact verified transform from Seeed's sticky_touch.cpp
void transform_touch(uint16_t tx, uint16_t ty, uint16_t &dx, uint16_t &dy)
{
    const uint16_t px = scale_coord(tx, kDisplayWidth, kPortraitWidth - 1U);
    const uint16_t my = std::min(ty, kDisplayHeight);
    const uint16_t py = scale_coord(kDisplayHeight - my, kDisplayHeight, kPortraitHeight - 1U);
    const uint16_t fx = kDisplayWidth - py - 1U;
    const uint16_t fy = px;
    dx = kDisplayWidth - fx - 1U;
    dy = kDisplayHeight - fy - 1U;
}

void touch_task(void *)
{
    bool touching = false;
    bool long_fired = false;
    int64_t down_us = 0;
    uint16_t down_x = 0;
    uint16_t down_y = 0;
    TickType_t next_tick = xTaskGetTickCount();

    while (true) {
        GTPoint pt = {};
        const int8_t count = s_gt911.read_points(&pt, 1);
        if (count == GT911::kNoUpdate) {
            if (touching && !long_fired && (esp_timer_get_time() - down_us) >= kLongPressUs) {
                long_fired = true;
                ft_events_post(FtEventType::TapLong, down_x, down_y);
            }
        } else if (count > 0) {
            uint16_t dx = 0;
            uint16_t dy = 0;
            transform_touch(pt.x, pt.y, dx, dy);
            if (!touching) {
                touching = true;
                long_fired = false;
                down_us = esp_timer_get_time();
                down_x = dx;
                down_y = dy;
            } else if (!long_fired && (esp_timer_get_time() - down_us) >= kLongPressUs) {
                long_fired = true;
                ft_events_post(FtEventType::TapLong, down_x, down_y);
            }
        } else if (count == 0 && touching) {
            touching = false;
            if (!long_fired) {
                ft_events_post(FtEventType::TapShort, down_x, down_y);
            }
        } else if (count < 0) {
            touching = false;
        }
        vTaskDelayUntil(&next_tick, kPollInterval);
    }
}

}  // namespace

esp_err_t ft_touch_init()
{
    gpio_config_t pwr = {};
    pwr.pin_bit_mask = 1ULL << PIN_TOUCH_EN;
    pwr.mode = GPIO_MODE_OUTPUT;
    esp_err_t err = gpio_config(&pwr);
    if (err != ESP_OK) return err;
    err = gpio_set_level(static_cast<gpio_num_t>(PIN_TOUCH_EN), 1);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(250));

    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = static_cast<gpio_num_t>(PIN_TOUCH_SDA);
    bus_cfg.scl_io_num = static_cast<gpio_num_t>(PIN_TOUCH_SCL);
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = 1;
    err = i2c_new_master_bus(&bus_cfg, &s_touch_bus);
    if (err != ESP_OK) return err;

    if (!s_gt911.begin(PIN_TOUCH_INT, PIN_TOUCH_RST, kDisplayWidth, kDisplayHeight, s_touch_bus)) {
        ESP_LOGE(kTag, "GT911 init failed");
        s_gt911.deinit();
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "GT911 touch ready (addr=0x%02X)", s_gt911.address());
    return xTaskCreate(touch_task, "ft_touch", 4096, nullptr, 5, nullptr) == pdPASS
               ? ESP_OK
               : ESP_ERR_NO_MEM;
}
