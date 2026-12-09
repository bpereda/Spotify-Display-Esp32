#include "SpotifyService.h"
#include "AppConfig.h"
#include "PlaybackState.h"
#include "Secrets.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <TJpg_Decoder.h>
#include <esp_heap_caps.h>
#include <limits.h>
#include <memory>
#include <new>
#include <freertos/task.h>

namespace {
// All mutable network state belongs exclusively to the Spotify task.
QueueHandle_t updates = nullptr;
std::unique_ptr<PlaybackState> pending;
std::unique_ptr<uint16_t[]> artworkPixels;
Preferences tokenStorage;
String accessToken;
String refreshToken;
String cachedArtworkUrl;
uint32_t tokenReceivedAtMs = 0;
uint32_t tokenLifetimeMs = 0;
uint32_t lastArtworkAttemptMs = 0;
bool artworkIsCached = false;
bool accessIsDenied = false;
uint16_t sourceImageWidth = 0;
uint16_t sourceImageHeight = 0;

// Ensure both HTTP and TLS are closed on every return path. close() is also
// called before decoding or opening another connection to release TLS memory.
class HttpsConnection {
 public:
  WiFiClientSecure client;
  HTTPClient http;

  HttpsConnection() {
    // HTTPS is encrypted; server certificate verification is disabled.
    client.setInsecure();
    http.setTimeout(Config::HttpTimeoutMs);
    http.setConnectTimeout(Config::HttpTimeoutMs);
    http.setReuse(false);
  }
  ~HttpsConnection() { close(); }
  HttpsConnection(const HttpsConnection&) = delete;
  HttpsConnection& operator=(const HttpsConnection&) = delete;

