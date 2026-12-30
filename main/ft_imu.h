#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

// Upright physical orientations. Flat (FaceUp / FaceDown) is intentionally
// ignored so laying Sticky on a desk keeps the current timer face intact.
enum class FtOrientation : int8_t {
    Unknown = -1,
    Deg0 = 0,    // Normal landscape (ArrowDown in Seeed calibration)
    Deg90 = 1,   // Portrait 90°     (ArrowRight)
    Deg180 = 2,  // Upside-down land (ArrowUp)
    Deg270 = 3,  // Portrait 270°    (ArrowLeft)
};

esp_err_t ft_imu_init(i2c_master_bus_handle_t bus);
esp_err_t ft_imu_start();
FtOrientation ft_imu_get_orientation();
void ft_imu_get_accel(float &x_g, float &y_g, float &z_g);
