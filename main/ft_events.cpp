#include "ft_events.h"

#include "freertos/queue.h"

namespace {

constexpr UBaseType_t kQueueLength = 24;
QueueHandle_t s_queue = nullptr;

}  // namespace

esp_err_t ft_events_init()
{
    if (s_queue != nullptr) {
        return ESP_OK;
    }
    s_queue = xQueueCreate(kQueueLength, sizeof(FtEvent));
    return s_queue != nullptr ? ESP_OK : ESP_ERR_NO_MEM;
}

bool ft_events_post(FtEventType type, uint16_t x, uint16_t y)
{
    if (s_queue == nullptr) {
        return false;
    }
    const FtEvent event = {type, x, y};
    return xQueueSend(s_queue, &event, 0) == pdTRUE;
}

bool ft_events_wait(FtEvent &event, TickType_t timeout)
{
    if (s_queue == nullptr) {
        return false;
    }
    return xQueueReceive(s_queue, &event, timeout) == pdTRUE;
}
