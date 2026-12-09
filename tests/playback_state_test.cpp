#include "../PlaybackState.h"
#include <cstdlib>
#include <iostream>

namespace {
int assertions = 0;

void expect(bool condition, const char* description) {
  ++assertions;
  if (!condition) {
    std::cerr << "FAIL: " << description << '\n';
    std::exit(EXIT_FAILURE);
  }
}

void testPlaybackClock() {
  PlaybackState state{};
  state.durationMs = 180000;
  state.progressMs = 10000;
  state.receivedAtMs = 100;
  state.isPlaying = true;

  expect(estimateProgressMs(state, 100) == 10000,
         "A fresh response keeps Spotify's position");
  expect(estimateProgressMs(state, 2100) == 12000,
         "Playing advances using elapsed local time");
  state.isPlaying = false;
  expect(estimateProgressMs(state, 2100) == 10000,
         "Paused playback does not advance");
  state.isPlaying = true;
  expect(estimateProgressMs(state, 170100) == 180000,
         "Position can reach the exact track duration");
  expect(estimateProgressMs(state, 200100) == 180000,
         "Position cannot advance beyond the track duration");
  state.durationMs = 0;
  expect(estimateProgressMs(state, 2100) == 12000,
         "An unknown duration does not clamp the position to zero");
  state.durationMs = 180000;
  state.receivedAtMs = UINT32_MAX - 99;
  expect(estimateProgressMs(state, 100) == 10200,
         "The clock works across millis rollover");
  state.isPlaying = false;
  state.progressMs = 200000;
  expect(estimateProgressMs(state, 100) == 180000,
         "An out-of-range paused position is also clamped");
}

void testArtworkDownloads() {
  expect(!shouldDownloadArtwork(false, false, false, 0, 0),
         "Missing artwork never starts a download");
  expect(!shouldDownloadArtwork(false, true, true, 60000, 0),
         "No URL wins over a previously cached image");
  expect(shouldDownloadArtwork(true, false, false, 0, 0),
         "The first artwork URL downloads immediately");
  expect(shouldDownloadArtwork(true, false, true, 1, 0),
         "A changed album downloads even when the old album is cached");
  expect(!shouldDownloadArtwork(true, true, true, 60000, 0),
         "A cached URL is reused after the retry interval");
  expect(!shouldDownloadArtwork(true, true, false, 29999, 0),
         "A failed image waits until the retry deadline");
  expect(shouldDownloadArtwork(true, true, false, 30000, 0),
         "A failed image retries at the exact deadline");
  expect(shouldDownloadArtwork(true, true, false, 30001, 0),
         "A failed image retries after the deadline");
  expect(!shouldDownloadArtwork(true, true, false, 9999, UINT32_MAX - 19999),
         "Retry waits before the deadline across millis rollover");
  expect(shouldDownloadArtwork(true, true, false, 10000, UINT32_MAX - 19999),
         "Retry reaches the deadline across millis rollover");
}
}

int main() {
  testPlaybackClock();
  testArtworkDownloads();
  std::cout << "Passed " << assertions << " playback and artwork checks.\n";
}
