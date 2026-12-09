#include "DisplayUi.h"
#include "AppConfig.h"
#include "PlaybackState.h"
#include "IdleAnimation.h"

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <memory>
#include <new>

namespace {
enum class PlayerView { Details, Artwork };
Adafruit_ST7735 display(Config::Pin::ChipSelect, Config::Pin::DataCommand,
                        Config::Pin::Reset);
std::unique_ptr<GFXcanvas16> canvas;
std::unique_ptr<GFXcanvas16> titleStrip;
std::unique_ptr<PlaybackState> current;
std::unique_ptr<PlaybackState> incoming;
QueueHandle_t updates = nullptr;
PlayerView selectedView = PlayerView::Details;
bool previewIdle = false;
uint32_t idleStartedAtMs = 0;
uint32_t titleStartedAtMs = 0;
uint32_t lastFrameAtMs = 0;
String serialCommand;

String toDisplayText(String text) {
  static const char* replacements[][2] = {
    {"á", "a"}, {"é", "e"}, {"í", "i"}, {"ó", "o"}, {"ú", "u"},
    {"ñ", "n"}, {"’", "'"}, {"–", "-"}, {"—", "-"}
  };
  for (const auto& replacement : replacements) {
    text.replace(replacement[0], replacement[1]);
  }
  String result;
  result.reserve(text.length());
  for (size_t index = 0; index < text.length(); ++index) {
    uint8_t character = text[index];
    if (character >= 32 && character < 127) result += char(character);
  }
  return result;
}

String formatTime(uint32_t milliseconds) {
  uint32_t seconds = milliseconds / 1000;
  char buffer[20];
  snprintf(buffer, sizeof(buffer), "%lu:%02lu",
           (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
  return String(buffer);
}

String truncateText(const String& text, size_t maximumLength) {
  if (text.length() <= maximumLength) return text;
  return text.substring(0, maximumLength - 3) + "...";
}

void drawText(int x, int y, const String& text, uint16_t color) {
  canvas->setTextColor(color);
  canvas->setCursor(x, y);
  canvas->print(text);
}


void drawHeader() {
  drawText(8, 7, "SPOTIFY", Config::Color::Accent);
  drawText(110, 7, selectedView == PlayerView::Artwork ? "ARTWORK" : "PLAYER",
           Config::Color::Secondary);
  canvas->drawFastHLine(8, 20, 144, Config::Color::Track);
}

void drawLoadingSpinner() {
  static const int8_t xOffsets[8] = {0, 7, 10, 7, 0, -7, -10, -7};
  static const int8_t yOffsets[8] = {-10, -7, 0, 7, 10, 7, 0, -7};
  int active = (millis() / 100) % 8;
  for (int index = 0; index < 8; ++index) {
    int age = (active - index + 8) % 8;
    uint16_t color = age == 0 ? Config::Color::Accent
                              : (age < 3 ? 0x15C6 : 0x3186);
    canvas->fillRect(38 + xOffsets[index], 47 + yOffsets[index], 4, 4, color);
  }
  drawText(16, 73, "Loading", Config::Color::Secondary);
}

void drawArtwork() {
  if (current->artwork == ArtworkState::Ready) {
    canvas->drawRGBBitmap(8, 27, current->artworkPixels,
                          Config::CoverWidth, Config::CoverHeight);
    return;
  }
  canvas->fillRect(8, 27, Config::CoverWidth, Config::CoverHeight,
                   Config::Color::Placeholder);
  switch (current->artwork) {
    case ArtworkState::Loading:
      drawLoadingSpinner();
      break;
    case ArtworkState::Failed:
      drawText(10, 47, "Load failed", Config::Color::Secondary);
      drawText(13, 61, "Will retry", Config::Color::Secondary);
      break;
    case ArtworkState::Missing:
      drawText(16, 53, "No cover", Config::Color::Secondary);
      break;
    case ArtworkState::Ready:
      break;
  }
}

void drawArtworkView(const String& title, const String& artists) {
  drawArtwork();
  constexpr int CharactersPerLine = 12;
  for (int line = 0; line < 3; ++line) {
    int start = min(int(title.length()), line * CharactersPerLine);
    int end = min(int(title.length()), (line + 1) * CharactersPerLine);
    String text = title.substring(start, end);
    if (line == 2 && title.length() > 36) text = text.substring(0, 9) + "...";
    drawText(79, 29 + line * 11, text, Config::Color::Text);
  }
  drawText(79, 67, truncateText(artists, 12), Config::Color::Secondary);
  drawText(79, 82, current->isPlaying ? "PLAYING" : "PAUSED",
           Config::Color::Accent);
}

void drawScrollingTitle(const String& title) {
  constexpr int ViewportWidth = 144;
  int travel = max(0, int(title.length() * 12) - ViewportWidth);
  int offset = 0;
  if (travel > 0) {
    uint32_t phase = uint32_t(millis() - titleStartedAtMs) % (3000 + uint32_t(travel) * 45);
    if (phase > 1500) offset = min(travel, int((phase - 1500) / 45));
  }
  titleStrip->fillScreen(Config::Color::Background);
  titleStrip->setTextWrap(false);
  titleStrip->setTextSize(2);
  titleStrip->setTextColor(Config::Color::Text);
  titleStrip->setCursor(-offset, 2);
  titleStrip->print(title);
  canvas->drawRGBBitmap(8, 34, titleStrip->getBuffer(), ViewportWidth, 20);
}

void drawDetailsView(const String& title, const String& artists) {
  drawScrollingTitle(title);
  drawText(8, 65, truncateText(artists, 24), Config::Color::Secondary);
  drawText(8, 83, current->isPlaying ? "> PLAYING" : "|| PAUSED",
           Config::Color::Accent);
}

void drawProgress() {
  uint32_t progress = estimateProgressMs(*current, millis());
  int filled = current->durationMs > 0
    ? int(uint64_t(progress) * 144 / current->durationMs) : 0;
  canvas->fillRoundRect(8, 100, 144, 4, 2, Config::Color::Track);
  if (filled > 0) canvas->fillRect(8, 100, filled, 4, Config::Color::Accent);
  drawText(8, 113, formatTime(progress), Config::Color::Secondary);
  String total = formatTime(current->durationMs);
  drawText(152 - total.length() * 6, 113, total, Config::Color::Secondary);
}

void renderFrame() {
  canvas->fillScreen(Config::Color::Background);
  canvas->setTextWrap(false);
  canvas->setTextSize(1);
  if (previewIdle || current->screen == ScreenState::Idle) {
    IdleAnimation::draw(*canvas, idleStartedAtMs);
  } else {
    drawHeader();
    if (current->screen == ScreenState::Status) {
      canvas->setTextWrap(true);
      drawText(8, 42, current->message, Config::Color::Text);
    } else {
      String title = toDisplayText(current->title);
      String artists = toDisplayText(current->artists);
      if (selectedView == PlayerView::Artwork) drawArtworkView(title, artists);
      else drawDetailsView(title, artists);
      drawProgress();
    }
  }
  display.drawRGBBitmap(0, 0, canvas->getBuffer(),
                        Config::ScreenWidth, Config::ScreenHeight);
}

void printCommands() {
  Serial.println("Commands: cover, player, toggle, idle, auto, help");
}

void handleSerialCommand(String command) {
  command.trim();
  command.toLowerCase();
  if (command == "idle") {
    previewIdle = true;
    idleStartedAtMs = millis();
    Serial.println("Idle preview. Send auto to return.");
    return;
  }
  if (command == "auto") {
    previewIdle = false;
    Serial.println("Automatic Spotify display restored.");
    return;
  }
  if (command == "cover") selectedView = PlayerView::Artwork;
  else if (command == "player") selectedView = PlayerView::Details;
  else if (command == "toggle") {
    selectedView = selectedView == PlayerView::Artwork
      ? PlayerView::Details : PlayerView::Artwork;
  } else {
    printCommands();
    return;
  }
  previewIdle = false;
  Serial.println(selectedView == PlayerView::Artwork
    ? "Artwork view selected." : "Player view selected.");
}

void readSerialCommands() {
  while (Serial.available()) {
    char character = Serial.read();
    if (character == '\n' || character == '\r') {
      if (serialCommand.length() > 0) {
        handleSerialCommand(serialCommand);
        serialCommand = "";
      }
    } else if (serialCommand.length() < Config::SerialCommandLength) {
      serialCommand += character;
    }
  }
}

void receivePlaybackUpdate() {
  if (xQueueReceive(updates, incoming.get(), 0) != pdTRUE) return;
  if (strcmp(current->title, incoming->title) != 0 ||
      strcmp(current->artists, incoming->artists) != 0) {
    titleStartedAtMs = millis();
  }
  if (incoming->screen == ScreenState::Idle && current->screen != ScreenState::Idle) {
    idleStartedAtMs = millis();
  }
  *current = *incoming;
}
}

namespace DisplayUi {
bool begin(QueueHandle_t playbackUpdates) {
  // Allocate display buffers after the FreeRTOS scheduler has started.
  updates = playbackUpdates;
  current.reset(new (std::nothrow) PlaybackState{});
  incoming.reset(new (std::nothrow) PlaybackState{});
  canvas.reset(new (std::nothrow) GFXcanvas16(Config::ScreenWidth, Config::ScreenHeight));
  titleStrip.reset(new (std::nothrow) GFXcanvas16(144, 20));
  if (!current || !incoming || !canvas || !titleStrip ||
      !canvas->getBuffer() || !titleStrip->getBuffer()) return false;

  pinMode(Config::Pin::Backlight, OUTPUT);
  digitalWrite(Config::Pin::Backlight, HIGH);
  SPI.begin(Config::Pin::Clock, -1, Config::Pin::Mosi);
  display.initR(INITR_BLACKTAB);
  display.setRotation(1);
  strlcpy(current->message, "Starting Spotify...", sizeof(current->message));
  renderFrame();
  printCommands();
  return true;
}

void update() {
  readSerialCommands();
  receivePlaybackUpdate();
  uint32_t nowMs = millis();
  if (uint32_t(nowMs - lastFrameAtMs) < Config::FrameIntervalMs) return;
  renderFrame();
  lastFrameAtMs = millis();
}
}
