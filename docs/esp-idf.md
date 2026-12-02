# ESP-IDF firmware in DasSim

DasSim started out running Arduino firmware built on M5Unified. Firmware written straight
against **ESP-IDF** (Espressif's own SDK: an `app_main()`, FreeRTOS tasks, its own chip
drivers) runs too. In Apple terms: DasSim first only shipped UIKit; now it also ships the
lower-level frameworks underneath, so an app written against those runs as well.

The proof is M5Stack's own **factory firmware** for the StopWatch, the one the watch ships
with. It builds from M5Stack's source, unmodified, and runs in the DasSim window.

![M5Stack's factory firmware in DasSim](factory-firmware.png)

## Run the factory firmware

M5Stack publishes it as
[m5stack/M5StopWatch-UserDemo](https://github.com/m5stack/M5StopWatch-UserDemo) (MIT
license). `targets/stopwatch-factory` builds it.

1. **Set up once.** From `targets/stopwatch-factory`:

   ```bash
   ./setup.sh
   ```

   It clones the firmware to `stopwatch-factory/src` next to your DasSim folder (for example
   `~/Develop/Projects/stopwatch-factory`), fetches its components with its own
   `fetch_repos.py`, and bakes its images into `stopwatch-factory/generated` the way its CMake
   build does. Nothing inside the firmware is changed.

2. **Run it:**

   ```bash
   pio run -t exec
   ```

   The first build takes about a minute.

3. **Use it:**
   - The first five launches show M5Stack's tip "Long press A & B buttons to return home", and
     the launcher waits until you do it: hold the **A** and **B** keys together for a second.
     (Clicking the pills presses one button at a time, so use the keys.)
   - Click or drag on the screen to touch. Swipe left or right in the launcher, click an icon
     to open an app, hold A+B to go back home.
   - Its settings and files live in `~/Library/Application Support/DasSim/StopWatchFactory/`.
     Delete that folder to start fresh (first launch again).

What works: the launcher and all nine apps (alarm clock, watch face, stopwatch, badge, IMU,
FFT, lucky wheel, settings, FluidBox), touch, both buttons, the clock (from DasSim's pretend
RTC), the battery level (from the sidebar), settings that survive a relaunch, and sound on the
Mac's speakers. What doesn't (yet): see [Not simulated yet](#not-simulated-yet).

## Your own ESP-IDF firmware

Make a target folder like `targets/stopwatch-factory`, with a `platformio.ini` along these
lines:

```ini
[platformio]
src_dir = ../../../my-firmware/main        ; the folder with app_main()

[env:sim]
platform = native
custom_dassim_framework = espidf          ; <- ESP-IDF mode
extra_scripts = pre:../../scripts/dassim_project.py
lib_compat_mode = off                     ; ESP-IDF components don't list "native"
lib_deps =
    symlink://../..
    m5stack/M5Unified
    m5stack/M5GFX
    ; your firmware's components that have a library.json, as symlink:// paths
build_flags =
    -std=gnu++20
    -DDASSIM_APP_NAME=\"MyFirmware\"
    ; CONFIG_ options your code reads that DasSim's sdkconfig.h doesn't define
custom_dassim_embed_files = ...           ; what CMake's EMBED_FILES lists
custom_dassim_embed_txtfiles = ...        ; what CMake's EMBED_TXTFILES lists
```

What ESP-IDF mode changes:

- DasSim calls your `app_main()` (on the firmware thread) instead of `setup()` and `loop()`.
- No `<Arduino.h>` is forced into your files, and ArduinoJson doesn't expect Arduino `String`.
- ESP-IDF's headers come from DasSim's `include/idf` (see the list below).
- Files from `EMBED_FILES` / `EMBED_TXTFILES` get the same `_binary_<name>_start` /
  `_binary_<name>_end` symbols as on the watch (text files end with a NUL).

A component without a `library.json` can be built from a small one in your target's `lib/`
folder: see `targets/stopwatch-factory/lib/BMI270/library.json`.

## Supported ESP-IDF APIs

DasSim implements the parts of ESP-IDF that StopWatch firmware uses. A header that isn't listed
isn't there yet; the build will say which one is missing.

### System

| Header | What you get in DasSim |
|---|---|
| `freertos/FreeRTOS.h`, `task.h` | Tasks are threads. `vTaskDelay`, `vTaskDelayUntil`, tick count (1 tick = 1 ms), task notifications (`xTaskNotifyGive`, `ulTaskNotifyTake`, `xTaskNotify`, `xTaskNotifyWait`), critical sections, `xPortGetCoreID` |
| `freertos/semphr.h` | Mutexes, recursive mutexes, binary and counting semaphores, the `Static` and `FromISR` variants |
| `freertos/queue.h` | Copy-in, copy-out queues |
| `freertos/event_groups.h` | Set, clear, wait for any or all bits |
| `esp_timer.h` | `esp_timer_get_time`, one-shot and periodic timers (each runs on its own thread) |
| `esp_system.h`, `esp_mac.h`, `esp_random.h` | `esp_restart` (relaunches DasSim), a fixed made-up MAC, real randomness, `esp_reset_reason` (power-on) |
| `esp_heap_caps.h` | `heap_caps_malloc` / `calloc` / `aligned_alloc` / `free` (the caps are ignored: the Mac has one kind of memory), plausible free-heap numbers |
| `esp_err.h`, `esp_check.h` | Error codes, `esp_err_to_name`, `ESP_ERROR_CHECK`, `ESP_RETURN_ON_ERROR` and friends |
| `esp_log.h` | `ESP_LOGE` … `ESP_LOGV`, printed like the watch's serial log |
| `esp_attr.h`, `esp_idf_version.h`, `esp_memory_utils.h`, `esp_bit_defs.h` | Attributes compile away; reports ESP-IDF 5.5.5 |
| `sdkconfig.h` | The StopWatch's basics (`CONFIG_IDF_TARGET_ESP32S3`, `CONFIG_FREERTOS_HZ`, PSRAM, flash size, `CONFIG_WL_SECTOR_SIZE`). Add your own `CONFIG_` options with `-D` |

### Storage

| Header | What you get in DasSim |
|---|---|
| `nvs_flash.h`, `nvs.h` | Real NVS: integers, strings and blobs, kept in the same `<data>/nvs/<namespace>.nvs` files Arduino's `Preferences` uses. `nvs_flash_erase` empties them |
| `esp_vfs_fat.h`, `wear_levelling.h` | Mounting a FAT partition at a path such as `/spiflash` maps that path to `<data>/fs/spiflash`; `fopen`, `stat`, `mkdir`, `opendir`, `rename`, `unlink`, `remove` and `access` on it then use that folder |

### Hardware

| Header | What you get in DasSim |
|---|---|
| `driver/gpio.h` | Reading the StopWatch's button pins (A = GPIO 2, B = GPIO 1) follows the A/B keys; outputs are remembered. Interrupt handlers are accepted but never fire |
| `driver/i2c_master.h`, `driver/i2c.h`, `i2c_bus.h` | A pretend I2C bus, through all three APIs (new master driver, legacy driver, Espressif's `i2c_bus` component). The chips on it are listed below |
| `driver/i2s_std.h` | Channels accept their settings; raw reads and writes keep real-time pace |
| `esp_codec_dev.h`, `esp_codec_dev_defaults.h` (ES8311) | Playback goes to the Mac's speakers (volume and mute work). Recording returns silence |
| `esp_dsp.h` | The FFT routines (`dsps_fft2r_fc32`, `dsps_bit_rev_fc32`) and the Hann window, in plain C |
| M5GFX `Panel_AMOLED` + `Bus_SPI` | Firmware that builds its own display device for the StopWatch's AMOLED draws into the DasSim window. Panel commands (brightness, init lists) are accepted and ignored |

The pretend chips on the I2C bus, at the StopWatch's addresses:

| Address | Chip | In DasSim |
|---|---|---|
| `0x15` | CST820 touch panel | The mouse, or scripted touches |
| `0x32` | RX8130 RTC | DasSim's pretend RTC: honours `--off-for` and `--rtc-error`, keeps whatever time the firmware sets |
| `0x4F` | M5IOE1 IO expander | Outputs read back what was written, inputs read high |
| `0x6E` | M5PM1 power chip | Battery voltage follows the sidebar's battery level |

Any other address doesn't answer, like an empty socket, and firmware sees "no device". Run
with `DASSIM_I2C_TRACE=1` to print every transfer (address, bytes out, bytes in).

### Network

| Header | What you get in DasSim |
|---|---|
| `esp_wifi.h`, `esp_netif.h`, `esp_event.h` | Calls succeed but there's no radio, so the watch stays offline |
| `wifi_manager.h`, `ssid_manager.h` (78/esp-wifi-connect) | The station reports "scanning" and never connects; saved networks are kept in NVS |
| `esp_http_server.h` | Not served yet: `httpd_start` fails, so firmware takes its "couldn't start the web server" path. `httpd_query_key_value` and wildcard URI matching work |
| `dns_server.h` | Accepted and ignored |

## Not simulated yet

- **IMU:** no BMI270 on the pretend bus, so motion reads zero (the factory firmware's IMU app
  shows nothing; FluidBox falls straight down).
- **Microphone:** records silence (the FFT app stays flat).
- **Wi-Fi and the web server:** offline, so the factory firmware's badge upload page can't be
  opened. The sidebar's "Wi-Fi network" switch only applies to Arduino firmware.
- **CST9217 touch** (the newer C152-V11 watches) isn't on the bus; firmware falls back to CST820.
- **Power button and charging state** aren't wired to the pretend power chip.
- **GPIO interrupts, deep sleep, OTA, Bluetooth** for ESP-IDF firmware.

## How it fits together

- `scripts/dassim_project.py` reads `custom_dassim_framework`, sets up the include paths and
  writes the embedded files.
- `include/idf/` holds the ESP-IDF headers; `src/idf_*.cpp` implements them (`idf_core`,
  `idf_nvs`, `idf_gpio`, `idf_i2c`, `idf_audio`, `idf_net`, `idf_vfs`, `idf_main`).
- `scripts/dassim_patch.py` keeps M5GFX and M5Unified on their Mac code paths even though
  ESP-IDF headers are now present (their `__has_include` checks for DasSim's ESP-IDF headers
  become `0`), shares two ESP-IDF types with M5Unified, and renames M5Unified's `Button_Class`
  in ESP-IDF builds so a firmware's own copy of it links.
- Arduino firmware is unaffected: it never includes these headers, and `idf_main.cpp` (the
  `setup()` that calls `app_main()`) is only linked when the firmware has no `setup()` of its
  own.

The factory firmware's bundled fmt 11.0 doesn't compile with Apple clang 21 (fixed in fmt
11.1); `targets/stopwatch-factory/fmt_compat.h` works around it for that target only.
