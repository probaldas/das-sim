// The simulator window's own UI ("chrome"): the StopWatch frame around the
// screen, the clickable button pills and the sidebar.
//
// Layout is in layout units: 1 unit = 1 panel pixel at 1x, so the 466 px
// screen is always 466 units wide. window.cpp scales the whole layout to the
// window (think of it as a fixed-size SwiftUI view inside .scaleEffect()).
// The drawing itself is in chrome_mac.cpp (Core Graphics + Core Text).
#pragma once
#include <cstdint>

namespace dassim::ui {

// Stage = the area around the device; the sidebar sits to its right.
constexpr float kStageW = 660, kStageH = 640, kSidebarW = 250;
constexpr float kPanelSize = 466;
constexpr float kPanelX = (kStageW - kPanelSize) / 2, kPanelY = (kStageH - kPanelSize) / 2;
constexpr float kPanelCX = kStageW / 2, kPanelCY = kStageH / 2;

inline float layoutWidth(bool sidebar) { return sidebar ? kStageW + kSidebarW : kStageW; }
constexpr float kLayoutH = kStageH;

// Everything that can be clicked.
enum Hit : int {
  kHitNone = 0,
  kHitBtnA, kHitBtnB, kHitBtnP,   // pills, the physical buttons and the sidebar rows
  kHitBatteryDown, kHitBatteryUp, kHitBatteryBar,
  kHitCharging, kHitWifi, kHitPhone,
  kHitScreenshot, kHitHideSidebar, kHitShowSidebar,
};

inline bool isButtonHit(int h) { return h == kHitBtnA || h == kHitBtnB || h == kHitBtnP; }

// Everything the chrome shows. When this changes, the chrome is redrawn
// (like a SwiftUI view's state: compare, and re-render only on change).
struct View {
  bool sidebar = true;
  int battery = 80;
  bool charging = false, wifi = true, phone = false;
  bool pressed[3] = {false, false, false};  // A, B, P
  int hover = kHitNone;   // under the mouse
  int active = kHitNone;  // mouse is down on it

  bool operator==(const View& o) const {
    return sidebar == o.sidebar && battery == o.battery && charging == o.charging && wifi == o.wifi &&
           phone == o.phone && pressed[0] == o.pressed[0] && pressed[1] == o.pressed[1] &&
           pressed[2] == o.pressed[2] && hover == o.hover && active == o.active;
  }
  bool operator!=(const View& o) const { return !(*this == o); }
};

// What is at (x, y) in layout units. For the battery bar, *fraction gets 0..1.
Hit hitTest(const View& v, float x, float y, float* fraction = nullptr);

// Draw the chrome into a w x h BGRA (premultiplied) buffer, `scale` pixels per
// layout unit. The screen is a transparent hole: the panel is drawn under it.
void renderChrome(const View& v, uint32_t* pixels, int w, int h, float scale);

// Save an RGBA buffer as PNG.
bool writePng(const char* path, const uint8_t* rgba, int w, int h);

}  // namespace dassim::ui
