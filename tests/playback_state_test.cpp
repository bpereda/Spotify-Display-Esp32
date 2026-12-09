#include "../PlaybackState.h"
#include <cassert>
#include <iostream>

int main() {
  PlaybackState state{};
  state.durationMs = 180000;
  state.progressMs = 10000;
  state.receivedAtMs = 100;
  state.isPlaying = true;
  assert(estimateProgressMs(state, 2100) == 12000);
  state.isPlaying = false;
  assert(estimateProgressMs(state, 2100) == 10000);
  state.isPlaying = true;
  assert(estimateProgressMs(state, 200100) == 180000);
  state.receivedAtMs = UINT32_MAX - 99;
  assert(estimateProgressMs(state, 100) == 10200);
  assert(!shouldDownloadArtwork(false, false, false, 0, 0));
  assert(shouldDownloadArtwork(true, false, false, 0, 0));
  assert(!shouldDownloadArtwork(true, true, true, 99999, 0));
  assert(!shouldDownloadArtwork(true, true, false, 29999, 0));
  assert(shouldDownloadArtwork(true, true, false, 30000, 0));
  assert(shouldDownloadArtwork(true, true, false, 10000, UINT32_MAX - 19999));
  std::cout << "Passed: playback clock, pause, duration clamp, millis rollover, artwork retry/cache.\n";
}
