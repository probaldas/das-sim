// DasSim core: fake hardware state, keyboard controls, window shape, screenshots.
#include "DasSim.h"
#include "qr_link.h"

#include <M5Unified.h>
#include <SDL.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <vector>

#ifndef DASSIM_APP_NAME
#define DASSIM_APP_NAME "firmware"
#endif

namespace dassim {
void bleTogglePhone();  // NimBLE.cpp
void blePhoneAnswer(bool accept);
void blePhoneMedia(int amsCommand);
bool loadScript(const char* path);  // script.cpp
void runScript();
void simKey(int sym);
void installWindowEvents();  // window.cpp
void toggleSidebar();
void setWindowScale(float k);
bool setAppearance(const char* name);  // window.cpp
void requestWindowShot(const char* path);
bool parseDuration(const char* s, long long* seconds);  // clock.cpp
void setOffFor(long long seconds);
void setRtcError(long long seconds);
void setNtpDelayMs(long ms);
void printClockOptions();

namespace {
State g_state;
std::string g_dataDir;
std::string g_appName = DASSIM_APP_NAME;
std::atomic<bool> g_quit{false};
std::atomic<bool> g_screenshotRequested{false};
// Automation (handy for scripts and CI): --screenshot-at <ms> <file>, --exit-at <ms>.
long g_shotAtMs = -1, g_exitAtMs = -1, g_winShotAtMs = -1;
std::string g_shotPath, g_winShotPath;
uint32_t g_startMs = 0;

// Emulated GPIOs M5Unified reads for buttons in its PC build:
// 39 = BtnA, 38 = BtnB, 37 = BtnC, 36 = BtnPWR.
constexpr int kGpioBtnA = 39, kGpioBtnB = 38, kGpioBtnPWR = 36;

void mkdirs(const std::string& path) {
  std::string cur;
  for (size_t i = 0; i < path.size(); ++i) {
    cur += path[i];
    if (path[i] == '/' && i > 0) mkdir(cur.c_str(), 0755);
  }
  mkdir(path.c_str(), 0755);
}

void clampBattery() {
  if (g_state.batteryLevel < 0) g_state.batteryLevel = 0;
  if (g_state.batteryLevel > 100) g_state.batteryLevel = 100;
}

void printStatus() {
  std::printf("[DasSim] battery %d%%%s, Wi-Fi %s\n", g_state.batteryLevel,
              g_state.charging ? " (charging)" : "", g_state.wifiConnected ? "on" : "off");
  std::fflush(stdout);
}

}  // namespace

// The simulator's own keys (also used by scripts: "key c").
void simKey(int sym) {
  switch (sym) {
    case SDLK_LEFTBRACKET:  g_state.batteryLevel -= 10; clampBattery(); printStatus(); break;
    case SDLK_RIGHTBRACKET: g_state.batteryLevel += 10; clampBattery(); printStatus(); break;
    case SDLK_c:
      g_state.charging = !g_state.charging;
      g_state.usbPower = g_state.charging;
      printStatus();
      break;
    case SDLK_w:
      g_state.wifiConnected = !g_state.wifiConnected;
      printStatus();
      break;
    case SDLK_i:
      bleTogglePhone();
      break;
    case SDLK_s:
    case SDLK_F12:
      g_screenshotRequested = true;
      break;
    case SDLK_h:
      toggleSidebar();
      break;
    // The fake iPhone's card: pairing prompt and media controls.
    case SDLK_RETURN:
    case SDLK_KP_ENTER: blePhoneAnswer(true); break;
    case SDLK_ESCAPE:   blePhoneAnswer(false); break;
    case SDLK_SPACE:    blePhoneMedia(2); break;  // play/pause
    case SDLK_PERIOD:   blePhoneMedia(3); break;  // next
    case SDLK_COMMA:    blePhoneMedia(4); break;  // previous
    case SDLK_EQUALS:   blePhoneMedia(5); break;  // volume up
    case SDLK_MINUS:    blePhoneMedia(6); break;  // volume down
    // The QR code on screen: open its link (never automatic), or copy it.
    case SDLK_o: qr::open(); break;
    case SDLK_l: qr::copy(); break;
    default: break;
  }
}

State& state() { return g_state; }

void setBatteryLevel(int percent) {
  if (percent == g_state.batteryLevel) return;
  g_state.batteryLevel = percent;
  clampBattery();
  printStatus();
}

const std::string& dataDir() {
  if (g_dataDir.empty()) {
    const char* home = std::getenv("HOME");
    g_dataDir = std::string(home ? home : ".") + "/Library/Application Support/DasSim/" + g_appName;
  }
  return g_dataDir;
}

void parseArgs(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--data-dir") && i + 1 < argc) g_dataDir = argv[++i];
    else if (!std::strcmp(argv[i], "--name") && i + 1 < argc) g_appName = argv[++i];
    else if (!std::strcmp(argv[i], "--battery") && i + 1 < argc) g_state.batteryLevel = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--charging")) g_state.charging = g_state.usbPower = true;
    else if (!std::strcmp(argv[i], "--offline")) g_state.wifiConnected = false;
    else if ((!std::strcmp(argv[i], "--off-for") || !std::strcmp(argv[i], "--rtc-error")) && i + 1 < argc) {
      long long s;
      bool off = !std::strcmp(argv[i], "--off-for");
      if (!parseDuration(argv[++i], &s)) { std::fprintf(stderr, "DasSim: %s wants a duration like 6h, 90m, -2h\n", argv[i - 1]); std::exit(2); }
      if (off) setOffFor(s); else setRtcError(s);
    } else if (!std::strcmp(argv[i], "--ntp-delay") && i + 1 < argc) setNtpDelayMs(std::atol(argv[++i]));
    else if (!std::strcmp(argv[i], "--screenshot-at") && i + 2 < argc) {
      g_shotAtMs = std::atol(argv[++i]);
      g_shotPath = argv[++i];
    } else if (!std::strcmp(argv[i], "--window-shot-at") && i + 2 < argc) {
      g_winShotAtMs = std::atol(argv[++i]);
      g_winShotPath = argv[++i];
    } else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) setWindowScale((float)std::atof(argv[++i]));
    else if (!std::strcmp(argv[i], "--appearance") && i + 1 < argc) {
      if (!setAppearance(argv[++i])) { std::fprintf(stderr, "DasSim: --appearance wants auto, light or dark\n"); std::exit(2); }
    } else if (!std::strcmp(argv[i], "--exit-at") && i + 1 < argc) g_exitAtMs = std::atol(argv[++i]);
    else if (!std::strcmp(argv[i], "--script") && i + 1 < argc) loadScript(argv[++i]);
    else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
      std::printf(
          "DasSim options:\n"
          "  --data-dir <dir>          where NVS/LittleFS/screenshots go\n"
          "  --name <app>              app name for the default data dir\n"
          "  --battery <0-100>         starting battery level\n"
          "  --charging                start on USB power\n"
          "  --offline                 start with Wi-Fi unavailable\n"
          "  --off-for <time>          pretend the watch was off this long (6h, 90m, 2d):\n"
          "                            the world and the RTC run that far ahead of the Mac\n"
          "  --rtc-error <time>        the RTC reads this far off at boot (-2h = early)\n"
          "  --ntp-delay <ms>          the time server answers this long after it's asked\n"
          "  --script <file>           scripted taps, swipes, buttons, screenshots\n"
          "  --scale <x>               window size, 1 = real pixels (default)\n"
          "  --appearance <a>          window look: auto (follow macOS, default), light or dark\n"
          "  --screenshot-at <ms> <f>  save a screenshot after <ms>\n"
          "  --window-shot-at <ms> <f> save the whole window (frame and sidebar) after <ms>\n"
          "  --exit-at <ms>            quit after <ms>\n");
      std::exit(0);
    }
  }
  clampBattery();
  mkdirs(dataDir());
  printClockOptions();
}

