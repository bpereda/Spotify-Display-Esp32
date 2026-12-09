#include "IdleAnimation.h"
#include "AppConfig.h"

namespace {
constexpr int LogoLeft = 56;
constexpr int LogoTop = 31;
constexpr int PixelSize = 2;
constexpr int LogoGridSize = 24;
constexpr int8_t BounceOffsets[32] = {
  0, -1, -2, -3, -4, -5, -6, -6, -7, -7, -7, -6, -6, -5, -4, -3,
  -2, -1, 0, 1, 2, 3, 3, 4, 4, 4, 3, 3, 2, 1, 1, 0
};

void drawShadow(GFXcanvas16& canvas, int bounce) {
  int width = 30 + bounce;
  canvas.fillRect(80 - width / 2, 87, width, 2, 0x10A2);
  canvas.fillRect(84 - width / 2, 89, width - 8, 2, 0x10A2);
}

void drawLogoCircle(GFXcanvas16& canvas, int top) {
  for (int y = 0; y < LogoGridSize; ++y) {
    for (int x = 0; x < LogoGridSize; ++x) {
      int offsetX = x * PixelSize - 23;
      int offsetY = y * PixelSize - 23;
      if (offsetX * offsetX + offsetY * offsetY > 23 * 23) continue;
      canvas.fillRect(LogoLeft + x * PixelSize, top + y * PixelSize,
                      PixelSize, PixelSize, Config::Color::Accent);
    }
  }
}

void drawSoundArcs(GFXcanvas16& canvas, int top, uint32_t elapsedMs) {
  int pulse = (elapsedMs / 320) % 2;
  for (int arc = 0; arc < 3; ++arc) {
    for (int x = 5 + arc; x <= 19 - arc; ++x) {
      int offset = x - 10;
      int y = 7 + arc * 4 + offset * offset / 48 + (x > 15 ? 1 : 0);
      if (arc == 0) y -= pulse;
      if (arc == 2) y += pulse;
      canvas.fillRect(LogoLeft + x * PixelSize, top + y * PixelSize,
                      PixelSize, 4, Config::Color::Background);
    }
  }
}

void drawNotes(GFXcanvas16& canvas, int bounce) {
  int leftTop = 46 - bounce / 2;
  canvas.fillRect(27, leftTop, 2, 12, Config::Color::Accent);
  canvas.fillRect(29, leftTop, 6, 2, Config::Color::Accent);
  canvas.fillRect(23, leftTop + 10, 6, 4, Config::Color::Accent);
  int rightTop = 55 + bounce / 2;
  canvas.fillRect(130, rightTop, 2, 10, 0x15C6);
  canvas.fillRect(132, rightTop, 5, 2, 0x15C6);
  canvas.fillRect(126, rightTop + 8, 6, 4, 0x15C6);
}

void drawWaitingDots(GFXcanvas16& canvas, uint32_t elapsedMs) {
  int active = (elapsedMs / 350) % 3;
  for (int index = 0; index < 3; ++index) {
    canvas.fillRect(69 + index * 9, 115, 4, 3,
                   index == active ? Config::Color::Accent : Config::Color::Track);
  }
}
}

namespace IdleAnimation {
void draw(GFXcanvas16& canvas, uint32_t startedAtMs) {
  uint32_t elapsedMs = uint32_t(millis() - startedAtMs);
  int bounce = BounceOffsets[(elapsedMs / 80) % 32];
  canvas.fillScreen(Config::Color::Background);
  canvas.setTextSize(1);
  canvas.setTextWrap(false);
  canvas.setTextColor(Config::Color::Secondary);
  canvas.setCursor(53, 9);
  canvas.print("ON STANDBY");
  drawShadow(canvas, bounce);
  drawLogoCircle(canvas, LogoTop + bounce);
  drawSoundArcs(canvas, LogoTop + bounce, elapsedMs);
  drawNotes(canvas, bounce);
  canvas.setTextColor(Config::Color::Text);
  canvas.setCursor(29, 100);
  canvas.print("Waiting for music");
  drawWaitingDots(canvas, elapsedMs);
}
}
