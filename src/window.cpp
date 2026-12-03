// The simulator window: sizes it, draws the panel inside the StopWatch chrome,
// and routes the mouse (touch on the screen, clicks on the pills and sidebar).
//
// M5GFX's SDL panel still owns the window and the event loop. Two small hooks
// patched into it (scripts/dassim_patch.py) hand drawing over to us:
//   dassim_window_dirty()   "redraw now?", asked every pass of the loop
//   dassim_render_window()  draws one frame (panel texture + chrome texture)
// Mouse events never reach M5GFX: an SDL event filter takes them here, and
// touches go to the firmware through the same hook scripted touches use.
// Everything here runs on the main thread, except mouseTouch(), which the
// firmware thread calls when M5.update() reads the touch panel.
#include <M5GFX.h>
#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "DasSim.h"
#include "window_ui.h"

namespace dassim {
void simKey(int sym);              // DasSim.cpp
void setBatteryLevel(int percent);  // DasSim.cpp
bool blePhoneConnected();           // NimBLE.cpp
void blePhoneCard(ui::PhoneCard* out);

namespace {
using namespace ui;

constexpr int kPins[3] = {39, 38, 36};  // emulated GPIOs for BtnA, BtnB, BtnPWR

bool g_enabled = false;        // the board has a chrome (StopWatch)
float g_wantScale = 1.0f;      // --scale
int g_appearance = 0;          // --appearance: 0 = follow macOS, 1 = light, 2 = dark
std::atomic<bool> g_sidebarWanted{true};
bool g_sidebarShown = true;    // what the window is sized for
bool g_sized = false;

// Layout -> window points: point = origin + layout * k.
float g_k = 1, g_originX = 0, g_originY = 0;

// Mouse.
int g_hover = kHitNone, g_active = kHitNone;
float g_scroll = 0;
float g_mouseX = -1, g_mouseY = -1;  // last mouse position (layout units), for the wheel  // sidebar scroll (layout units), clamped in currentView()
bool g_touching = false;
std::mutex g_touchLock;
int g_touchX = 0, g_touchY = 0;
bool g_touchDown = false;

// Chrome cache.
View g_lastView;
bool g_haveView = false;
SDL_Texture* g_chrome = nullptr;
int g_chromeW = 0, g_chromeH = 0;
std::vector<uint32_t> g_pixels;

// Window screenshot request (path), taken at the next frame.
std::mutex g_shotLock;
std::string g_shotPath;

View currentView() {
  View v;
  const State& s = state();
  v.dark = g_appearance ? g_appearance == 2 : systemIsDark();
  v.sidebar = g_sidebarShown;
  v.battery = s.batteryLevel;
  v.charging = s.charging;
  v.wifi = s.wifiConnected;
  v.phone = blePhoneConnected();
  for (int i = 0; i < 3; ++i) v.pressed[i] = !lgfx::gpio_in(kPins[i]);  // buttons are active low
  v.hover = g_hover;
  v.active = g_active;
  blePhoneCard(&v.phoneCard);
  v.qr = qr::current();
  v.copied = v.qr.kind != qr::Kind::None && qr::recentlyCopied();
  v.opened = qr::recentlyOpened();
  // Keep the sidebar scroll inside its content (cards come and go).
  float maxScroll = std::fmax(0.0f, sidebarContentHeight(v) - kLayoutH);
  g_scroll = std::fmin(maxScroll, std::fmax(0.0f, g_scroll));
  v.scroll = g_sidebarShown ? std::round(g_scroll) : 0;
  return v;
}

void toLayout(float px, float py, float* x, float* y) {
  *x = (px - g_originX) / g_k;
  *y = (py - g_originY) / g_k;
}

bool onScreen(float x, float y) {
  float dx = x - kPanelCX, dy = y - kPanelCY;
  return dx * dx + dy * dy <= (kPanelSize / 2 + 2) * (kPanelSize / 2 + 2);
}

void setTouch(float x, float y, bool down) {
  std::lock_guard<std::mutex> l(g_touchLock);
  g_touchX = (int)std::lround(std::fmin(kPanelSize - 1, std::fmax(0.0f, x - kPanelX)));
  g_touchY = (int)std::lround(std::fmin(kPanelSize - 1, std::fmax(0.0f, y - kPanelY)));
  g_touchDown = down;
}

int pinFor(int hit) { return hit == kHitBtnA ? kPins[0] : hit == kHitBtnB ? kPins[1] : kPins[2]; }

void setBatteryFromBar(float fraction) { setBatteryLevel((int)std::lround(fraction * 20) * 5); }

void click(int hit) {
  switch (hit) {
    case kHitBatteryDown: simKey(SDLK_LEFTBRACKET); break;
    case kHitBatteryUp: simKey(SDLK_RIGHTBRACKET); break;
    case kHitCharging: simKey(SDLK_c); break;
    case kHitWifi: simKey(SDLK_w); break;
    case kHitPhone: simKey(SDLK_i); break;
    case kHitScreenshot: simKey(SDLK_s); break;
    case kHitHideSidebar:
    case kHitShowSidebar: simKey(SDLK_h); break;
    case kHitPhonePair: simKey(SDLK_RETURN); break;
    case kHitPhoneCancel: simKey(SDLK_ESCAPE); break;
    case kHitPhonePlay:
    case kHitNowPlaying: simKey(SDLK_SPACE); break;
    case kHitPhonePrev: simKey(SDLK_COMMA); break;
    case kHitPhoneNext: simKey(SDLK_PERIOD); break;
    case kHitPhoneVolDown: simKey(SDLK_MINUS); break;
    case kHitPhoneVolUp: simKey(SDLK_EQUALS); break;
    case kHitQrOpen: simKey(SDLK_o); break;
    case kHitQrCopy: simKey(SDLK_l); break;
    default: break;
  }
}

void updateCursor() {
  static SDL_Cursor* hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
  static SDL_Cursor* arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
  SDL_SetCursor(g_hover != kHitNone || g_active != kHitNone ? hand : arrow);
}

// Sees every SDL event before M5GFX does. Return 0 to swallow it.
int eventFilter(void*, SDL_Event* e) {
  switch (e->type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
      SDL_Keycode k = e->key.keysym.sym;
      // M5GFX maps the arrow keys to buttons by default; DasSim uses one key per button.
      if (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN) return 0;
      if (e->type == SDL_KEYDOWN && !e->key.repeat && !(e->key.keysym.mod & (KMOD_GUI | KMOD_CTRL))) simKey(k);
      if (e->type == SDL_KEYDOWN && k == SDLK_s && (e->key.keysym.mod & KMOD_GUI)) simKey(SDLK_s);  // Cmd+S
      return 1;
    }
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEMOTION: {
      if (!g_enabled) return 1;
      float x, y;
      if (e->type == SDL_MOUSEMOTION) toLayout((float)e->motion.x, (float)e->motion.y, &x, &y);
      else toLayout((float)e->button.x, (float)e->button.y, &x, &y);
      g_mouseX = x;
      g_mouseY = y;
      View v = currentView();
      float fraction = 0;
      int hit = hitTest(v, x, y, &fraction);
      bool left = e->type != SDL_MOUSEMOTION && e->button.button == SDL_BUTTON_LEFT;

      if (e->type == SDL_MOUSEBUTTONDOWN && left) {
        if (onScreen(x, y) && hit == kHitNone) {
          g_touching = true;
          setTouch(x, y, true);
        } else if (hit != kHitNone) {
          g_active = hit;
          if (isButtonHit(hit)) lgfx::gpio_lo(pinFor(hit));
          if (hit == kHitBatteryBar) setBatteryFromBar(fraction);
        }
      } else if (e->type == SDL_MOUSEMOTION) {
        if (g_touching) setTouch(x, y, true);
        if (g_active == kHitBatteryBar) {
          float f = (x - (kStageW + 18)) / (kSidebarW - 36);
          setBatteryFromBar(std::fmin(1.0f, std::fmax(0.0f, f)));
        }
        g_hover = g_touching ? kHitNone : hit;
      } else if (e->type == SDL_MOUSEBUTTONUP && left) {
        if (g_touching) {
          g_touching = false;
          setTouch(x, y, false);
        } else if (g_active != kHitNone) {
          if (isButtonHit(g_active)) lgfx::gpio_hi(pinFor(g_active));
          else if (g_active == hit && hit != kHitBatteryBar) click(hit);
          g_active = kHitNone;
        }
        g_hover = hit;
      }
      updateCursor();
      return 0;  // M5GFX never sees the mouse
    }
    case SDL_MOUSEWHEEL: {
      // Scroll the sidebar when its content is taller than the window.
      if (!g_enabled || !g_sidebarShown) return 0;
      if (g_mouseX >= kStageW) {
        float dy = e->wheel.preciseY;
        if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) dy = -dy;
        g_scroll -= dy * 24;
        currentView();  // clamps g_scroll
      }
      return 0;
    }
    case SDL_WINDOWEVENT:
      if (e->window.event == SDL_WINDOWEVENT_LEAVE && !g_touching && g_active == kHitNone) g_hover = kHitNone;
      return 1;
    default:
      return 1;
  }
}

