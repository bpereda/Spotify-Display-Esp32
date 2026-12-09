#pragma once

#include <stdint.h>
#include <stddef.h>

namespace Config {
constexpr uint16_t ScreenWidth = 160;
constexpr uint16_t ScreenHeight = 128;
constexpr uint16_t CoverWidth = 64;
constexpr uint16_t CoverHeight = 64;
constexpr size_t CoverPixelCount = CoverWidth * CoverHeight;
constexpr size_t CoverBytes = CoverPixelCount * sizeof(uint16_t);
constexpr size_t MaximumJpegBytes = 65536;
constexpr uint16_t MaximumJpegDimension = 1024;
constexpr uint32_t PollIntervalMs = 5000;
constexpr uint32_t CoverRetryMs = 30000;
constexpr uint32_t ReconnectIntervalMs = 15000;
constexpr uint32_t NetworkRetryMs = 10000;
constexpr uint32_t HttpTimeoutMs = 15000;
constexpr uint32_t FrameIntervalMs = 60;
constexpr uint32_t TokenRefreshMarginSeconds = 60;
constexpr uint32_t NetworkStackBytes = 16384;
constexpr uint32_t SerialBaud = 115200;
constexpr size_t SerialCommandLength = 32;
constexpr char TokenUrl[] = "https://accounts.spotify.com/api/token";
constexpr char PlaybackUrl[] = "https://api.spotify.com/v1/me/player/currently-playing";

namespace Pin {
constexpr uint8_t ChipSelect = 25;
constexpr uint8_t Reset = 26;
constexpr uint8_t DataCommand = 27;
constexpr uint8_t Mosi = 13;
constexpr uint8_t Clock = 14;
constexpr uint8_t Backlight = 32;
}
namespace Color {
constexpr uint16_t Background = 0x0841;
constexpr uint16_t Accent = 0x1EE9;
constexpr uint16_t Secondary = 0xAD55;
constexpr uint16_t Text = 0xFFFF;
constexpr uint16_t Track = 0x2965;
constexpr uint16_t Placeholder = 0x18E3;
}
namespace HttpStatus {
constexpr int Ok = 200;
constexpr int NoContent = 204;
constexpr int BadRequest = 400;
constexpr int Unauthorized = 401;
constexpr int Forbidden = 403;
constexpr int RateLimited = 429;
}
}
