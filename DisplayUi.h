#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace DisplayUi {
bool begin(QueueHandle_t playbackUpdates);
void update();
}