// First frame: 1x (or --scale), shrunk if needed to fit the screen.
void sizeWindow(SDL_Window* win, bool first) {
  float lw = layoutWidth(g_sidebarShown);
  int ww, wh;
  SDL_GetWindowSize(win, &ww, &wh);
  if (first) {
    SDL_Rect usable{0, 0, 1440, 900};
    SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &usable);
    float k = std::fmin(g_wantScale, std::fmin((usable.w - 40) / lw, (usable.h - 60) / kLayoutH));
    int w = (int)std::lround(lw * k), h = (int)std::lround(kLayoutH * k);
    SDL_SetWindowSize(win, w, h);
    SDL_SetWindowPosition(win, usable.x + (usable.w - w) / 2, usable.y + (usable.h - h) / 2);
    SDL_SetWindowMinimumSize(win, (int)(kStageW * 0.5f), (int)(kLayoutH * 0.5f));
  } else {
    // Sidebar shown/hidden: keep the scale and the left edge, change the width.
    float k = std::fmin(ww / layoutWidth(!g_sidebarShown), wh / kLayoutH);
    SDL_SetWindowSize(win, (int)std::lround(lw * k), wh);
  }
}

void saveWindowShot(SDL_Renderer* r, int w, int h, const std::string& path) {
  std::vector<uint8_t> rgba((size_t)w * h * 4);
  if (SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ABGR8888, rgba.data(), w * 4) != 0) {
    std::printf("[DasSim] window screenshot FAILED: %s\n", SDL_GetError());
    return;
  }
  bool ok = writePng(path.c_str(), rgba.data(), w, h);
  std::printf("[DasSim] window screenshot %s: %s\n", ok ? "saved" : "FAILED", path.c_str());
  std::fflush(stdout);
}
}  // namespace