  bool begin(const String& url) {
    if (!http.begin(client, url)) return false;
    const char* headers[] = {"Retry-After"};
    http.collectHeaders(headers, 1);
    return true;
  }
  void close() {
    http.end();
    client.stop();
  }
};

void waitForNetwork(uint32_t milliseconds) {
  vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

void publishState() {
  xQueueOverwrite(updates, pending.get());
}

void resetPendingState(ScreenState screen) {
  // The structure is deliberately trivially copyable and contains no owners.
  memset(pending.get(), 0, sizeof(PlaybackState));
  pending->screen = screen;
  pending->artwork = ArtworkState::Missing;
}

void publishStatus(const char* message) {
  resetPendingState(ScreenState::Status);
  strlcpy(pending->message, message, sizeof(pending->message));
  publishState();
  Serial.println(message);
}

void publishIdleState() {
  resetPendingState(ScreenState::Idle);
  publishState();
  Serial.println("Nothing playing: idle animation.");
}

String urlEncode(const String& value) {
  constexpr char HexDigits[] = "0123456789ABCDEF";
  String result;
  for (size_t index = 0; index < value.length(); ++index) {
    uint8_t character = value[index];
    if (isalnum(character) || character == '-' || character == '_' ||
        character == '.' || character == '~') {
      result += char(character);
    } else {
      result += '%';
      result += HexDigits[character >> 4];
      result += HexDigits[character & 15];
    }
  }
  return result;
}

void waitForRateLimit(HttpsConnection& connection) {
  long seconds = connection.http.header("Retry-After").toInt();
  if (seconds < 1) seconds = 10;
  connection.close();
  Serial.printf("Rate limit: waiting %ld seconds\n", seconds);
  while (seconds-- > 0) waitForNetwork(1000);
}

void loadRefreshToken() {
  tokenStorage.begin("spotify", false);
  bool credentialsChanged =
    tokenStorage.getString("seed", "") != Secrets::INITIAL_REFRESH_TOKEN ||
    tokenStorage.getString("client", "") != Secrets::CLIENT_ID;
  if (credentialsChanged) {
    tokenStorage.putString("seed", Secrets::INITIAL_REFRESH_TOKEN);
    tokenStorage.putString("client", Secrets::CLIENT_ID);
    tokenStorage.putString("refresh", Secrets::INITIAL_REFRESH_TOKEN);
  }
  refreshToken = tokenStorage.getString("refresh", Secrets::INITIAL_REFRESH_TOKEN);
}

bool storeTokenResponse(JsonDocument& response) {
  String token = response["access_token"] | "";
  uint32_t lifetimeSeconds = response["expires_in"] | 3600UL;
  if (token.isEmpty() || lifetimeSeconds <= Config::TokenRefreshMarginSeconds) {
    Serial.println("Incomplete token response.");
    return false;
  }
  accessToken = token;
  tokenReceivedAtMs = millis();
  tokenLifetimeMs = (lifetimeSeconds - Config::TokenRefreshMarginSeconds) * 1000UL;

  String replacement = response["refresh_token"] | "";
  if (!replacement.isEmpty() && replacement != refreshToken) {
    refreshToken = replacement;
    tokenStorage.putString("refresh", refreshToken);
  }
  return true;
}

bool refreshAccessToken() {
  HttpsConnection connection;
  if (!connection.begin(Config::TokenUrl)) return false;
  connection.http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String body = "grant_type=refresh_token&client_id=";
  body += urlEncode(Secrets::CLIENT_ID);
  body += "&refresh_token=" + urlEncode(refreshToken);
  int status = connection.http.POST(body);
  if (status == Config::HttpStatus::RateLimited) {
    waitForRateLimit(connection);
    return false;
  }
  if (status != Config::HttpStatus::Ok) {
    Serial.printf("Token HTTP %d\n", status);
    if (status == Config::HttpStatus::BadRequest ||
        status == Config::HttpStatus::Unauthorized) {
      accessIsDenied = true;
      publishStatus("Login failed. Check\nClient ID and token.");
    }
    return false;
  }
  JsonDocument response;
  DeserializationError error = deserializeJson(response, connection.http.getString());
  connection.close();
  if (error) {
    Serial.println("Token JSON error.");
    return false;
  }
  return storeTokenResponse(response);
}

bool ensureAccessToken() {
  bool expired = uint32_t(millis() - tokenReceivedAtMs) >= tokenLifetimeMs;
  return (!accessToken.isEmpty() && !expired) || refreshAccessToken();
}

// Called only by the JPEG decoder on the Spotify task; no display access here.
bool decodeArtworkBlock(int16_t x, int16_t y, uint16_t width, uint16_t height,
                         uint16_t* blockPixels) {
  for (int targetY = 0; targetY < Config::CoverHeight; ++targetY) {
    int sourceY = uint32_t(targetY) * sourceImageHeight / Config::CoverHeight;
    if (sourceY < y || sourceY >= y + height) continue;
    for (int targetX = 0; targetX < Config::CoverWidth; ++targetX) {
      int sourceX = uint32_t(targetX) * sourceImageWidth / Config::CoverWidth;
      if (sourceX < x || sourceX >= x + width) continue;
      artworkPixels[targetY * Config::CoverWidth + targetX] =
        blockPixels[(sourceY - y) * width + (sourceX - x)];
    }
  }
  return true;
}

bool decodeArtwork(const uint8_t* jpeg, size_t length) {
  JRESULT result = TJpgDec.getJpgSize(&sourceImageWidth, &sourceImageHeight,
                                    jpeg, length);
  if (result != JDR_OK || sourceImageWidth == 0 || sourceImageHeight == 0 ||
      sourceImageWidth > Config::MaximumJpegDimension ||
      sourceImageHeight > Config::MaximumJpegDimension) return false;

  memset(artworkPixels.get(), 0, Config::CoverBytes);
  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(false);
  TJpgDec.setCallback(decodeArtworkBlock);
  return TJpgDec.drawJpg(0, 0, jpeg, length) == JDR_OK;
}

void logArtworkConnectionError(HttpsConnection& connection, int status) {
  Serial.printf("Cover HTTP %d: %s\n", status,
                HTTPClient::errorToString(status).c_str());
  char detail[160] = {};
  int error = connection.client.lastError(detail, sizeof(detail));
  Serial.printf("TLS error %d: %s\n", error, detail);
}

bool downloadArtwork(const String& url) {
  if (!url.startsWith("https://")) return false;
  HttpsConnection connection;
  connection.http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!connection.begin(url)) return false;

  Serial.printf("Cover download: %s\n", url.c_str());
  Serial.printf("Before cover HTTPS: free=%u, largest=%u\n",
    (unsigned)ESP.getFreeHeap(),
    (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  int status = connection.http.GET();
  if (status != Config::HttpStatus::Ok) {
    logArtworkConnectionError(connection, status);
    return false;
  }
  int contentLength = connection.http.getSize();
  if (contentLength < 1 || size_t(contentLength) > Config::MaximumJpegBytes) {
    Serial.println("Unsupported cover size (unknown or >64KB).");
    return false;
  }
  std::unique_ptr<uint8_t[]> jpeg(new (std::nothrow) uint8_t[contentLength]);
  if (!jpeg) {
    Serial.println("Not enough RAM for cover.");
    return false;
  }
  size_t bytesRead = connection.http.getStreamPtr()->readBytes(jpeg.get(), contentLength);
  connection.close();
  if (bytesRead != size_t(contentLength)) {
    Serial.println("Incomplete cover download.");
    return false;
  }
  bool decoded = decodeArtwork(jpeg.get(), bytesRead);
  Serial.println(decoded ? "Album cover ready." : "Unsupported cover JPEG.");
  return decoded;
}

void configurePlaybackFilter(JsonDocument& filter) {
  filter["is_playing"] = true;
  filter["progress_ms"] = true;
  filter["item"]["name"] = true;
  filter["item"]["duration_ms"] = true;
  filter["item"]["artists"][0]["name"] = true;
  filter["item"]["album"]["images"][0]["url"] = true;
  filter["item"]["album"]["images"][0]["width"] = true;
}

String selectSmallestArtworkUrl(JsonArray images) {
  String selectedUrl;
  int smallestWidth = INT_MAX;
  for (JsonObject image : images) {
    int width = image["width"] | INT_MAX;
    String candidate = image["url"] | "";
    if (!candidate.isEmpty() && (selectedUrl.isEmpty() || width < smallestWidth)) {
      selectedUrl = candidate;
      smallestWidth = width;
    }
  }
  return selectedUrl;
}

void populateTrackState(JsonDocument& response, uint32_t receivedAtMs) {
  resetPendingState(ScreenState::Track);
  pending->isPlaying = response["is_playing"] | false;
  pending->progressMs = response["progress_ms"] | 0UL;
  pending->durationMs = response["item"]["duration_ms"] | 0UL;
  pending->receivedAtMs = receivedAtMs;
  strlcpy(pending->title, response["item"]["name"] | "Unknown", sizeof(pending->title));
  String artists;
  for (JsonObject artist : response["item"]["artists"].as<JsonArray>()) {
    if (artists.length() > 0) artists += ", ";
    artists += artist["name"].as<String>();
  }
  strlcpy(pending->artists, artists.c_str(), sizeof(pending->artists));
}

void publishTrackWithArtwork(const String& url) {
  bool sameUrl = url == cachedArtworkUrl;
  bool shouldDownload = shouldDownloadArtwork(!url.isEmpty(), sameUrl,
    artworkIsCached, millis(), lastArtworkAttemptMs);

  if (url.isEmpty()) {
    pending->artwork = ArtworkState::Missing;
  } else if (sameUrl && artworkIsCached) {
    pending->artwork = ArtworkState::Ready;
    memcpy(pending->artworkPixels, artworkPixels.get(), Config::CoverBytes);
  } else {
    pending->artwork = shouldDownload ? ArtworkState::Loading : ArtworkState::Failed;
  }
  publishState();
  if (!shouldDownload) return;

  cachedArtworkUrl = url;
  artworkIsCached = downloadArtwork(url);
  lastArtworkAttemptMs = millis();
  pending->artwork = artworkIsCached ? ArtworkState::Ready : ArtworkState::Failed;
  if (artworkIsCached) {
    memcpy(pending->artworkPixels, artworkPixels.get(), Config::CoverBytes);
  }
  // Always publish completion so a failed request cannot leave a loading spinner.
  publishState();
}

bool handlePlaybackStatus(HttpsConnection& connection, int status) {
  switch (status) {
    case Config::HttpStatus::Ok:
      return true;
    case Config::HttpStatus::NoContent:
      connection.close();
      publishIdleState();
      return false;
    case Config::HttpStatus::Unauthorized:
      accessToken = "";
      return false;
    case Config::HttpStatus::RateLimited:
      waitForRateLimit(connection);
      return false;
    case Config::HttpStatus::Forbidden:
      accessIsDenied = true;
      publishStatus("Spotify access denied.");
      return false;
    default:
      Serial.printf("Playback HTTP %d\n", status);
      return false;
  }
}

void fetchPlayback() {
  HttpsConnection connection;
  if (!connection.begin(Config::PlaybackUrl)) return;
  connection.http.addHeader("Authorization", "Bearer " + accessToken);
  int status = connection.http.GET();
  uint32_t receivedAtMs = millis();
  if (!handlePlaybackStatus(connection, status)) return;

  JsonDocument filter;
  JsonDocument response;
  configurePlaybackFilter(filter);
  DeserializationError error = deserializeJson(response, connection.http.getString(),
    DeserializationOption::Filter(filter));
  connection.close();
  if (error) {
    Serial.println("Playback JSON error.");
    return;
  }
  if (response["item"].isNull()) {
    publishStatus("No song details available.");
    return;
  }
  populateTrackState(response, receivedAtMs);
  JsonArray images = response["item"]["album"]["images"].as<JsonArray>();
  String artworkUrl = selectSmallestArtworkUrl(images);
  Serial.printf("Artwork entries: %u; selected URL: %s\n",
                (unsigned)images.size(), artworkUrl.isEmpty() ? "(none)" : artworkUrl.c_str());
  Serial.printf("%s: %s — %s\n", pending->isPlaying ? "Playing" : "Paused",
                pending->title, pending->artists);
  // Release JSON pools as well as TLS before the next memory-heavy request.
  response.clear();
  filter.clear();
  publishTrackWithArtwork(artworkUrl);
}

bool waitForWifi(bool& wasConnected, uint32_t& lastReconnectAtMs) {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wasConnected) {
      wasConnected = true;
      publishStatus("Connected!\nLoading Spotify...");
    }
    return true;
  }
  if (wasConnected) {
    wasConnected = false;
    publishStatus("Wi-Fi disconnected.\nReconnecting...");
  }
  if (uint32_t(millis() - lastReconnectAtMs) >= Config::ReconnectIntervalMs) {
    lastReconnectAtMs = millis();
    WiFi.reconnect();
  }
  waitForNetwork(1000);
  return false;
}

void runNetworkTask(void*) {
  loadRefreshToken();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(Secrets::WIFI_SSID, Secrets::WIFI_PASSWORD);
  publishStatus("Connecting to Wi-Fi...");
  bool wasConnected = false;
  uint32_t lastReconnectAtMs = millis();
  for (;;) {
    if (accessIsDenied) {
      waitForNetwork(1000);
      continue;
    }
    if (!waitForWifi(wasConnected, lastReconnectAtMs)) continue;
    if (!ensureAccessToken()) {
      waitForNetwork(Config::NetworkRetryMs);
      continue;
    }
    fetchPlayback();
    waitForNetwork(Config::PollIntervalMs);
  }
}
}

namespace SpotifyService {
bool begin(QueueHandle_t playbackUpdates) {
  updates = playbackUpdates;
  pending.reset(new (std::nothrow) PlaybackState{});
  artworkPixels.reset(new (std::nothrow) uint16_t[Config::CoverPixelCount]{});
  if (!pending || !artworkPixels) return false;
  return xTaskCreatePinnedToCore(runNetworkTask, "SpotifyNetwork",
    Config::NetworkStackBytes, nullptr, 1, nullptr, 0) == pdPASS;
}
}
