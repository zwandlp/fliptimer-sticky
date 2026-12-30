#include "ft_imu.h"

#include <atomic>
#include <cmath>
#include <cstdint>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ft_events.h"
#include "pin_config.h"

namespace {

constexpr char kTag[] = "ft_imu";
constexpr uint32_t kI2cClockHz = 400000;
constexpr int kI2cTimeoutMs = 100;
constexpr uint8_t kWhoAmIRegister = 0x0F;
constexpr uint8_t kExpectedWhoAmI = 0x6A;
constexpr uint8_t kCtrl1Xl = 0x10;
constexpr uint8_t kCtrl3C = 0x12;
constexpr uint8_t kOutXLXl = 0x28;
constexpr uint8_t kAccel104Hz2g = 0x40;
constexpr uint8_t kAutoIncBdu = 0x44;
constexpr float kScaleG = 0.000061F;
constexpr float kThresholdG = 0.70F;
// 8 * 100 ms = 0.8 s stability debounce to prevent accidental flips while handling.
constexpr int kStableSamples = 8;
constexpr TickType_t kPollInterval = pdMS_TO_TICKS(100);

i2c_master_dev_handle_t s_device = nullptr;
std::atomic<int> s_orientation{static_cast<int>(FtOrientation::Deg0)};
portMUX_TYPE s_accel_lock = portMUX_INITIALIZER_UNLOCKED;
float s_ax = 0.0F;
float s_ay = 0.0F;
float s_az = 0.0F;

esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(s_device, data, sizeof(data), kI2cTimeoutMs);
}

esp_err_t read_regs(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_device, &reg, 1, buf, len, kI2cTimeoutMs);
}

int16_t read_i16_le(const uint8_t *data)
{
    return static_cast<int16_t>((static_cast<uint16_t>(data[1]) << 8) | data[0]);
}

FtOrientation classify(float x, float y, float z)
{
    const float ax = std::fabs(x);
    const float ay = std::fabs(y);
    const float az = std::fabs(z);

    // Ignore flat poses (FaceUp / FaceDown) so laying it flat keeps current timer.
    if (az >= kThresholdG && az > ax && az > ay) {
        return FtOrientation::Unknown;
    }
    // Exact Seeed reTerminal Sticky calibration (from sticky_imu.cpp):
    // -X points down in normal landscape; -Y points down in portrait right.
    if (ax >= kThresholdG && ax > ay) {
        return x < 0.0F ? FtOrientation::Deg0 : FtOrientation::Deg180;
    }
    if (ay >= kThresholdG) {
        return y < 0.0F ? FtOrientation::Deg90 : FtOrientation::Deg270;
    }
    return FtOrientation::Unknown;
}

void imu_task(void *)
{
    FtOrientation candidate = FtOrientation::Unknown;
    FtOrientation stable = static_cast<FtOrientation>(s_orientation.load());
    int count = 0;
    TickType_t next_tick = xTaskGetTickCount();

    while (true) {
        uint8_t raw[6] = {};
        if (read_regs(kOutXLXl, raw, sizeof(raw)) == ESP_OK) {
            const float x = read_i16_le(raw + 0) * kScaleG;
            const float y = read_i16_le(raw + 2) * kScaleG;
            const float z = read_i16_le(raw + 4) * kScaleG;
            taskENTER_CRITICAL(&s_accel_lock);
            s_ax = x;
            s_ay = y;
            s_az = z;
            taskEXIT_CRITICAL(&s_accel_lock);

            const FtOrientation detected = classify(x, y, z);
            if (detected == FtOrientation::Unknown) {
                candidate = FtOrientation::Unknown;
                count = 0;
            } else if (detected == candidate) {
                if (count < kStableSamples) {
                    ++count;
                }
                if (count >= kStableSamples && candidate != stable) {
                    stable = candidate;
                    s_orientation.store(static_cast<int>(stable));
                    ESP_LOGI(kTag, "Orientation -> %d (ax=%.2f ay=%.2f az=%.2f)",
                             static_cast<int>(stable),
                             static_cast<double>(x),
                             static_cast<double>(y),
                             static_cast<double>(z));
                    ft_events_post(FtEventType::OrientationChanged);
                }
            } else {
                candidate = detected;
                count = 1;
            }
        }
        vTaskDelayUntil(&next_tick, kPollInterval);
    }
}

}  // namespace

esp_err_t ft_imu_init(i2c_master_bus_handle_t bus)
{
    if (bus == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_device != nullptr) {
        return ESP_OK;
    }

    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = LSM6DS3_I2C_ADDR;
    cfg.scl_speed_hz = kI2cClockHz;

    esp_err_t err = i2c_master_bus_add_device(bus, &cfg, &s_device);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t who = 0;
    err = read_regs(kWhoAmIRegister, &who, 1);
    if (err != ESP_OK || who != kExpectedWhoAmI) {
        ESP_LOGE(kTag, "Unexpected WHO_AM_I=0x%02X", who);
        i2c_master_bus_rm_device(s_device);
        s_device = nullptr;
        return err != ESP_OK ? err : ESP_ERR_NOT_FOUND;
    }

    err = write_reg(kCtrl1Xl, kAccel104Hz2g);
    if (err == ESP_OK) {
        err = write_reg(kCtrl3C, kAutoIncBdu);
    }
    if (err != ESP_OK) {
        i2c_master_bus_rm_device(s_device);
        s_device = nullptr;
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(80));
    // Read initial upright orientation right away so startup matches how it sits.
    uint8_t raw[6] = {};
    if (read_regs(kOutXLXl, raw, sizeof(raw)) == ESP_OK) {
        const float x = read_i16_le(raw + 0) * kScaleG;
        const float y = read_i16_le(raw + 2) * kScaleG;
        const float z = read_i16_le(raw + 4) * kScaleG;
        const FtOrientation init_ori = classify(x, y, z);
        if (init_ori != FtOrientation::Unknown) {
            s_orientation.store(static_cast<int>(init_ori));
        }
        ESP_LOGI(kTag, "IMU ready: initial=%d (ax=%.2f ay=%.2f az=%.2f)",
                 s_orientation.load(),
                 static_cast<double>(x),
                 static_cast<double>(y),
                 static_cast<double>(z));
    }
    return ESP_OK;
}

esp_err_t ft_imu_start()
{
    if (s_device == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    return xTaskCreate(imu_task, "ft_imu", 3072, nullptr, 4, nullptr) == pdPASS
               ? ESP_OK
               : ESP_ERR_NO_MEM;
}

FtOrientation ft_imu_get_orientation()
{
    return static_cast<FtOrientation>(s_orientation.load());
}

void ft_imu_get_accel(float &x_g, float &y_g, float &z_g)
{
    taskENTER_CRITICAL(&s_accel_lock);
    x_g = s_ax;
    y_g = s_ay;
    z_g = s_az;
    taskEXIT_CRITICAL(&s_accel_lock);
}
