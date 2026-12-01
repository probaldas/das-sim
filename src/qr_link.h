// The QR code on the emulated screen, and what the window can do with it.
//
// On the watch you'd point a phone at the QR code. In DasSim the sidebar
// shows what it says and opens it on the Mac instead. Firmware needs no
// changes: two tagged hooks in M5GFX (scripts/dassim_patch.py) report every
// QR code encoded and every whole-screen push, and qr_link.cpp works out
// which QR code (if any) is on screen right now.
#pragma once
#include <string>

namespace dassim::qr {

enum class Kind { None, Url, Wifi, Text };

struct Info {
  Kind kind = Kind::None;
  std::string payload;  // exactly what the QR code says
  std::string shown;    // URL without the scheme, or the text
  std::string ssid, password;  // Kind::Wifi
  bool local = false;   // a URL served by DasSim on this Mac (LAN IP / localhost)

  bool operator==(const Info& o) const { return kind == o.kind && payload == o.payload; }
  bool operator!=(const Info& o) const { return !(*this == o); }
};

// What's on screen now (Kind::None when no QR code is).
Info current();

// Actions (main thread). open() never runs by itself: only from a click or key.
bool open();  // URL: open in the browser. Wi-Fi: "join" the hotspot, open its page.
bool copy();  // copy the link (or text) to the pasteboard

// For the brief "Copied ✓" and "Opened in your browser" feedback.
bool recentlyCopied();
bool recentlyOpened();

}  // namespace dassim::qr
