# Spotify Display

An ESP32 display that shows what you are listening to on Spotify: the song,
artists, album artwork, and playback progress. It connects directly to your
account over Wi-Fi. It does not play audio or require a computer running a server.

## Features

- Player view with a scrolling song title, artists, and playback status.
- Artwork view with a 64 × 64 album cover alongside the song details.
- A progress bar and timer that advance locally between Spotify requests.
- An animated pixel logo with musical notes when nothing is playing.
- An animated loading indicator while artwork is downloading.
- Automatic access token renewal and refresh token storage on the ESP32.
- Separate networking and display tasks to keep animations responsive.

Paused songs remain visible and their timer stops. Song changes, pauses, and
seeking synchronize on the next Spotify request, approximately every five
seconds plus the time required to complete the requests.

## Hardware and wiring

- NodeMCU-32S with an ESP32-WROOM module.
- 1.8-inch SPI TFT with an ST7735 controller and a 128 × 160 resolution.
- A 2.4 GHz Wi-Fi network and a USB cable for uploading the sketch.

The interface uses landscape orientation at 160 × 128 pixels.

![ST7735 TFT connected to a NodeMCU-32S](docs/images/wiring.png)

The illustration includes a series resistor on the LED wire. This build connects
LED/BL directly to GPIO32 without an external resistor. Backlight requirements
depend on the display module.

| Display pin | ESP32 |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| CS | GPIO25 |
| RESET / RST | GPIO26 |
| A0 / DC | GPIO27 |
| SDA / MOSI | GPIO13 |
| SCK / SCL | GPIO14 |
| LED / BL | GPIO32 (direct connection in this build) |

Pins are configured in `AppConfig.h`; orientation is set during display
initialization. Disconnect power before changing any wiring.

## Setup

1. Install **esp32 by Espressif Systems** using the Arduino IDE Boards Manager.
2. Install the following using the Library Manager:
   - **ArduinoJson**, version 7, by Benoit Blanchon.
   - **Adafruit GFX Library**.
   - **Adafruit ST7735 and ST7789 Library**.
   - **TJpg_Decoder**, by Bodmer.
3. Open `SpotifyClean.ino`. Arduino IDE displays the other source files as tabs.
4. Copy `Secrets.example.h` to `Secrets.h` and enter your credentials.
   If `Secrets.h` already exists, use it without overwriting its contents.
5. Select **ESP32 Dev Module** and the board's USB port.
6. Upload the sketch and open Serial Monitor at **115200 baud**, with **Newline**.

### Credentials

Define these values inside `namespace Secrets` in `Secrets.h`:

| Setting | Purpose |
| --- | --- |
| `WIFI_SSID` | Your Wi-Fi network name |
| `WIFI_PASSWORD` | Your Wi-Fi password |
| `CLIENT_ID` | Your Spotify application's Client ID |
| `INITIAL_REFRESH_TOKEN` | The refresh token obtained by authorizing your account |

Authorization uses **Authorization Code with PKCE** and the
`user-read-currently-playing` scope. The ESP32 does not need a Client Secret.
Sign-in is performed separately; this sketch uses the resulting refresh token.
If you use the Python authorization script, its configured redirect URI is
`http://127.0.0.1:8888/callback`, which must match the URI registered with Spotify.

The ESP32 stores the refresh token in NVS and saves any replacement returned by
Spotify. Changing the Client ID or initial token in `Secrets.h` updates the saved
credentials on startup. If the refresh token expires or is revoked, authorize
your account again.

## Serial Monitor commands

Type a command and click **Send**, with the line ending set to **Newline**.
Commands are case-insensitive.

| Command | Action |
| --- | --- |
| `player` | Show the scrolling song title, artists, and progress |
| `cover` | Show album artwork alongside playback details |
| `toggle` | Switch between player and artwork views |
| `idle` | Preview the idle animation, even while music is playing |
| `auto` | Exit the preview and return to the actual Spotify playback state |
| `help` | Print the available commands |

The default view is `player`. The `cover`, `player`, and `toggle` commands also
exit the idle preview. When nothing is playing, the idle animation appears
automatically. When playback starts, the selected player view returns.
The `auto` command only exits the preview; it does not change the selected view.

## Album artwork

The application selects the smallest image supplied by Spotify, downloads it over
HTTPS, and decodes it in memory. The artwork is cached until its URL changes.
No SD card is required.

| Display state | Meaning |
| --- | --- |
| `Loading` with an animated indicator | Downloading or decoding the image |
| Album artwork | The image is ready |
| `No cover` | Spotify did not provide an artwork URL |
| `Load failed / Will retry` | The download failed or the image could not be decoded |

