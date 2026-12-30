#include "ft_storage.h"

#include <algorithm>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace {

constexpr char kTag[] = "ft_storage";
constexpr char kNamespace[] = "fliptimer";
constexpr uint32_t kMagic = 0x46543035U;  // "FT05"

struct StoredBlob {
    uint32_t magic;
    FtConfig cfg;
};

void sanitize(FtConfig &cfg)
{
    for (uint8_t i = 0; i < kFtFaceCount; ++i) {
        if (cfg.face_preset[i] >= kFtPresetCount) {
            cfg.face_preset[i] = i % kFtPresetCount;
        }
    }
    for (uint8_t i = 0; i < kFtPresetCount; ++i) {
        cfg.preset_minutes[i] = std::clamp<uint16_t>(
            cfg.preset_minutes[i], kFtMinMinutes, kFtMaxMinutes);
    }
    if (cfg.clock_style >= kFtStyleCount) {
        cfg.clock_style = STYLE_FLIP_CARD;
    }
}

}  // namespace

void ft_storage_set_defaults(FtConfig &cfg)
{
    cfg.face_preset[0] = PRESET_FOCUS;
    cfg.face_preset[1] = PRESET_BREAK;
    cfg.face_preset[2] = PRESET_BREW;
    cfg.face_preset[3] = PRESET_STRETCH;

    cfg.preset_minutes[PRESET_FOCUS] = 25;
    cfg.preset_minutes[PRESET_BREAK] = 5;
    cfg.preset_minutes[PRESET_BREW] = 3;
    cfg.preset_minutes[PRESET_STRETCH] = 10;
    cfg.preset_minutes[PRESET_MEAL] = 20;
    cfg.preset_minutes[PRESET_MEETING] = 30;
    cfg.clock_style = STYLE_FLIP_CARD;
    cfg.show_guide_on_boot = true;
    cfg.inverted = false;
    cfg.muted = false;
    cfg.completed_count = 0;
    cfg.completed_minutes = 0;
}

esp_err_t ft_storage_init()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(kTag, "Erasing NVS due to %s", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

esp_err_t ft_storage_load(FtConfig &cfg)
{
    ft_storage_set_defaults(cfg);

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(kTag, "No saved config yet; using defaults");
        return ESP_OK;
    }

    StoredBlob blob = {};
    size_t len = sizeof(blob);
    err = nvs_get_blob(handle, "cfg", &blob, &len);
    nvs_close(handle);

    if (err == ESP_OK && len == sizeof(blob) && blob.magic == kMagic) {
        cfg = blob.cfg;
        sanitize(cfg);
        ESP_LOGI(kTag, "Loaded config from NVS (style=%u muted=%d)",
                 cfg.clock_style, cfg.muted ? 1 : 0);
        return ESP_OK;
    }

    ESP_LOGI(kTag, "Saved config missing or upgraded; using defaults");
    return ESP_OK;
}

esp_err_t ft_storage_save(const FtConfig &cfg)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }

    StoredBlob blob = {};
    blob.magic = kMagic;
    blob.cfg = cfg;
    sanitize(blob.cfg);

    err = nvs_set_blob(handle, "cfg", &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(kTag, "Saved config to NVS");
    } else {
        ESP_LOGE(kTag, "Save config failed: %s", esp_err_to_name(err));
    }
    return err;
}
