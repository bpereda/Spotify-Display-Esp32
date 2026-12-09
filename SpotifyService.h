#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace SpotifyService {
bool begin(QueueHandle_t playbackUpdates);
}