Failed downloads are retried after 30 seconds, on the next playback poll. Images
must be JPEGs supported by TJpg_Decoder, no larger than 64 KiB and 1024 × 1024
pixels. Downloads require a known content length. Unsupported images display an
error state without stopping the player.

## Project structure

| File | Responsibility |
| --- | --- |
| `SpotifyClean.ino` | Initialization, queue creation, and the main loop |
| `AppConfig.h` | Pins, colors, limits, and update intervals |
| `PlaybackState.h` | Display and artwork states, local progress, and retry rules |
| `DisplayUi.cpp` / `.h` | Interface rendering, commands, and display updates |
| `IdleAnimation.cpp` / `.h` | Pixel idle animation |
| `SpotifyService.cpp` / `.h` | Wi-Fi, tokens, Spotify requests, downloads, and JPEG decoding |
| `Secrets.example.h` | Template for local credentials |
| `Secrets.h` | Private credentials for this installation |
| `tests/playback_state_test.cpp` | Playback timer, cache, and retry tests |

Only the main task draws on the screen. The Spotify task manages networking,
tokens, and artwork, and sends copies of the playback state through a queue.
Image buffers are allocated during application initialization.

## Using Git

The `.gitignore` excludes `Secrets.h`, token files, `.env` configuration files,
build outputs, and temporary files. **Commit `Secrets.example.h`**: it contains
placeholder values only.

Before committing, review `git status` and make sure `Secrets.h` is not staged.
To check the ignore rule, run this inside the repository:

```bash
git check-ignore -v Secrets.h
```

If `Secrets.h` is already tracked, `.gitignore` does not remove it from Git's
index. Stop tracking it without deleting your local copy:

```bash
git rm --cached -- Secrets.h
```

This command does not remove credentials from earlier commits. Replace any token
or password that has already been published.

## Tests and continuous integration

[GitHub Actions](https://github.com/bpereda/Spotify-Display-Esp32/actions/workflows/ci.yml)
runs two independent checks on pushes to `main`, pull requests, and manual runs:

| Check | What it verifies |
| --- | --- |
| Unit tests and coverage | Playback timing, pausing, duration limits, `millis()` rollover, artwork caching, and retry deadlines |
| ESP32 compilation | All firmware sources compile for `esp32:esp32:esp32` with pinned dependencies |

The build uses `Secrets.example.h` as placeholder credentials in an isolated
staging directory. It does not connect to Spotify, upload firmware, or require
GitHub repository secrets. Your local `Secrets.h` is not copied or changed.

### Viewing coverage

1. Open the repository's **Actions** tab and select **Tests and ESP32 build**.
2. Open a completed run. Its **Summary** contains the coverage table.
3. Download the **playback-coverage** artifact from the run's artifacts section.
4. Extract it and open `index.html` to inspect covered lines and branches.

The artifact also includes a Cobertura XML report and a Markdown summary. Reports
are retained for 14 days. The workflow requires 100% line and branch coverage for
`PlaybackState.h`, the production logic exercised by these tests.

**Coverage is limited to `PlaybackState.h`, not the entire firmware.** Display
rendering, networking, token refresh, and JPEG decoding are not exercised by these
host tests. Compilation checks do not produce runtime coverage. Those components
still require additional integration tests or checks on the device.

### Running unit tests locally

From the project directory on macOS:

```bash
clang++ -std=c++11 -Wall -Wextra -pedantic tests/playback_state_test.cpp -o /tmp/spotify_state_test
/tmp/spotify_state_test
```

The checks remain active even if the compiler defines `NDEBUG`.

### Generating coverage locally

Install the coverage tool in a virtual environment outside the repository:

```bash
python3 -m venv /tmp/spotify-test-tools
/tmp/spotify-test-tools/bin/python -m pip install -r tests/requirements.txt
```

On Linux with GCC and gcov installed:

```bash
PYTHON=/tmp/spotify-test-tools/bin/python bash tests/run_coverage.sh
```

On macOS with the Xcode command line tools installed:

```bash
CXX=clang++ GCOV="xcrun llvm-cov gcov" PYTHON=/tmp/spotify-test-tools/bin/python bash tests/run_coverage.sh
```

Open `build/coverage/index.html` for the report. Generated files stay under the
ignored `build/` directory.

### Compiling the firmware locally

With Arduino CLI, the ESP32 board package, and the project libraries installed:

```bash
bash tests/compile_firmware.sh
```

The script stages the firmware in a directory matching `SpotifyClean.ino`, as
required by Arduino, and substitutes example credentials for this build only.
Board and library versions used by CI are recorded in `.github/workflows/ci.yml`.

## HTTPS connections

Requests use `setInsecure()`: traffic is encrypted, but the server certificate is
not validated. Configure certificate verification before using the device outside
a testing environment.