// ---- used by DasSim.cpp and script.cpp --------------------------------------

void installWindowEvents() { SDL_SetEventFilter(eventFilter, nullptr); }
void toggleSidebar() { g_sidebarWanted = !g_sidebarWanted; }
void setWindowScale(float k) { if (k >= 0.5f && k <= 4) g_wantScale = k; }
bool setAppearance(const char* name) {
  if (!std::strcmp(name, "auto")) g_appearance = 0;
  else if (!std::strcmp(name, "light")) g_appearance = 1;
  else if (!std::strcmp(name, "dark")) g_appearance = 2;
  else return false;
  return true;
}
void requestWindowShot(const char* path) {
  std::lock_guard<std::mutex> l(g_shotLock);
  g_shotPath = path ? path : "";
}

// Scripted mouse ("mouse down 330 320"): x, y in layout units. For testing
// DasSim's own window UI; the event goes through the same filter as the real mouse.
void scriptMouse(const char* what, float x, float y) {
  SDL_Event e{};
  int px = (int)std::lround(g_originX + x * g_k), py = (int)std::lround(g_originY + y * g_k);
  if (!std::strcmp(what, "move")) {
    e.type = SDL_MOUSEMOTION;
    e.motion.x = px; e.motion.y = py;
  } else if (!std::strcmp(what, "wheel")) {  // "mouse wheel x dy": dy < 0 scrolls down
    scriptMouse("move", x, 320);
    e.type = SDL_MOUSEWHEEL;
    e.wheel.y = (int)y;
    e.wheel.preciseY = y;
  } else {
    e.type = !std::strcmp(what, "down") ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = px; e.button.y = py;
  }
  SDL_PushEvent(&e);
}

bool mouseTouch(lgfx::touch_point_t* tp) {
  std::lock_guard<std::mutex> l(g_touchLock);
  tp->x = (int16_t)g_touchX;
  tp->y = (int16_t)g_touchY;
  tp->size = g_touchDown ? 1 : 0;
  tp->id = 0;
  return true;
}

}  // namespace dassim

// ---- hooks called from M5GFX's Panel_sdl (see dassim_patch.py) ---------------

