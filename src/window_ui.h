// The simulator window's own UI ("chrome"): the StopWatch frame around the
// screen, the clickable button pills and the sidebar.
//
// Layout is in layout units: 1 unit = 1 panel pixel at 1x, so the 466 px
// screen is always 466 units wide. window.cpp scales the whole layout to the
// window (think of it as a fixed-size SwiftUI view inside .scaleEffect()).
// The drawing itself is in chrome_mac.cpp (Core Graphics + Core Text).
#pragma once
#include <cstdint>
#include <string>

#include "qr_link.h"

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
  // Fake iPhone card (and the now-playing pill when the sidebar is hidden).
  kHitPhonePair, kHitPhoneCancel, kHitPhonePlay, kHitPhonePrev, kHitPhoneNext,
  kHitPhoneVolDown, kHitPhoneVolUp, kHitNowPlaying,
  // QR code card (and the Open QR link pill when the sidebar is hidden).
  kHitQrOpen, kHitQrCopy,
};

inline bool isButtonHit(int h) { return h == kHitBtnA || h == kHitBtnB || h == kHitBtnP; }

// What the fake iPhone shows (filled in by NimBLE.cpp).
struct PhoneCard {
  enum Mode { Hidden, Connecting, Pairing, Connected } mode = Hidden;
  bool phoneAccepted = false;  // tapped Pair, waiting for the watch
  uint32_t code = 0;
  std::string watchName;
  bool hasSong = false, playing = false;
  std::string title, artist;
  int elapsed = 0, duration = 0;  // seconds
  int volume = 0;                 // 0..16
  int songs = 0;

  bool operator==(const PhoneCard& o) const {
    return mode == o.mode && phoneAccepted == o.phoneAccepted && code == o.code && watchName == o.watchName &&
           hasSong == o.hasSong && playing == o.playing && title == o.title && artist == o.artist &&
           elapsed == o.elapsed && duration == o.duration && volume == o.volume && songs == o.songs;
  }
};

// Everything the chrome shows. When this changes, the chrome is redrawn
// (like a SwiftUI view's state: compare, and re-render only on change).
struct View {
  bool dark = true;       // macOS appearance: Dark or Light
  bool sidebar = true;
  int battery = 80;
  bool charging = false, wifi = true, phone = false;
  bool pressed[3] = {false, false, false};  // A, B, P
  int hover = kHitNone;   // under the mouse
  int active = kHitNone;  // mouse is down on it
  PhoneCard phoneCard;
  float scroll = 0;       // sidebar scrolled down by this much (layout units)
  qr::Info qr;            // the QR code on screen, if any
  bool copied = false;    // "Copied ✓" for a moment after Copy link
  bool opened = false;    // "Opened in your browser" toast

  bool operator==(const View& o) const {
    return dark == o.dark && sidebar == o.sidebar && battery == o.battery && charging == o.charging && wifi == o.wifi &&
           phone == o.phone && pressed[0] == o.pressed[0] && pressed[1] == o.pressed[1] &&
           pressed[2] == o.pressed[2] && hover == o.hover && active == o.active &&
           phoneCard == o.phoneCard && scroll == o.scroll && qr == o.qr && copied == o.copied &&
           opened == o.opened;
  }
  bool operator!=(const View& o) const { return !(*this == o); }
};

// What is at (x, y) in layout units. For the battery bar, *fraction gets 0..1.
Hit hitTest(const View& v, float x, float y, float* fraction = nullptr);

// How tall the sidebar's content is; more than kLayoutH means it scrolls.
float sidebarContentHeight(const View& v);

// Draw the chrome into a w x h BGRA (premultiplied) buffer, `scale` pixels per
// layout unit. The screen is a transparent hole: the panel is drawn under it.
void renderChrome(const View& v, uint32_t* pixels, int w, int h, float scale);

// Is macOS in Dark Mode right now? Cheap: the answer is cached and updated
// when the system appearance changes (System Settings > Appearance, or Auto).
bool systemIsDark();

// Save an RGBA buffer as PNG.
bool writePng(const char* path, const uint8_t* rgba, int w, int h);

}  // namespace dassim::ui
