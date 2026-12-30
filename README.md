# DasSim

A desktop simulator for **M5Stack StopWatch** firmware (ESP32-S3, 466 px round AMOLED), macOS first.

DasSim is not an emulator. It doesn't run your `.bin`. It **rebuilds your firmware from source
for the Mac**, the way the iOS Simulator runs an x86/arm64 build of your app rather than the
device binary. M5GFX draws into an SDL2 window, and DasSim supplies the Arduino and ESP-IDF APIs
underneath (Serial, Preferences, LittleFS, Wi-Fi, HTTP, WebServer, BLE, FreeRTOS tasks...) so
firmware built on M5Unified/M5GFX compiles with no changes.

![DasOrb's home screen running in DasSim](docs/window.png)

## Quick start

```bash
brew install sdl2            # once
```

### Run DasOrb

DasOrb's target lives here in DasSim, so the DasOrb repo stays untouched. With the DasOrb repo
in the same folder as DasSim (`<folder>/DasOrb` next to `<folder>/DasSim`):

```bash
cd targets/dasorb && pio run -t exec
```

It builds whatever DasOrb branch is checked out, straight from `DasOrb/src`.

### Your own firmware

Make a folder like `targets/dasorb` (point `src_dir` at your firmware's `src`), or add a `sim`
environment to your firmware's `platformio.ini` (paths are relative to the firmware
folder; DasSim sits next to it):

```ini
[platformio]
default_envs = stopwatch      ; keep plain `pio run` building only the watch

[env:sim]
platform = native
extra_scripts = pre:../DasSim/scripts/dassim_project.py
lib_deps =
    symlink://../DasSim
    m5stack/M5Unified
    m5stack/M5GFX
    ; plus your other libraries, except hardware-only ones like NimBLE-Arduino
    ; (DasSim provides <NimBLEDevice.h> itself)
build_flags = -std=gnu++17 -DDASSIM_APP_NAME=\"MyFirmware\"
```

Then:

```bash
pio run -e sim -t exec
```

or build with `pio run -e sim` and run `.pio/build/sim/program` (it takes the options below).

`examples/hello` is a minimal firmware to try first.

## DasSim.app

Install it with Homebrew:

```bash
brew tap probaldas/tap
brew trust probaldas/tap      # Homebrew asks you to trust a tap before it loads its casks
brew install --cask dassim
```

Or download the zip from [Releases](https://github.com/probaldas/das-sim/releases). The app is
signed and notarised by Apple.

The app is the double-click way to do all of the above. It's a small Swift launcher
(`app/DasSimApp.swift`) with DasSim's sources inside it:

1. The first time, it says there's no firmware yet and asks for your firmware folder (the one
   with `platformio.ini`; dragging it onto the window works too). It only reads that folder.
2. It writes a sim project for it in `~/Library/Application Support/DasSim/Targets/<Name>/`, the
   same kind of thing as `targets/dasorb`: your `src`, the libraries and `-D` flags of your watch
   environment, minus NimBLE-Arduino (DasSim brings its own Bluetooth).
3. It runs `pio run` there, showing progress, and the log if the build fails.
4. Its window closes and DasSim turns into your firmware: the launcher replaces itself with the
   built program (`execv`), so it's one app, one Dock icon and one window, the StopWatch.
   Serial output goes to `serial.log` in the same folder.

A folder that is already a DasSim project (an `[env:...]` with `platform = native` that runs
`dassim_project.py`, like `targets/dasorb`) is built as it is, in its own folder.

While it runs, opening DasSim again just brings the StopWatch window to the front. To rebuild,
quit it (⌘Q) and open DasSim again; only changed files compile. Hold Option while opening it, or
use File › Open Firmware Folder…, to pick a different firmware. It needs PlatformIO and SDL2 (the Homebrew
cask installs both) and Apple's Command Line Tools.

Build it yourself with:

```bash
scripts/build-app.sh 0.1.0 dist
codesign --force --sign - dist/DasSim.app && open dist/DasSim.app
```

`dist/DasSim.app/Contents/MacOS/DasSim --snapshot out/` saves a PNG of each window state. Set
`DASSIM_ROOT` to a checkout to have the app build against that instead of its own copy.

## ESP-IDF firmware

Firmware written for ESP-IDF instead of Arduino (an `app_main()`, FreeRTOS, its own chip
drivers) runs too: add `custom_dassim_framework = espidf` to the sim environment. M5Stack's own
factory firmware for the StopWatch runs this way, unmodified, in `targets/stopwatch-factory`.

See [docs/esp-idf.md](docs/esp-idf.md) for how to run the factory firmware, how to set up your
own ESP-IDF firmware, and the list of ESP-IDF APIs DasSim supports.

## Controls

| Input | Does |
|---|---|
| Mouse on the screen | Touch (click, drag, swipe) |
| `A`, or click the Yellow pill | Yellow button (KEYA, G2, `BtnA`) |
| `B`, or click the Blue pill | Blue button (KEYB, G1, `BtnB`) |
| `P`, or click the Power pill | Power button (`BtnPWR`) |
| `[` `]` | Battery −/+ 10 % (or drag the battery bar) |
| `C` | Toggle charging |
| `W` | Wi-Fi network available / gone |
| `I` | Fake iPhone connects or disconnects over Bluetooth |
| `Return` / `Esc` | Fake iPhone: Pair / Cancel on its pairing request (the watch must say yes too) |
| `Space` | Fake iPhone: play / pause |
| `,` `.` | Fake iPhone: previous / next song |
| `-` `=` | Fake iPhone: volume down / up |
| `S` / Cmd+S / F12 | Screenshot of the screen (466×466 PNG in the data folder) |
| `H` | Show / hide the sidebar |
| `O` | Open the link in the QR code on screen (Wi-Fi setup code: join and open the setup page) |
| `L` | Copy the QR code's link |

While the fake iPhone is connected, a **FAKE IPHONE** card at the top of the sidebar shows what
the phone would: the pairing request with its code, then what's playing over the fake Apple Media
Service, with clickable controls that stay in sync with the firmware's music app both ways. With
the sidebar hidden, a now-playing pill sits next to "Show sidebar". The sidebar scrolls (mouse
wheel) when the card makes it taller than the window. Start with `DASSIM_AMS_EMPTY=1` for a phone
with nothing playing.

![The fake iPhone asking to pair, with the same code on the watch](docs/fake-iphone-pairing.png)
![The fake iPhone playing a song, in sync with DasOrb's Music app](docs/fake-iphone-playing.png)

What the card can't show: a real iPhone, radio range and dropouts. Test those on a real StopWatch.

### QR codes

Firmware shows a QR code when a phone should open something. While one is on the screen, a card
at the top of the sidebar says what it opens (`192.168.1.42/charm?key=...`), with **Open in
browser** (`O`) and **Copy link** (`L`). Nothing opens by itself. Links to the firmware's own
WebServer are served by DasSim on your Mac, so a phone on your Wi-Fi can scan the real code too.
With the sidebar hidden, a yellow **Open QR link** pill appears next to **Show sidebar**.

A Wi-Fi join code (`WIFI:T:WPA;S:...;P:...;;`, the watch's setup hotspot) shows the network name
and password, and **Join and open setup** pretends a phone joined the hotspot and opens the setup
page in your browser. Pick any network there: the sim reports it joined (`WiFi.begin()` then
`WL_CONNECTED`) and keeps using the Mac's connection.

DasSim learns the text from M5GFX's QR encoder (`lgfx_qrcode_initText`), so it works for any
firmware that draws QR codes with M5GFX, with no firmware changes. When both are showing, the QR
code card sits above the fake iPhone card.

![DasOrb's AI setup QR code, with the sidebar card that opens its link](docs/qr-link-card.png)

QR codes drawn in DasSim scan with a real phone too. (They used to come out as sparse dots with
no corner squares: M5GFX's encoder is C, and before C23 its `bool` is an `unsigned char`, so clang
read only one module in eight. A tagged patch fixes it.)

### The window

The screen sits in the StopWatch's own outline. Next to each physical button is a pill with its
key: click it (or the button itself) to press, hold for a long press. The sidebar on the right
lists every key, and its rows are clickable too. Like the iOS Simulator's device frame, it's only
chrome: the firmware still sees a 466×466 panel.

The window opens at real pixels, 1× (smaller if your screen needs it). Use `--scale 1.5`, or just
resize the window; everything scales together. The frame is drawn with Core Graphics, so the
window part is macOS only for now.

Serial output (`Serial.printf`, `M5_LOGx`) appears in the terminal, and anything you type there is
`Serial.read()` input, so serial debug commands keep working.

## Options

```
--data-dir <dir>          where NVS, LittleFS and screenshots go
--name <app>              app name for the default data folder
--battery <0-100>         starting battery level
--charging                start on USB power
--offline                 start with no Wi-Fi network
--off-for <time>          pretend the watch was off this long since the last run (6h, 90m, 2d)
--rtc-error <time>        the RTC reads this far off at boot (-2h = two hours early)
--ntp-delay <ms>          the time server answers this long after the firmware asks
--script <file>           scripted taps, swipes, buttons and screenshots
--screenshot-at <ms> <f>  save a screenshot after <ms>
--scale <x>               window size, 1 = real pixels (default)
--appearance <a>          window look: auto (follow macOS, default), light or dark
--window-shot-at <ms> <f> save the whole window (frame and sidebar) after <ms>
--exit-at <ms>            quit after <ms>
```

The default data folder is `~/Library/Application Support/DasSim/<app>/`. Delete it for a factory
reset. Think of it as the app container the iOS Simulator keeps per app.

## Testing a long power-off

The watch has three clocks: the real time, the RTC chip (keeps counting while the watch is off) and
the system clock (`time()`, reset at every boot, set from the RTC and then from NTP). By default
they all follow the Mac. To see what firmware does after hours switched off, run once so it saves
its state, quit, then run again with the world moved on:

```bash
.pio/build/sim/program                                  # run 1: saves state, quit
.pio/build/sim/program --off-for 6h --ntp-delay 30000   # 6 hours later, NTP slow to answer
.pio/build/sim/program --off-for 6h --rtc-error -8h     # ... and an RTC that reads 8 hours early
```

`--off-for` moves the RTC and web servers' `Date` headers too, so everything agrees on the new time.

## Scripts

A plain text file drives the firmware with no mouse, for demos, screenshots and smoke tests (a
very small XCUITest):

```
# time in ms since start, or +N after the previous line
4500  press b                 # a / b / p, optional hold time: press b 1500; together: press a+b 1500
+1500 swipe 233 400 233 120   # x1 y1 x2 y2 [duration ms]
+1200 tap 125 240
+500  hold 233 233 800
+500  key c                   # any sim key: [ ] c w i h o l , . - =
+500  key space               # named keys: space, return, esc
+1500 shot out/stopwatch.png
+300  winshot out/window.png  # the whole window, frame and sidebar included
+300  mouse down 120 111      # the mouse on the window: down / move / up, in layout units
+100  mouse up 120 111        #   (screen centre = 330 320; this is the Yellow pill)
+300  mouse wheel 780 -5      # scroll wheel at x (sidebar: x > 660), -5 = five notches down
+300  quit
```

Momentum scrolling depends on frame timing, so a long scroll can land a little differently between
runs. Prefer short gestures and fresh data folders for repeatable scripts.

## What's real and what's pretend

| Hardware / API | In DasSim |
|---|---|
| Display (M5GFX) | Real drawing into a 466×466 panel, shown inside the StopWatch outline |
| Touch | Mouse, or scripted gestures |
| Buttons | Keys; `digitalRead()` on the board's button pins works too |
| RTC (`M5.Rtc`) | Fake RX8130 on the Mac clock; whatever the firmware sets is kept as an offset |
| `time()`, time zones | A pretend system clock: starts at 1970 like the ESP32, `M5.begin()` copies the RTC in, `settimeofday()` and NTP move it (never the Mac's clock); `setenv("TZ")`/`tzset()` work as on the watch |
| Battery, charging | Adjustable (`[` `]` `C`, `--battery`, `--charging`) |
| Vibration | Logged as `bzz` in the terminal |
| Preferences (NVS) | One readable text file per namespace in `<data>/nvs/` |
| LittleFS / SPIFFS | A real folder, `<data>/littlefs/` |
| Wi-Fi | Pretend radio: joins take ~1 s; password `wrong` fails with AUTH_FAIL, SSID `missing` with NO_AP_FOUND; scans list made-up networks |
| Wi-Fi hotspot (soft AP) | Pretend: a "phone" joins when a browser opens the firmware's web page, or with Join and open setup |
| HTTPClient / https | Real requests through libcurl, once the firmware has "joined" Wi-Fi |
| Firmware updates (`Update`, `esp_ota_*`) | Downloads and checks (SHA-256, signatures) are real; the image is saved to `<data>/ota/` and never run. After the restart it looks like the watch went back to the old version; `DASSIM_OTA_TRIAL=1` plays the first start of a new one |
| WebServer | A real HTTP server; open `http://localhost/` (or the next free port it prints) in the Mac's browser, or from a phone on the same network |
| Captive-portal DNS | Accepted and ignored; redirects to the hotspot address go to `localhost` instead |
| QR codes (M5GFX) | Drawn as on the watch; the sidebar shows what they say (see above) |
| mDNS | Advertised for real through Bonjour |
| SNTP / `configTzTime` | Completes at once (the Mac clock is already synced) |
| NimBLE | Pretend stack with one fake iPhone (`I`); pairing codes, Pair/Cancel on the phone and confirm on the watch, bonds saved to `<data>/ble_bonds.txt` |
| FreeRTOS tasks, semaphores | pthreads and mutexes |
| `ESP.*`, heap caps, PSRAM | Plausible watch numbers (8 MB PSRAM, ~300 KB heap) |
| `ESP.restart()` | Relaunches the program with the same options |
| Speaker / mic | M5Unified's own SDL audio (untested) |
| IMU | Reads zero (ESP-IDF firmware: no BMI270 on the I2C bus) |
| ESP-IDF GPIO, I2C, NVS, esp_timer | GPIO shares the button pins; I2C reaches the pretend chips above; NVS uses the same files as Preferences; timers are threads |
| ESP-IDF audio (esp_codec_dev) | Plays on the Mac's speakers; the microphone records silence |
| ESP-IDF Wi-Fi, esp_http_server | Accepted but offline: no radio, and the HTTP server doesn't start yet |
| ESP-IDF FAT (`esp_vfs_fat`) | The mount path (e.g. `/spiflash`) maps to `<data>/fs/spiflash` |
| Brightness, display sleep | Accepted, not shown yet |
| Deep sleep / light sleep | Not simulated |

## How it works

Think of three layers, top to bottom:

1. **Your firmware**, unchanged, compiled with clang for arm64 macOS instead of GCC for Xtensa.
2. **M5Unified + M5GFX in their official "native" mode.** M5Stack already ships an SDL backend
   (`Panel_sdl`) for PC builds. DasSim adds a handful of tagged one-line hooks to the copies in
   `.pio/libdeps` at build time (see `scripts/dassim_patch.py`): window size and bezel for the
   StopWatch, Arduino `String` overloads, a fake RTC, battery values, scripted touches, QR codes. Each one is
   small enough to offer upstream to M5Stack.
3. **DasSim's Arduino/ESP layer** (`include/`, `src/`): the headers your firmware includes
   (`<Arduino.h>`, `<WiFi.h>`, `<Preferences.h>`...) re-implemented on POSIX, libcurl, Bonjour and
   SDL. This is the part that plays the role of the iOS Simulator's runtime frameworks.

`main()` belongs to DasSim. SDL must pump events and draw on the main thread (as AppKit insists),
so your `setup()` and `loop()` run on a second thread, like the Arduino core's `loopTask`.

`scripts/dassim_project.py` runs before the build: it finds Homebrew's SDL2, adds DasSim's headers,
force-includes `<Arduino.h>` in every C++ file (an Xcode prefix header: on the watch,
`<M5Unified.h>` pulls it in, and firmware relies on that) and picks `board_M5StopWatch`.

## Status

Early. Built and tested against DasOrb, which builds unmodified and runs its watch faces, home
screen (Recents and the app carousel), settings, Charm and AI screens. The README screenshots come
from DasSim's own `--script` shots. Other boards would need their size and bezel added in
`dassim_configure_panel()` (`src/DasSim.cpp`).

## License

MIT. See [LICENSE](LICENSE).