namespace lgfx { inline namespace v1 {

bool dassim_window_dirty(void) {
  using namespace dassim;
  if (!g_enabled) return false;
  if (g_sidebarWanted != g_sidebarShown || !g_sized) return true;
  {
    std::lock_guard<std::mutex> l(g_shotLock);
    if (!g_shotPath.empty()) return true;
  }
  return !g_haveView || currentView() != g_lastView;
}

bool dassim_render_window(SDL_Renderer* r, SDL_Texture* panel) {
  using namespace dassim;
  using namespace dassim::ui;
  if (!g_enabled) return false;
  SDL_Window* win = SDL_RenderGetWindow(r);
  if (!g_sized) {
    sizeWindow(win, true);
    g_sized = true;
  }
  if (g_sidebarWanted != g_sidebarShown) {
    g_sidebarShown = g_sidebarWanted;
    sizeWindow(win, false);
  }

  int ow, oh, ww, wh;
  SDL_GetRendererOutputSize(r, &ow, &oh);
  SDL_GetWindowSize(win, &ww, &wh);
  float lw = layoutWidth(g_sidebarShown);
  // Fit the layout in the window, once in points (for the mouse) and once in
  // pixels (for drawing; Retina has 2 per point). Computed separately because
  // right after a resize the two sizes can briefly disagree.
  g_k = std::fmin(ww / lw, wh / kLayoutH);
  g_originX = (ww - lw * g_k) / 2;
  g_originY = (wh - kLayoutH * g_k) / 2;
  float px = std::fmin(ow / lw, oh / kLayoutH);  // pixels per layout unit
  int cw = (int)std::lround(lw * px), ch = (int)std::lround(kLayoutH * px);
  float ox = (ow - cw) / 2.0f, oy = (oh - ch) / 2.0f;

  // Redraw the chrome only when what it shows (or its size) changed.
  View v = currentView();
  if (!g_haveView || v != g_lastView || cw != g_chromeW || ch != g_chromeH || !g_chrome) {
    if (cw != g_chromeW || ch != g_chromeH || !g_chrome) {
      if (g_chrome) SDL_DestroyTexture(g_chrome);
      g_chrome = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, cw, ch);
      // Core Graphics gives premultiplied alpha.
      SDL_BlendMode premultiplied = SDL_ComposeCustomBlendMode(
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
      if (SDL_SetTextureBlendMode(g_chrome, premultiplied) != 0) SDL_SetTextureBlendMode(g_chrome, SDL_BLENDMODE_BLEND);
      g_chromeW = cw;
      g_chromeH = ch;
      g_pixels.assign((size_t)cw * ch, 0);
    }
    renderChrome(v, g_pixels.data(), cw, ch, px);
    SDL_UpdateTexture(g_chrome, nullptr, g_pixels.data(), cw * 4);
    g_lastView = v;
    g_haveView = true;
  }

  SDL_SetRenderDrawColor(r, 0x14, 0x14, 0x16, 0xFF);
  SDL_RenderClear(r);
  // Crisp pixels at whole-number zoom, smooth filtering otherwise.
  bool whole = std::fabs(px - std::round(px)) < 0.01f;
  SDL_SetTextureScaleMode(panel, whole ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
  SDL_FRect pd{ox + kPanelX * px, oy + kPanelY * px, kPanelSize * px, kPanelSize * px};
  // A panel memory wider or taller than the round screen (the factory
  // firmware's is 468 x 466) shows its centred square.
  int tw = 0, th = 0;
  SDL_QueryTexture(panel, nullptr, nullptr, &tw, &th);
  int side = std::min(tw, th);
  SDL_Rect src{(tw - side) / 2, (th - side) / 2, side, side};
  SDL_RenderCopyF(r, panel, tw == th ? nullptr : &src, &pd);
  SDL_FRect cd{ox, oy, (float)cw, (float)ch};
  SDL_RenderCopyF(r, g_chrome, nullptr, &cd);

  std::string shot;
  {
    std::lock_guard<std::mutex> l(g_shotLock);
    shot.swap(g_shotPath);
  }
  if (!shot.empty()) saveWindowShot(r, ow, oh, shot);
  return true;
}

}}  // namespace lgfx::v1

// Called by the one-line DasSim hook in M5GFX's SDL init, before the window
// exists: choose the panel size for the board and turn on the chrome.
extern "C" void dassim_configure_panel(void* panel, int board, int_fast16_t* w, int_fast16_t* h) {
  auto* p = static_cast<lgfx::Panel_sdl*>(panel);
  if (board == m5gfx::board_t::board_M5StopWatch) {
    *w = (int)dassim::ui::kPanelSize;
    *h = (int)dassim::ui::kPanelSize;
    // No frame image: DasSim draws the frame itself. The frame size only sets
    // the window's first size (DasSim resizes it on the first frame).
    p->setFrameImage(nullptr, (int)dassim::ui::layoutWidth(true), (int)dassim::ui::kLayoutH,
                     (int)dassim::ui::kPanelX, (int)dassim::ui::kPanelY);
    p->setWindowTitle("DasSim - M5Stack StopWatch");
    dassim::g_enabled = true;
  }
}

namespace dassim { void setScreenPanel(lgfx::Panel_Device* panel); }  // DasSim.cpp

// Called by DasSim's Panel_AMOLED (include/idf/dassim) when ESP-IDF firmware
// builds its own StopWatch display: same window as for M5GFX's board setup.
extern "C" void dassim_configure_amoled(void* panel, int* w, int* h) {
  int_fast16_t fw = *w, fh = *h;
  dassim_configure_panel(panel, m5gfx::board_t::board_M5StopWatch, &fw, &fh);
  // Keep the firmware's own memory size; the window crops it to the circle.
  (void)fw; (void)fh;
  dassim::setScreenPanel(static_cast<lgfx::Panel_Device*>(static_cast<lgfx::Panel_sdl*>(panel)));
}
