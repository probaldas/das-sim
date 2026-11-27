// DasSim core: fake hardware state, keyboard controls, window shape, screenshots.
#include "DasSim.h"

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
bool loadScript(const char* path);  // script.cpp
void runScript();
void simKey(int sym);

namespace {
State g_state;
std::string g_dataDir;
std::string g_appName = DASSIM_APP_NAME;
std::atomic<bool> g_quit{false};
std::atomic<bool> g_screenshotRequested{false};
// Automation (handy for scripts and CI): --screenshot-at <ms> <file>, --exit-at <ms>.
long g_shotAtMs = -1, g_exitAtMs = -1;
std::string g_shotPath;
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

// Sees every SDL event before M5GFX does (runs on the main thread). We only
// read keys here; M5GFX still turns mouse into touch and keys into buttons.
int eventWatch(void*, SDL_Event* e) {
  if (e->type == SDL_KEYDOWN && !e->key.repeat) simKey(e->key.keysym.sym);
  return 0;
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
      std::printf(
          "[DasSim] keys: A/Left = yellow button, B/Down = blue button, P/Up = power button,\n"
          "         mouse = touch, [ ] = battery -/+10%%, C = charging, W = Wi-Fi on/off,\n"
          "         I = fake iPhone connects/disconnects over Bluetooth,\n"
          "         S/F12 = screenshot, H = this help\n");
      std::fflush(stdout);
      break;
    default: break;
  }
}

namespace {

// Round bezel drawn over the panel: transparent inside the 466 px circle,
// a soft grey ring, black corners. Pixel format matches Panel_sdl (RGBA in a
// native uint32: R in the top byte).
std::vector<uint32_t> g_frame;

void buildRoundFrame(int panel, int border) {
  const int size = panel + border * 2;
  g_frame.assign(size * size, 0);
  const float c = size / 2.0f;
  const float rIn = panel / 2.0f;
  const float rOut = rIn + border * 0.75f;
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      float d = std::sqrt((x + 0.5f - c) * (x + 0.5f - c) + (y + 0.5f - c) * (y + 0.5f - c));
      uint32_t r = 0, g = 0, b = 0, a = 0;
      if (d >= rIn - 0.5f) {
        float edgeIn = std::fmin(1.0f, d - (rIn - 0.5f));  // anti-aliased inner edge
        if (d < rOut) {
          float t = (d - rIn) / (rOut - rIn);  // 0 at the glass, 1 at the outer edge
          uint32_t v = (uint32_t)(48 + 40 * std::sin(t * 3.14159f));
          r = g = b = v;
          a = (uint32_t)(255 * edgeIn);
        } else {
          float edgeOut = std::fmin(1.0f, d - rOut);  // ring fades to black
          uint32_t v = (uint32_t)(48 * (1.0f - edgeOut));
          r = g = b = v;
          a = 255;
        }
      }
      g_frame[y * size + x] = (r << 24) | (g << 16) | (b << 8) | a;
    }
  }
}
}  // namespace

State& state() { return g_state; }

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
    else if (!std::strcmp(argv[i], "--screenshot-at") && i + 2 < argc) {
      g_shotAtMs = std::atol(argv[++i]);
      g_shotPath = argv[++i];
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
          "  --script <file>           scripted taps, swipes, buttons, screenshots\n"
          "  --screenshot-at <ms> <f>  save a screenshot after <ms>\n"
          "  --exit-at <ms>            quit after <ms>\n");
      std::exit(0);
    }
  }
  clampBattery();
  mkdirs(dataDir());
}

void onFirmwareStart() {
  // Keys -> the emulated GPIOs M5Unified reads for buttons.
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_a, kGpioBtnA);
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_b, kGpioBtnB);
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_p, kGpioBtnPWR);
  SDL_AddEventWatch(eventWatch, nullptr);
  g_startMs = SDL_GetTicks();
  std::printf("[DasSim] %s, data in \"%s\". Press H in the window for keys.\n", g_appName.c_str(),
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
  if (g_exitAtMs >= 0 && now >= g_exitAtMs) requestQuit();
}

void requestQuit() {
  g_quit = true;
  SDL_Event q{};
  q.type = SDL_QUIT;
  SDL_PushEvent(&q);  // closes the window so main() returns
}

bool quitRequested() { return g_quit; }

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
  void* png = M5.Display.createPng(&len, 0, 0, M5.Display.width(), M5.Display.height());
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
      if (pin == 2) return kGpioBtnA;  // KEYA, yellow
      if (pin == 1) return kGpioBtnB;  // KEYB, blue
      break;
    default: break;
  }
  return -1;
}

}  // namespace dassim

// Called by the one-line DasSim hook in M5GFX's SDL init, before the window
// exists: choose the panel size and the bezel for the board.
extern "C" void dassim_configure_panel(void* panel, int board, int_fast16_t* w, int_fast16_t* h) {
  auto* p = static_cast<lgfx::Panel_sdl*>(panel);
  if (board == m5gfx::board_t::board_M5StopWatch) {
    constexpr int kPanel = 466, kBorder = 24;
    *w = kPanel;
    *h = kPanel;
    dassim::buildRoundFrame(kPanel, kBorder);
    p->setFrameImage(dassim::g_frame.data(), kPanel + kBorder * 2, kPanel + kBorder * 2, kBorder, kBorder);
    p->setWindowTitle("DasSim - M5Stack StopWatch");
  }
}
