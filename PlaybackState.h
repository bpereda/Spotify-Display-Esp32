#pragma once

#include "AppConfig.h"
#include <type_traits>

enum class ScreenState : uint8_t { Status, Idle, Track };
enum class ArtworkState : uint8_t { Missing, Loading, Ready, Failed };

// Fixed-size values can be copied safely through a FreeRTOS queue.
// Do not add String objects or owning pointers to this structure.
struct PlaybackState {
  ScreenState screen;
  ArtworkState artwork;
  bool isPlaying;
  char title[256];
  char artists[256];
  char message[128];
  uint32_t progressMs;
  uint32_t durationMs;
  uint32_t receivedAtMs;
  uint16_t artworkPixels[Config::CoverPixelCount];
};

static_assert(std::is_trivially_copyable<PlaybackState>::value,
              "PlaybackState must remain safe to copy through a queue");

inline uint32_t estimateProgressMs(const PlaybackState& state, uint32_t nowMs) {
  uint64_t progress = state.progressMs;
  if (state.isPlaying) {
    progress += uint32_t(nowMs - state.receivedAtMs);
  }
  if (state.durationMs > 0 && progress > state.durationMs) {
    progress = state.durationMs;
  }
  return uint32_t(progress);
}

inline bool shouldDownloadArtwork(bool hasUrl, bool sameUrl, bool cached,
                                  uint32_t nowMs, uint32_t lastAttemptMs) {
  if (!hasUrl || (sameUrl && cached)) return false;
  return !sameUrl || uint32_t(nowMs - lastAttemptMs) >= Config::CoverRetryMs;
}
