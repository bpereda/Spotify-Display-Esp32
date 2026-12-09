#include "AppConfig.h"
#include "DisplayUi.h"
#include "PlaybackState.h"
#include "SpotifyService.h"

namespace {
void stopWithError(const char* message) {
  Serial.println(message);
  while (true) delay(1000);
}
}

void setup() {
  Serial.begin(Config::SerialBaud);
  delay(1000);
  Serial.printf("Spotify Display. Free heap: %u\n",
                (unsigned)ESP.getFreeHeap());

  QueueHandle_t updates = xQueueCreate(1, sizeof(PlaybackState));
  if (!updates) stopWithError("Could not allocate playback queue.");
  if (!DisplayUi::begin(updates)) stopWithError("Could not initialize display.");
  if (!SpotifyService::begin(updates)) stopWithError("Could not start Spotify task.");
}

void loop() {
  DisplayUi::update();
  delay(5);
}