void onFirmwareStart() {
  // Keys -> the emulated GPIOs M5Unified reads for buttons.
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_a, kGpioBtnA);
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_b, kGpioBtnB);
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_p, kGpioBtnPWR);
  installWindowEvents();
  g_startMs = SDL_GetTicks();
  std::printf("[DasSim] %s, data in \"%s\". H hides the sidebar.\n", g_appName.c_str(),
              dataDir().c_str());
  std::fflush(stdout);
}

void onLoopPass() {
  if (g_screenshotRequested.exchange(false)) saveScreenshot();
  runScript();
  long now = (long)(SDL_GetTicks() - g_startMs);
  if (g_shotAtMs >= 0 && now >= g_shotAtMs) {
    g_shotAtMs = -1;
    saveScreenshot(g_shotPath.c_str());
  }
  if (g_winShotAtMs >= 0 && now >= g_winShotAtMs) {
    g_winShotAtMs = -1;
    requestWindowShot(g_winShotPath.c_str());
  }
  if (g_exitAtMs >= 0 && now >= g_exitAtMs) requestQuit();
}

void requestQuit() {
  g_quit = true;
  SDL_Event q{};
  q.type = SDL_QUIT;
  SDL_PushEvent(&q);  // closes the window so main() returns
}

bool quitRequested() { return g_quit; }

// Set when firmware builds its own StopWatch display (see window.cpp).
static lgfx::LGFX_Device* g_screenDevice = nullptr;
lgfx::LGFX_Device* screenDevice() { return g_screenDevice; }
void setScreenPanel(lgfx::Panel_Device* panel) {
  if (!g_screenDevice) g_screenDevice = new lgfx::LGFX_Device();
  g_screenDevice->setPanel(panel);
}

bool saveScreenshot(const char* path) {
  std::string out;
  if (path) {
    out = path;
  } else {
    char name[64];
    std::time_t t = std::time(nullptr);
    std::strftime(name, sizeof(name), "/screenshot-%Y%m%d-%H%M%S.png", std::localtime(&t));
    out = dataDir() + name;
  }
  size_t len = 0;
  // ESP-IDF firmware draws on its own display device, not M5.Display.
  lgfx::LGFX_Device& d = screenDevice() ? *screenDevice() : (lgfx::LGFX_Device&)M5.Display;
  void* png = d.createPng(&len, 0, 0, d.width(), d.height());
  if (!png) {
    std::printf("[DasSim] screenshot FAILED: could not encode PNG\n");
    return false;
  }
  FILE* f = std::fopen(out.c_str(), "wb");
  bool ok = f && std::fwrite(png, 1, len, f) == len;
  if (f) std::fclose(f);
  free(png);
  std::printf("[DasSim] screenshot %s: %s\n", ok ? "saved" : "FAILED", out.c_str());
  std::fflush(stdout);
  return ok;
}

// Board button pins -> the emulated pins the keys drive.
int buttonPinAlias(int pin) {
  switch (M5.getBoard()) {
    case m5gfx::board_t::board_M5StopWatch:
    case m5gfx::board_t::board_unknown:  // M5.begin() never ran: ESP-IDF firmware on the StopWatch
      if (pin == 2) return kGpioBtnA;  // KEYA, yellow
      if (pin == 1) return kGpioBtnB;  // KEYB, blue
      break;
    default: break;
  }
  return -1;
}

}  // namespace dassim

