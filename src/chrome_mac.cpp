// Draws the simulator window's chrome with Core Graphics and Core Text, the
// same C APIs UIKit/AppKit drawing sits on (CGContext, CGPath, CTLine).
// window.cpp uploads the result into an SDL texture over the panel.
#if !defined(__APPLE__)
#error "DasSim's window chrome uses Core Graphics (macOS). Other platforms need their own chrome_*.cpp."
#endif

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <tuple>
#include <utility>
#include <string>
#include <vector>

#include "stopwatch_outline.h"
#include "window_ui.h"

namespace dassim::ui {
namespace {

constexpr float kPi = 3.14159265f;

// ---- small Core Graphics helpers ------------------------------------------

CGColorRef rgb(uint32_t hex, float a = 1.0f) {
  return CGColorCreateSRGB(((hex >> 16) & 255) / 255.0, ((hex >> 8) & 255) / 255.0, (hex & 255) / 255.0, a);
}
// Most colours are used once per draw; this keeps the call sites short.
struct Color {
  CGColorRef c;
  Color(uint32_t hex, float a = 1.0f) : c(rgb(hex, a)) {}
  ~Color() { CGColorRelease(c); }
  operator CGColorRef() const { return c; }
};

float g_scale = 1;  // pixels per layout unit for the current render (shadows need it)

// ---- colours: one set per macOS appearance -----------------------------------
// Like an asset-catalog colour with Any and Dark variants: each colour the
// chrome uses has a name here, and renderChrome picks the set for View::dark.
// The device itself (body, buttons) and the brand yellow stay the same in both:
// that's the hardware and the brand, not the window.
struct Theme {
  uint32_t stageCentre, stageEdge;      // radial gradient behind the device
  uint32_t sidebar, sidebarEdge;
  uint32_t ink;                         // white on dark, black on light: hover tints, hairlines
  float hairline;                       // ink alpha for pill and toast outlines
  uint32_t title, label, text, textMuted, textSecondary, textTertiary;
  uint32_t pill, pillHover, pillDown;   // floating pills (button pills, Show sidebar, now playing)
  uint32_t card, cardEdge;              // sidebar cards; cardEdge is also their separator line
  uint32_t track, trackFill, batteryTrack;
  uint32_t keyEdge, keyFace, keyLabel;  // keycaps
  uint32_t button, buttonHover, buttonDown, buttonLabel;  // secondary card buttons
  uint32_t toggleOff, knob, green, blue;
  uint32_t toast;
  float deviceShadow, pillShadow, toastShadow;  // shadow alphas
};
constexpr Theme kDarkTheme{
    0x232327, 0x141416, 0x1C1C1F, 0x000000,
    0xFFFFFF, 0.12f,
    0xFFFFFF, 0xEEEEEE, 0xDDDDDD, 0xBBBBBB, 0x8A8A8E, 0x77777C,
    0x2A2A2E, 0x34343A, 0x34343C,
    0x26262B, 0x3A3A40,
    0x3A3A40, 0xF2F2F2, 0x3A3A3E,
    0x55555C, 0x3A3A40, 0xFFFFFF,
    0x3A3A40, 0x48484F, 0x2E2E33, 0xF2F2F2,
    0x48484E, 0xF2F2F2, 0x30D158, 0x0A84FF,
    0x2C2C30,
    0.8f, 0.4f, 0.5f,
};
constexpr Theme kLightTheme{
    0xF7F7F9, 0xE2E2E7, 0xF2F2F5, 0xD4D4D9,
    0x000000, 0.10f,
    0x1D1D1F, 0x1D1D1F, 0x3A3A3C, 0x48484A, 0x6E6E73, 0x8E8E93,
    0xFFFFFF, 0xF4F4F6, 0xEAEAEE,
    0xFFFFFF, 0xDEDEE3,
    0xDEDEE3, 0x3A3A3C, 0xD6D6DB,
    0xC4C4CA, 0xFAFAFC, 0x3A3A3C,
    0xE9E9ED, 0xDFDFE4, 0xD5D5DB, 0x1D1D1F,
    0xD6D6DB, 0xFFFFFF, 0x34C759, 0x007AFF,
    0xFFFFFF,
    0.35f, 0.12f, 0.18f,
};
const Theme* g_theme = &kDarkTheme;  // the set for the current render
const Theme& T() { return *g_theme; }

void fill(CGContextRef c, CGPathRef p, CGColorRef col, bool evenOdd = false) {
  CGContextAddPath(c, p);
  CGContextSetFillColorWithColor(c, col);
  if (evenOdd) CGContextEOFillPath(c); else CGContextFillPath(c);
}
void fillRound(CGContextRef c, CGRect r, float radius, CGColorRef col) {
  CGPathRef p = CGPathCreateWithRoundedRect(r, radius, radius, nullptr);
  fill(c, p, col);
  CGPathRelease(p);
}
void strokeRound(CGContextRef c, CGRect r, float radius, CGColorRef col, float width) {
  CGPathRef p = CGPathCreateWithRoundedRect(r, radius, radius, nullptr);
  CGContextAddPath(c, p);
  CGContextSetStrokeColorWithColor(c, col);
  CGContextSetLineWidth(c, width);
  CGContextStrokePath(c);
  CGPathRelease(p);
}
void fillCircle(CGContextRef c, float cx, float cy, float r, CGColorRef col) {
  CGContextSetFillColorWithColor(c, col);
  CGContextFillEllipseInRect(c, CGRectMake(cx - r, cy - r, r * 2, r * 2));
}
// Shadow offsets and blur are in device pixels with y up, so convert from
// layout units (y down).
void shadow(CGContextRef c, float dx, float dy, float blur, CGColorRef col) {
  CGContextSetShadowWithColor(c, CGSizeMake(dx * g_scale, -dy * g_scale), blur * g_scale, col);
}
void noShadow(CGContextRef c) { CGContextSetShadowWithColor(c, CGSizeMake(0, 0), 0, nullptr); }

// ---- SVG path data -> CGPath ------------------------------------------------

CGMutablePathRef parseSvgPath(const char* d) {
  CGMutablePathRef p = CGPathCreateMutable();
  float x = 0, y = 0, sx = 0, sy = 0, lcx = 0, lcy = 0;  // current, subpath start, last control
  char cmd = 0, prev = 0;
  const char* s = d;
  auto skip = [&] { while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t') ++s; };
  auto num = [&] { skip(); char* e; float v = std::strtof(s, &e); s = e; return v; };
  while (true) {
    skip();
    if (!*s) break;
    if (std::isalpha((unsigned char)*s)) cmd = *s++;
    bool rel = std::islower((unsigned char)cmd);
    float ox = rel ? x : 0, oy = rel ? y : 0;
    switch (std::toupper((unsigned char)cmd)) {
      case 'M': x = ox + num(); y = oy + num(); CGPathMoveToPoint(p, nullptr, x, y); sx = x; sy = y;
                cmd = rel ? 'l' : 'L'; break;  // further pairs are line-tos
      case 'L': x = ox + num(); y = oy + num(); CGPathAddLineToPoint(p, nullptr, x, y); break;
      case 'H': x = ox + num(); CGPathAddLineToPoint(p, nullptr, x, y); break;
      case 'V': y = oy + num(); CGPathAddLineToPoint(p, nullptr, x, y); break;
      case 'C': {
        float x1 = ox + num(), y1 = oy + num(), x2 = ox + num(), y2 = oy + num();
        x = ox + num(); y = oy + num();
        CGPathAddCurveToPoint(p, nullptr, x1, y1, x2, y2, x, y);
        lcx = x2; lcy = y2;
        break;
      }
      case 'S': {
        bool smooth = std::toupper((unsigned char)prev) == 'C' || std::toupper((unsigned char)prev) == 'S';
        float x1 = smooth ? 2 * x - lcx : x, y1 = smooth ? 2 * y - lcy : y;
        float x2 = ox + num(), y2 = oy + num();
        x = ox + num(); y = oy + num();
        CGPathAddCurveToPoint(p, nullptr, x1, y1, x2, y2, x, y);
        lcx = x2; lcy = y2;
        break;
      }
      case 'Z': CGPathCloseSubpath(p); x = sx; y = sy; break;
      default: return p;  // unsupported command: stop rather than loop
    }
    prev = cmd;
  }
  return p;
}

// ---- geometry shared by drawing and hit testing ----------------------------

// Device (outline viewBox) units -> layout units.
constexpr float kDevScale = kPanelSize / (2 * outline::kScreenR);
constexpr float kDevX = kPanelCX - outline::kScreenCX * kDevScale;
constexpr float kDevY = kPanelCY - outline::kScreenCY * kDevScale;

struct Outline {
  CGPathRef body, yellow, blue, red, nub;
};
const Outline& shapes() {
  static Outline o{parseSvgPath(outline::kBody), parseSvgPath(outline::kYellowButton),
                   parseSvgPath(outline::kBlueButton), parseSvgPath(outline::kRedButton),
                   parseSvgPath(outline::kLanyardNub)};
  return o;
}

// The three physical buttons and their pills.
struct ButtonSpec {
  Hit hit;
  const char* name;
  const char* key;
  uint32_t color, lit;
  float angleDeg;  // where the pill sits around the screen (0 = right, counter-clockwise)
  float rotDeg;    // pill rotation (clockwise), so it lies along the bezel
  float pushX, pushY;  // how far the button moves in when pressed (device units)
};
const ButtonSpec kButtons[3] = {
    {kHitBtnA, "Yellow", "A", outline::kYellowColor, 0xF4C55E, 135, -45, 3, 3},
    {kHitBtnB, "Blue", "B", outline::kBlueColor, 0x7FA0FF, 45, 45, -3, 3},
    {kHitBtnP, "Power", "P", outline::kRedColor, 0xFF6F61, 225, 45, 3, -3},
};
constexpr float kPillRadius = 296, kPillW = 112, kPillH = 36;

CGPoint pillCenter(const ButtonSpec& b) {
  float a = b.angleDeg * kPi / 180;
  return CGPointMake(kPanelCX + kPillRadius * std::cos(a), kPanelCY - kPillRadius * std::sin(a));
}
CGPathRef buttonPath(int i) {
  const Outline& o = shapes();
  return i == 0 ? o.yellow : i == 1 ? o.blue : o.red;
}

// Sidebar rows, top to bottom.
struct Row {
  enum Kind { Heading, Button, Note, Battery, BatteryBar, Toggle, Tool } kind;
  Hit hit;
  const char* label;
  const char* key;
  float y, h;
  int button;  // index into kButtons for Button rows
};
constexpr float kSideX0 = kStageW + 18, kSideX1 = kStageW + kSidebarW - 18;
constexpr float kCap = 22;  // keycap size

const std::vector<Row>& rows() {
  static std::vector<Row> r = [] {
    std::vector<Row> v;
    float y = 20;
    auto add = [&](Row::Kind k, Hit hit, const char* label, const char* key, float h, int button = -1) {
      v.push_back({k, hit, label, key, y, h, button});
      y += h + (k == Row::Heading ? 4 : 2);
    };
    add(Row::Heading, kHitNone, "BUTTONS", nullptr, 16);
    for (int i = 0; i < 3; ++i) add(Row::Button, kButtons[i].hit, kButtons[i].name, kButtons[i].key, 30, i);
    add(Row::Note, kHitNone, "Hold a key or pill for a long press.", nullptr, 18);
    y += 16;
    add(Row::Heading, kHitNone, "DEVICE", nullptr, 16);
    add(Row::Battery, kHitNone, "Battery", nullptr, 30);
    y -= 4;
    add(Row::BatteryBar, kHitBatteryBar, nullptr, nullptr, 12);
    add(Row::Toggle, kHitCharging, "Charging", "C", 30);
    add(Row::Toggle, kHitWifi, "Wi-Fi network", "W", 38);  // with "Uses your Mac's connection"
    add(Row::Toggle, kHitPhone, "iPhone (Bluetooth)", "I", 30);
    y += 16;
    add(Row::Heading, kHitNone, "TOOLS", nullptr, 16);
    add(Row::Tool, kHitScreenshot, "Screenshot", "S", 30);
    add(Row::Tool, kHitHideSidebar, "Hide sidebar", "H", 30);
    return v;
  }();
  return r;
}
CGRect rowRect(const Row& r) { return CGRectMake(kSideX0 - 8, r.y, kSideX1 - kSideX0 + 16, r.h); }
CGRect capRect(float right, float y) { return CGRectMake(right - kCap, y, kCap, kCap); }
CGRect showSidebarRect() { return CGRectMake(kStageW - 16 - 136, 16, 136, 32); }

bool inRect(CGRect r, float x, float y) {
  return x >= r.origin.x && x < r.origin.x + r.size.width && y >= r.origin.y && y < r.origin.y + r.size.height;
}

// ---- text --------------------------------------------------------------------

struct Fonts {
  CTFontRef body, bold, small, heading, cap, capSmall, code, mono;
};
const Fonts& fonts() {
  static Fonts f = [] {
    Fonts f;
    f.body = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13, nullptr);
    f.bold = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, 13, nullptr);
    f.small = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 11.5, nullptr);
    f.heading = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, 11, nullptr);
    CTFontRef mono = CTFontCreateUIFontForLanguage(kCTFontUIFontUserFixedPitch, 12, nullptr);
    f.cap = CTFontCreateCopyWithSymbolicTraits(mono, 12, nullptr, kCTFontTraitBold, kCTFontTraitBold);
    if (!f.cap) f.cap = (CTFontRef)CFRetain(mono);
    f.capSmall = CTFontCreateCopyWithSymbolicTraits(mono, 10, nullptr, kCTFontTraitBold, kCTFontTraitBold);
    if (!f.capSmall) f.capSmall = CTFontCreateCopyWithAttributes(mono, 10, nullptr, nullptr);
    f.code = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, 30, nullptr);
    f.mono = mono;  // kept: links in the QR code card
    return f;
  }();
  return f;
}

CTLineRef makeLine(const char* s, CTFontRef font, CGColorRef col, float kern = 0) {
  CFStringRef str = CFStringCreateWithCString(nullptr, s, kCFStringEncodingUTF8);
  CFNumberRef k = CFNumberCreate(nullptr, kCFNumberFloatType, &kern);
  const void* keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName, kCTKernAttributeName};
  const void* vals[] = {font, col, k};
  CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
  CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str, attrs);
  CTLineRef line = CTLineCreateWithAttributedString(as);
  CFRelease(as); CFRelease(attrs); CFRelease(k); CFRelease(str);
  return line;
}
// align: 0 left, 1 centre, 2 right. Returns the text width.
float text(CGContextRef c, const char* s, CTFontRef font, CGColorRef col, float x, float baseline,
           int align = 0, float kern = 0) {
  CTLineRef line = makeLine(s, font, col, kern);
  float w = (float)CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
  float tx = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
  CGContextSetTextMatrix(c, CGAffineTransformMakeScale(1, -1));  // the context is flipped (y down)
  CGContextSetTextPosition(c, tx, baseline);
  CTLineDraw(line, c);
  CFRelease(line);
  return w;
}

// ---- pieces --------------------------------------------------------------------

void keycap(CGContextRef c, CGRect r, const char* label) {
  fillRound(c, r, 5, Color(T().keyEdge));                                    // edge (thicker at the bottom)
  fillRound(c, CGRectMake(r.origin.x + 1, r.origin.y + 1, r.size.width - 2, r.size.height - 3), 4,
            Color(T().keyFace));
  text(c, label, fonts().cap, Color(T().keyLabel), r.origin.x + r.size.width / 2, r.origin.y + 15, 1);
}

void drawBackground(CGContextRef c, const View& v) {
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  auto ch = [](uint32_t hex, int shift) { return ((hex >> shift) & 255) / 255.0; };
  uint32_t a = T().stageCentre, b = T().stageEdge;
  CGFloat comps[] = {ch(a, 16), ch(a, 8), ch(a, 0), 1, ch(b, 16), ch(b, 8), ch(b, 0), 1};
  CGFloat locs[] = {0, 1};
  CGGradientRef g = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
  CGContextSaveGState(c);
  CGContextClipToRect(c, CGRectMake(0, 0, kStageW, kStageH));
  CGPoint ctr = CGPointMake(kPanelCX, kPanelCY);
  CGContextDrawRadialGradient(c, g, ctr, 0, ctr, 0.7f * std::hypot(kStageW / 2, kStageH / 2),
                              kCGGradientDrawsAfterEndLocation);
  CGContextRestoreGState(c);
  CGGradientRelease(g);
  CGColorSpaceRelease(cs);
  if (v.sidebar) {
    CGContextSetFillColorWithColor(c, Color(T().sidebar));
    CGContextFillRect(c, CGRectMake(kStageW, 0, kSidebarW, kStageH));
    CGContextSetFillColorWithColor(c, Color(T().sidebarEdge));
    CGContextFillRect(c, CGRectMake(kStageW, 0, 1, kStageH));
  }
}

void drawDevice(CGContextRef c, const View& v) {
  const Outline& o = shapes();
  CGContextSaveGState(c);
  CGContextTranslateCTM(c, kDevX, kDevY);
  CGContextScaleCTM(c, kDevScale, kDevScale);

  // Drop shadow under the whole device (one layer, so it's one shadow).
  shadow(c, 0, 10, 24, Color(0x000000, T().deviceShadow));
  CGContextBeginTransparencyLayer(c, nullptr);
  noShadow(c);
  auto button = [&](int i) {
    const ButtonSpec& b = kButtons[i];
    bool down = v.pressed[i];
    CGContextSaveGState(c);
    if (down) {
      CGContextTranslateCTM(c, b.pushX, b.pushY);
      shadow(c, 0, 0, 7, Color(b.lit, 0.9f));
    }
    fill(c, buttonPath(i), Color(down ? b.lit : b.color), true);
    CGContextRestoreGState(c);
  };
  button(1);  // blue and yellow sit under the body's edge
  button(0);
  fill(c, o.body, Color(outline::kBodyColor), true);
  fill(c, o.nub, Color(outline::kBodyColor), true);
  button(2);  // the power button is drawn over the body's edge
  CGContextEndTransparencyLayer(c);
  CGContextRestoreGState(c);

  // Cut the screen out: the panel shows through from underneath.
  CGContextSaveGState(c);
  CGContextSetBlendMode(c, kCGBlendModeClear);
  fillCircle(c, kPanelCX, kPanelCY, kPanelSize / 2, Color(0x000000));
  CGContextRestoreGState(c);
}

void drawPill(CGContextRef c, const View& v, int i) {
  const ButtonSpec& b = kButtons[i];
  bool down = v.pressed[i];
  bool hover = v.hover == b.hit;
  CGPoint p = pillCenter(b);
  CGContextSaveGState(c);
  CGContextTranslateCTM(c, p.x, p.y);
  CGContextRotateCTM(c, b.rotDeg * kPi / 180);
  CGRect r = CGRectMake(-kPillW / 2, -kPillH / 2, kPillW, kPillH);
  if (down) {
    fillRound(c, CGRectInset(r, -3, -3), kPillH / 2 + 3, Color(b.lit, 0.22f));
  }
  CGContextSaveGState(c);
  shadow(c, 0, 2, 8, Color(0x000000, T().pillShadow));
  fillRound(c, r, kPillH / 2, Color(down ? T().pillDown : hover ? T().pillHover : T().pill));
  CGContextRestoreGState(c);
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), kPillH / 2, down ? Color(b.lit) : Color(T().ink, T().hairline), 1);
  fillCircle(c, -kPillW / 2 + 17, 0, 5, Color(b.color));
  text(c, b.name, fonts().bold, Color(T().label), -kPillW / 2 + 29, 4.5f);
  keycap(c, capRect(kPillW / 2 - 7, -kCap / 2), b.key);
  CGContextRestoreGState(c);
}

void toggleSwitch(CGContextRef c, float x, float y, bool on) {
  CGRect r = CGRectMake(x, y, 30, 18);
  fillRound(c, r, 9, on ? Color(T().green) : Color(T().toggleOff));
  fillCircle(c, on ? x + 21 : x + 9, y + 9, 7, Color(T().knob));
}

// ---- sidebar cards -----------------------------------------------------------
// Cards sit above the rows, top to bottom. Each card is one function that
// lays itself out from `y` and returns its height (0 = not shown). The same
// function draws (c != nullptr) and hit-tests (hit != nullptr), so drawing and
// clicking can't disagree about where things are. A card meant for the very
// top (e.g. a QR link card) goes first in sidebarCards().

constexpr float kCardX0 = kSideX0 - 8, kCardX1 = kSideX1 + 8;  // the card's frame
constexpr float kCardL = kCardX0 + 12, kCardR = kCardX1 - 12;  // its content
constexpr uint32_t kBrandYellow = 0xFF9F0A;

struct CardCtx {
  CGContextRef c;    // draw into this, or nullptr to only measure / hit-test
  const View& v;
  float hx, hy;      // point to hit-test
  Hit* hit;          // set when the point is on one of the card's buttons
  bool hot(Hit h) const { return v.hover == h || v.active == h; }
  void button(CGRect r, Hit h) const {
    if (hit && inRect(r, hx, hy)) *hit = h;
  }
};

float textWidth(const char* s, CTFontRef font) {
  CTLineRef line = makeLine(s, font, Color(0xFFFFFF));
  float w = (float)CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
  CFRelease(line);
  return w;
}

// One line, cut with "…" if it's wider than maxW.
void textFit(CGContextRef c, const char* s, CTFontRef font, CGColorRef col, float x, float baseline, float maxW) {
  if (!c) return;
  CTLineRef line = makeLine(s, font, col);
  CTLineRef ell = makeLine("\xE2\x80\xA6", font, col);
  CTLineRef cut = CTLineCreateTruncatedLine(line, maxW, kCTLineTruncationEnd, ell);
  CGContextSetTextMatrix(c, CGAffineTransformMakeScale(1, -1));
  CGContextSetTextPosition(c, x, baseline);
  CTLineDraw(cut ? cut : line, c);
  if (cut) CFRelease(cut);
  CFRelease(ell);
  CFRelease(line);
}

// Word-wrapped text made of coloured runs. Returns the height used.
float wrapped(CGContextRef c, std::vector<std::pair<std::string, uint32_t>> runs, CTFontRef font, float x,
              float y, float width, float lineH) {
  struct Word { std::string s; uint32_t col; bool spaceBefore; };
  std::vector<Word> words;
  for (auto& [s, col] : runs) {
    size_t i = 0;
    while (i < s.size()) {
      bool sp = false;
      while (i < s.size() && s[i] == ' ') { sp = true; ++i; }
      size_t j = s.find(' ', i);
      if (j == std::string::npos) j = s.size();
      if (j > i) words.push_back({s.substr(i, j - i), col, sp || (!words.empty() && i > 0 && s[i - 1] == ' ')});
      i = j;
    }
  }
  float spaceW = textWidth(" ", font);
  float cx = 0, lines = 1;
  for (size_t i = 0; i < words.size(); ++i) {
    float w = textWidth(words[i].s.c_str(), font);
    float gap = (cx > 0 && words[i].spaceBefore) ? spaceW : 0;
    if (cx > 0 && cx + gap + w > width) { cx = 0; gap = 0; lines += 1; }
    if (c) text(c, words[i].s.c_str(), font, Color(words[i].col), x + cx + gap, y + lineH * (lines - 1) + lineH - 4);
    cx += gap + w;
  }
  return lines * lineH;
}

// A keycap as wide as its label needs ("esc", "return", "space").
float capWidth(const char* label) { return std::strlen(label) <= 1 ? kCap : textWidth(label, fonts().capSmall) + 12; }
void keycapAt(CGContextRef c, float x, float y, const char* label) {
  if (std::strlen(label) <= 1) { keycap(c, CGRectMake(x, y, kCap, kCap), label); return; }
  CGRect r = CGRectMake(x, y, capWidth(label), kCap);
  fillRound(c, r, 5, Color(T().keyEdge));
  fillRound(c, CGRectMake(r.origin.x + 1, r.origin.y + 1, r.size.width - 2, r.size.height - 3), 4, Color(T().keyFace));
  text(c, label, fonts().capSmall, Color(T().keyLabel), r.origin.x + r.size.width / 2, r.origin.y + 14.5f, 1);
}

enum Icon { kNoIcon, kIconPlay, kIconPause, kIconPrev, kIconNext };
void icon(CGContextRef c, Icon i, float x, float cy, CGColorRef col) {  // 12 wide, centred on cy
  CGContextSetFillColorWithColor(c, col);
  auto tri = [&](float x0, float x1) {  // pointing right if x1 > x0
    CGContextMoveToPoint(c, x0, cy - 6);
    CGContextAddLineToPoint(c, x1, cy);
    CGContextAddLineToPoint(c, x0, cy + 6);
    CGContextClosePath(c);
    CGContextFillPath(c);
  };
  switch (i) {
    case kIconPlay: tri(x + 1, x + 11); break;
    case kIconPause:
      CGContextFillRect(c, CGRectMake(x + 1.5f, cy - 6, 3.5f, 12));
      CGContextFillRect(c, CGRectMake(x + 7, cy - 6, 3.5f, 12));
      break;
    case kIconPrev: CGContextFillRect(c, CGRectMake(x, cy - 6, 2, 12)); tri(x + 12, x + 2); break;
    case kIconNext: tri(x, x + 10); CGContextFillRect(c, CGRectMake(x + 10, cy - 6, 2, 12)); break;
    default: break;
  }
}

// Button: [icon] [label] [keycap], centred. Primary = brand yellow.
void cardButton(const CardCtx& k, CGRect r, Hit h, bool primary, Icon ic, const char* label, const char* cap) {
  k.button(r, h);
  CGContextRef c = k.c;
  if (!c) return;
  bool hot = k.hot(h), down = k.v.active == h;
  uint32_t bg = primary ? (down ? 0xD98708 : hot ? 0xFFB23F : kBrandYellow)
                        : (down ? T().buttonDown : hot ? T().buttonHover : T().button);
  fillRound(c, r, 8, Color(bg));
  uint32_t fg = primary ? 0x000000 : T().buttonLabel;
  float iw = ic != kNoIcon ? 12 : 0, lw = label ? textWidth(label, fonts().bold) : 0, cw = cap ? capWidth(cap) : 0;
  float gap = 7;
  float total = iw + lw + cw + gap * ((iw > 0) + (lw > 0) + (cw > 0) - 1);
  float x = r.origin.x + (r.size.width - total) / 2, mid = r.origin.y + r.size.height / 2;
  if (iw > 0) { icon(c, ic, x, mid, Color(fg)); x += iw + gap; }
  if (lw > 0) { text(c, label, fonts().bold, Color(fg), x, mid + 4.5f); x += lw + gap; }
  if (cw > 0) keycapAt(c, x, mid - kCap / 2, cap);
}

std::string mmss(int s) {
  char b[16];
  snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
  return b;
}

// "FAKE IPHONE": what the fake iPhone shows while it's on (key I).
float phoneCard(const CardCtx& k, float y) {
  const PhoneCard& p = k.v.phoneCard;
  if (p.mode == PhoneCard::Hidden) return 0;
  const Fonts& f = fonts();
  CGContextRef c = k.c;
  const float w = kCardR - kCardL;
  float top = y, cy = y + 12;
  if (c) {  // the frame first: measure (no context), then draw on top of it
    float h = phoneCard(CardCtx{nullptr, k.v, 0, 0, nullptr}, y);
    CGRect r = CGRectMake(kCardX0, top, kCardX1 - kCardX0, h);
    fillRound(c, r, 10, Color(T().card));
    strokeRound(c, CGRectInset(r, 0.5f, 0.5f), 10, Color(T().cardEdge), 1);
  }

  // Header.
  uint32_t dot = p.mode == PhoneCard::Connected ? T().green : T().blue;
  if (c) {
    fillCircle(c, kCardL + 4, cy + 6, 4, Color(dot));
    text(c, "FAKE IPHONE", f.heading, Color(T().textSecondary), kCardL + 14, cy + 10, 0, 0.7f);
  }
  cy += 22;

  if (p.mode == PhoneCard::Connecting) {
    if (c) text(c, "Connecting\xE2\x80\xA6", f.body, Color(T().textMuted), kCardL, cy + 13);
    cy += 22;
  } else if (p.mode == PhoneCard::Pairing) {
    if (c) text(c, "Bluetooth Pairing Request", f.bold, Color(T().title), kCardL, cy + 13);
    cy += 20;
    std::string ask = "\xE2\x80\x9C" + p.watchName + "\xE2\x80\x9D would like to pair. Code:";
    cy += wrapped(c, {{ask, T().textMuted}}, f.small, kCardL, cy, w, 15) + 4;
    char code[16];
    snprintf(code, sizeof(code), "%03u %03u", p.code / 1000, p.code % 1000);
    if (c) text(c, code, f.code, Color(T().title), (kCardL + kCardR) / 2, cy + 30, 1, 1.5f);
    cy += 42;
    if (p.phoneAccepted) {
      if (c) text(c, "Waiting for the watch\xE2\x80\xA6", f.small, Color(T().textSecondary), (kCardL + kCardR) / 2, cy + 18, 1);
      cy += 30;
    } else {
      float bw = (w - 8) / 2;
      cardButton(k, CGRectMake(kCardL, cy, bw, 30), kHitPhonePair, true, kNoIcon, "Pair", "return");
      cardButton(k, CGRectMake(kCardR - bw, cy, bw, 30), kHitPhoneCancel, false, kNoIcon, "Cancel", "esc");
      cy += 30;
    }
    cy += 10;
    cy += wrapped(c, {{"This is what the iPhone would show. Tap Yes on the watch too.", T().textTertiary}}, f.small, kCardL,
                  cy, w, 15);
  } else {  // Connected
    if (c) text(c, "DasSim iPhone \xC2\xB7 Connected", f.body, Color(T().text), kCardL, cy + 13);
    cy += 24;
    if (!p.hasSong) {
      if (c) text(c, "Not playing", f.bold, Color(T().title), kCardL, cy + 13);
      cy += 18;
      std::string ready = std::to_string(p.songs) + " songs ready";
      if (c) text(c, ready.c_str(), f.small, Color(T().textSecondary), kCardL, cy + 12);
      cy += 22;
      cardButton(k, CGRectMake(kCardL, cy, w, 30), kHitPhonePlay, true, kIconPlay, "Play", "space");
      cy += 30;
    } else {
      textFit(c, p.title.c_str(), f.bold, Color(T().title), kCardL, cy + 13, w);
      cy += 18;
      textFit(c, p.artist.c_str(), f.small, Color(T().textSecondary), kCardL, cy + 12, w);
      cy += 22;
      if (c) {
        fillRound(c, CGRectMake(kCardL, cy, w, 4), 2, Color(T().track));
        float frac = p.duration > 0 ? std::fmin(1.0f, (float)p.elapsed / p.duration) : 0;
        if (frac > 0) fillRound(c, CGRectMake(kCardL, cy, std::fmax(4.0f, w * frac), 4), 2, Color(T().trackFill));
        text(c, mmss(p.elapsed).c_str(), f.small, Color(T().textSecondary), kCardL, cy + 18);
        text(c, ("-" + mmss(std::max(0, p.duration - p.elapsed))).c_str(), f.small, Color(T().textSecondary), kCardR,
             cy + 18, 2);
      }
      cy += 26;
      float side = 58, mid = w - 2 * side - 16;
      cardButton(k, CGRectMake(kCardL, cy, side, 32), kHitPhonePrev, false, kIconPrev, nullptr, ",");
      cardButton(k, CGRectMake(kCardL + side + 8, cy, mid, 32), kHitPhonePlay, true,
                 p.playing ? kIconPause : kIconPlay, nullptr, "space");
      cardButton(k, CGRectMake(kCardR - side, cy, side, 32), kHitPhoneNext, false, kIconNext, nullptr, ".");
      cy += 32 + 10;
      // Volume: [-] ====---- [=]
      CGRect dn = CGRectMake(kCardL, cy, kCap, kCap), up = CGRectMake(kCardR - kCap, cy, kCap, kCap);
      k.button(CGRectInset(dn, -3, -3), kHitPhoneVolDown);
      k.button(CGRectInset(up, -3, -3), kHitPhoneVolUp);
      if (c) {
        for (auto [r, h, label] : {std::tuple{dn, kHitPhoneVolDown, "-"}, std::tuple{up, kHitPhoneVolUp, "="}}) {
          if (k.hot(h)) fillRound(c, CGRectInset(r, -3, -3), 7, Color(T().ink, k.v.active == h ? 0.14f : 0.07f));
          keycap(c, r, label);
        }
        float bx = kCardL + kCap + 10, bw = w - 2 * (kCap + 10);
        fillRound(c, CGRectMake(bx, cy + 9, bw, 4), 2, Color(T().track));
        if (p.volume > 0) fillRound(c, CGRectMake(bx, cy + 9, std::fmax(4.0f, bw * p.volume / 16.0f), 4), 2, Color(T().trackFill));
      }
      cy += kCap;
    }
    cy += 12;
    if (c) {
      CGContextSetFillColorWithColor(c, Color(T().cardEdge));
      CGContextFillRect(c, CGRectMake(kCardL, cy, w, 1));
    }
    cy += 9;
    cy += wrapped(c, {{"Not in the simulator:", kBrandYellow},
                      {" a real iPhone, radio range and dropouts. Test those on a real StopWatch.", T().textSecondary}},
                  f.small, kCardL, cy, w, 15);
  }
  cy += 12;

  return cy - top;
}

// ---- QR code card ----
// While the emulated screen shows a QR code: what it opens, and buttons to
// open or copy it (src/qr_link.cpp does the work).

size_t utf8Next(const std::string& s, size_t i) {
  ++i;
  while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) ++i;
  return i;
}

// Breaks text anywhere (links have no spaces) into at most maxLines lines of
// `width`; the last ends in "…" if the text didn't fit.
std::vector<std::string> wrapChars(const std::string& s, CTFontRef font, float width, int maxLines) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start < s.size() && (int)out.size() < maxLines) {
    size_t end = start;
    while (end < s.size()) {
      size_t next = utf8Next(s, end);
      if (textWidth(s.substr(start, next - start).c_str(), font) > width) break;
      end = next;
    }
    if (end >= s.size()) { out.push_back(s.substr(start)); break; }
    if (end == start) end = utf8Next(s, start);
    if ((int)out.size() == maxLines - 1) {  // last line: trim until the ellipsis fits
      size_t cut = end;
      while (cut > start && textWidth((s.substr(start, cut - start) + "\xE2\x80\xA6").c_str(), font) > width) {
        do { --cut; } while (cut > start && ((unsigned char)s[cut] & 0xC0) == 0x80);
      }
      out.push_back(s.substr(start, cut - start) + "\xE2\x80\xA6");
      break;
    }
    out.push_back(s.substr(start, end - start));
    start = end;
  }
  return out;
}

float qrCard(const CardCtx& k, float y) {
  const qr::Info& q = k.v.qr;
  if (q.kind == qr::Kind::None) return 0;
  const Fonts& f = fonts();
  CGContextRef c = k.c;
  const float w = kCardR - kCardL;
  float top = y, cy = y + 12;
  if (c) {  // the frame first: measure (no context), then draw on top of it
    float h = qrCard(CardCtx{nullptr, k.v, 0, 0, nullptr}, y);
    CGRect r = CGRectMake(kCardX0, top, kCardX1 - kCardX0, h);
    fillRound(c, r, 10, Color(T().card));
    strokeRound(c, CGRectInset(r, 0.5f, 0.5f), 10, Color(T().cardEdge), 1);
  }
  bool wifi = q.kind == qr::Kind::Wifi, url = q.kind == qr::Kind::Url;
  if (c) {
    fillCircle(c, kCardL + 4, cy + 6, 4, Color(kBrandYellow));
    text(c, wifi ? "WI-FI SETUP ON SCREEN" : "QR CODE ON SCREEN", f.heading, Color(T().textSecondary), kCardL + 14, cy + 10,
         0, 0.7f);
  }
  cy += 22;
  if (c) text(c, wifi ? "The watch's setup hotspot" : url ? "The QR code opens" : "The QR code says", f.small,
              Color(T().textSecondary), kCardL, cy + 12);
  cy += 18;
  if (wifi) {
    const std::pair<const char*, std::string> fields[] = {
        {"Network", q.ssid}, {"Password", q.password.empty() ? "(none)" : q.password}};
    for (auto& [name, value] : fields) {
      if (c) {
        text(c, name, f.small, Color(T().textSecondary), kCardL, cy + 13);
        textFit(c, value.c_str(), f.mono, Color(T().title), kCardL + 64, cy + 13, w - 64);
      }
      cy += 18;
    }
  } else {
    for (const std::string& line : wrapChars(q.shown, f.mono, w, url ? 2 : 3)) {
      if (c) text(c, line.c_str(), f.mono, Color(T().title), kCardL, cy + 12);
      cy += 16;
    }
  }
  cy += 10;
  if (url || wifi) {
    cardButton(k, CGRectMake(kCardL, cy, w, 30), kHitQrOpen, true, kNoIcon,
               wifi ? "Join and open setup \xE2\x86\x97" : "Open in browser \xE2\x86\x97", "O");
    cy += 30 + 6;
  }
  if (!wifi) {
    cardButton(k, CGRectMake(kCardL, cy, w, 30), kHitQrCopy, false, kNoIcon,
               k.v.copied ? "Copied \xE2\x9C\x93" : url ? "Copy link" : "Copy text", "L");
    cy += 30 + 6;
  }
  const char* note = wifi ? "Opens the watch's Wi-Fi page in your browser. Pick any network there: the sim says it "
                            "joined and uses your Mac's connection."
                   : !url  ? nullptr
                   : q.local ? "Served by DasSim on your Mac. A phone on your Wi-Fi can scan it too."
                             : "Opens the web page in your browser.";
  if (note) cy += 2 + wrapped(c, {{note, T().textSecondary}}, f.small, kCardL, cy, w, 15);
  else cy -= 6;
  cy += 12;
  return cy - top;
}

// All the cards, from `y` (layout units, before scrolling). Returns where the
// rows below them start. The QR code card goes first: it's what you came for.
float sidebarCards(const CardCtx& k, float y) {
  for (auto card : {qrCard, phoneCard}) {
    float h = card(k, y);
    if (h > 0) y += h + 16;
  }
  return y;
}

// The rows' y offset: they're laid out from y = 20, the cards push them down.
float rowsOffset(const View& v) {
  CardCtx k{nullptr, v, 0, 0, nullptr};
  return sidebarCards(k, 20) - 20;
}

// The now-playing pill next to "Show sidebar" when the sidebar is hidden.
bool showNowPlaying(const View& v) { return v.phoneCard.mode == PhoneCard::Connected && v.phoneCard.hasSong; }
CGRect nowPlayingRect() { return CGRectMake(kStageW - 16 - 136 - 8 - 210, 16, 210, 32); }

void drawNowPlaying(CGContextRef c, const View& v) {
  CGRect r = nowPlayingRect();
  bool hot = v.hover == kHitNowPlaying || v.active == kHitNowPlaying;
  fillRound(c, r, r.size.height / 2, Color(hot ? T().pillHover : T().pill));
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), r.size.height / 2, Color(T().ink, T().hairline), 1);
  fillCircle(c, r.origin.x + 16, r.origin.y + 16, 4.5f, Color(v.phoneCard.playing ? T().green : T().textSecondary));
  float cw = capWidth("space");
  textFit(c, v.phoneCard.title.c_str(), fonts().body, Color(T().text), r.origin.x + 28, r.origin.y + 20.5f,
          r.size.width - 28 - cw - 14);
  keycapAt(c, r.origin.x + r.size.width - 6 - cw, r.origin.y + 5, "space");
}

// The yellow "Open QR link" pill when the sidebar is hidden, left of the
// other pills.
bool showQrPill(const View& v) { return v.qr.kind == qr::Kind::Url || v.qr.kind == qr::Kind::Wifi; }
const char* qrPillLabel(const View& v) { return v.qr.kind == qr::Kind::Wifi ? "Join watch Wi-Fi" : "Open QR link"; }
CGRect qrPillRect(const View& v) {
  float w = 14 + textWidth(qrPillLabel(v), fonts().bold) + 10 + kCap + 6;
  float right = (showNowPlaying(v) ? nowPlayingRect() : showSidebarRect()).origin.x - 8;
  return CGRectMake(right - w, 16, w, 32);
}

void drawQrPill(CGContextRef c, const View& v) {
  CGRect r = qrPillRect(v);
  bool hot = v.hover == kHitQrOpen || v.active == kHitQrOpen;
  fillRound(c, r, r.size.height / 2, Color(v.active == kHitQrOpen ? 0xD98708 : hot ? 0xFFB23F : kBrandYellow));
  text(c, qrPillLabel(v), fonts().bold, Color(0x000000), r.origin.x + 14, r.origin.y + 20.5f);
  keycap(c, capRect(r.origin.x + r.size.width - 6, r.origin.y + 5), "O");
}

// "Opened in your browser", briefly, at the bottom of the stage.
void drawToast(CGContextRef c, const char* msg) {
  float w = textWidth(msg, fonts().body) + 32;
  CGRect r = CGRectMake(kStageW / 2 - w / 2, kStageH - 18 - 32, w, 32);
  CGContextSaveGState(c);
  shadow(c, 0, 2, 10, Color(0x000000, T().toastShadow));
  fillRound(c, r, 16, Color(T().toast));
  CGContextRestoreGState(c);
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), 16, Color(T().ink, T().hairline), 1);
  text(c, msg, fonts().body, Color(T().label), kStageW / 2, r.origin.y + 20.5f, 1);
}

void drawSidebar(CGContextRef c, const View& v) {
  const Fonts& f = fonts();
  CGContextSaveGState(c);
  CGContextClipToRect(c, CGRectMake(kStageW + 1, 0, kSidebarW - 1, kLayoutH));
  CGContextTranslateCTM(c, 0, -v.scroll);
  sidebarCards(CardCtx{c, v, 0, 0, nullptr}, 20);
  CGContextTranslateCTM(c, 0, rowsOffset(v));
  for (const Row& r : rows()) {
    if (r.hit != kHitNone && r.kind != Row::BatteryBar && (v.hover == r.hit || v.active == r.hit)) {
      fillRound(c, rowRect(r), 6, Color(T().ink, v.active == r.hit ? 0.10f : 0.05f));
    }
    float mid = r.y + r.h / 2;
    float base = mid + 4.5f;
    switch (r.kind) {
      case Row::Heading:
        text(c, r.label, f.heading, Color(T().textSecondary), kSideX0, r.y + 12, 0, 0.7f);
        break;
      case Row::Note:
        text(c, r.label, f.small, Color(T().textTertiary), kSideX0, r.y + 12);
        break;
      case Row::Button: {
        const ButtonSpec& b = kButtons[r.button];
        fillCircle(c, kSideX0 + 5, mid, 5, Color(b.color));
        text(c, r.label, f.body, Color(T().text), kSideX0 + 18, base);
        CGRect cap = capRect(kSideX1, mid - kCap / 2);
        keycap(c, cap, r.key);
        if (v.pressed[r.button]) strokeRound(c, CGRectInset(cap, -1.5f, -1.5f), 6, Color(b.lit), 1.5f);
        break;
      }
      case Row::Battery: {
        float w = text(c, "Battery ", f.body, Color(T().text), kSideX0, base);
        std::string pct = std::to_string(v.battery) + "%";
        text(c, pct.c_str(), f.bold, Color(T().title), kSideX0 + w, base);
        CGRect up = capRect(kSideX1, mid - kCap / 2), dn = capRect(kSideX1 - kCap - 6, mid - kCap / 2);
        for (auto [rect, hit, label] : {std::tuple{dn, kHitBatteryDown, "["}, std::tuple{up, kHitBatteryUp, "]"}}) {
          if (v.hover == hit || v.active == hit)
            fillRound(c, CGRectInset(rect, -3, -3), 7, Color(T().ink, v.active == hit ? 0.14f : 0.07f));
          keycap(c, rect, label);
        }
        break;
      }
      case Row::BatteryBar: {
        CGRect bar = CGRectMake(kSideX0, r.y + 3, kSideX1 - kSideX0, 5);
        fillRound(c, bar, 2.5f, Color(T().batteryTrack, v.hover == r.hit ? 1.0f : 0.8f));
        uint32_t col = v.charging || v.battery > 20 ? T().green : v.battery > 10 ? 0xFF9F0A : 0xFF453A;
        float w = bar.size.width * v.battery / 100.0f;
        if (w > 0) fillRound(c, CGRectMake(bar.origin.x, bar.origin.y, std::fmax(w, 5), 5), 2.5f, Color(col));
        break;
      }
      case Row::Toggle: {
        bool on = r.hit == kHitCharging ? v.charging : r.hit == kHitWifi ? v.wifi : v.phone;
        float line = mid;  // the label's line; the Wi-Fi row has a second one under it
        if (r.hit == kHitWifi) {
          line = mid - 6;
          text(c, v.wifi ? "Uses your Mac's connection" : "No network", f.small, Color(T().textTertiary), kSideX0, mid + 14);
        }
        text(c, r.label, f.body, Color(T().text), kSideX0, line + 4.5f);
        toggleSwitch(c, kSideX1 - kCap - 10 - 30, line - 9, on);
        keycap(c, capRect(kSideX1, line - kCap / 2), r.key);
        break;
      }
      case Row::Tool:
        text(c, r.label, f.body, Color(T().text), kSideX0, base);
        keycap(c, capRect(kSideX1, mid - kCap / 2), r.key);
        break;
    }
  }
  CGContextRestoreGState(c);
  // A thin scroll bar when the content is taller than the window.
  float content = sidebarContentHeight(v);
  if (content > kLayoutH + 0.5f) {
    float barH = std::fmax(30.0f, kLayoutH * kLayoutH / content);
    float barY = (kLayoutH - barH) * v.scroll / (content - kLayoutH);
    fillRound(c, CGRectMake(kStageW + kSidebarW - 6, barY + 2, 3, barH - 4), 1.5f, Color(T().ink, 0.25f));
  }
}

void drawShowSidebarButton(CGContextRef c, const View& v) {
  CGRect r = showSidebarRect();
  bool hot = v.hover == kHitShowSidebar || v.active == kHitShowSidebar;
  fillRound(c, r, r.size.height / 2, Color(hot ? T().pillHover : T().pill));
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), r.size.height / 2, Color(T().ink, T().hairline), 1);
  text(c, "Show sidebar", fonts().body, Color(T().text), r.origin.x + 14, r.origin.y + 20.5f);
  keycap(c, capRect(r.origin.x + r.size.width - 6, r.origin.y + 5), "H");
}

}  // namespace

// ---- public ----------------------------------------------------------------------

// The SDL window isn't an AppKit view, so nothing redraws it for us when the
// appearance changes. Read the global AppleInterfaceStyle preference ("Dark",
// or missing for Light) and listen for the distributed notification macOS
// posts when it changes (the CF version of
// DistributedNotificationCenter.default.addObserver). It arrives on the main
// run loop, which SDL keeps pumping.
namespace {
bool readSystemDark() {
  CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
  CFPropertyListRef style = CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
  bool dark = style && CFGetTypeID(style) == CFStringGetTypeID() &&
              CFStringCompare((CFStringRef)style, CFSTR("Dark"), kCFCompareCaseInsensitive) == kCFCompareEqualTo;
  if (style) CFRelease(style);
  return dark;
}
bool g_systemDark = false;
void appearanceChanged(CFNotificationCenterRef, void*, CFNotificationName, const void*, CFDictionaryRef) {
  g_systemDark = readSystemDark();
}
}  // namespace

bool systemIsDark() {
  static bool started = [] {
    g_systemDark = readSystemDark();
    CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(), nullptr, appearanceChanged,
                                    CFSTR("AppleInterfaceThemeChangedNotification"), nullptr,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    return true;
  }();
  (void)started;
  return g_systemDark;
}

float sidebarContentHeight(const View& v) {
  const Row& last = rows().back();
  return rowsOffset(v) + last.y + last.h + 20;
}

Hit hitTest(const View& v, float x, float y, float* fraction) {
  // Pills (in each pill's own rotated coordinates).
  for (const ButtonSpec& b : kButtons) {
    CGPoint p = pillCenter(b);
    float a = b.rotDeg * kPi / 180, dx = x - p.x, dy = y - p.y;
    float lx = dx * std::cos(a) + dy * std::sin(a), ly = -dx * std::sin(a) + dy * std::cos(a);
    if (std::fabs(lx) <= kPillW / 2 && std::fabs(ly) <= kPillH / 2) return b.hit;
  }
  // The physical buttons on the outline (only the parts not hidden by the body).
  if (x < kStageW) {
    CGPoint d = CGPointMake((x - kDevX) / kDevScale, (y - kDevY) / kDevScale);
    const Outline& o = shapes();
    if (CGPathContainsPoint(o.red, nullptr, d, true)) return kHitBtnP;
    if (!CGPathContainsPoint(o.body, nullptr, d, true)) {
      if (CGPathContainsPoint(o.yellow, nullptr, d, true)) return kHitBtnA;
      if (CGPathContainsPoint(o.blue, nullptr, d, true)) return kHitBtnB;
    }
  }
  if (!v.sidebar) {
    if (showNowPlaying(v) && inRect(nowPlayingRect(), x, y)) return kHitNowPlaying;
    if (showQrPill(v) && inRect(qrPillRect(v), x, y)) return kHitQrOpen;
    return inRect(showSidebarRect(), x, y) ? kHitShowSidebar : kHitNone;
  }
  if (x < kStageW) return kHitNone;
  y += v.scroll;  // sidebar content coordinates
  Hit cardHit = kHitNone;
  sidebarCards(CardCtx{nullptr, v, x, y, &cardHit}, 20);
  if (cardHit != kHitNone) return cardHit;
  y -= rowsOffset(v);
  for (const Row& r : rows()) {
    if (r.kind == Row::Battery) {
      float mid = r.y + r.h / 2;
      if (inRect(CGRectInset(capRect(kSideX1, mid - kCap / 2), -3, -3), x, y)) return kHitBatteryUp;
      if (inRect(CGRectInset(capRect(kSideX1 - kCap - 6, mid - kCap / 2), -3, -3), x, y)) return kHitBatteryDown;
    } else if (r.kind == Row::BatteryBar) {
      if (x >= kSideX0 - 4 && x <= kSideX1 + 4 && y >= r.y - 4 && y < r.y + r.h + 2) {
        if (fraction) *fraction = std::fmin(1.0f, std::fmax(0.0f, (x - kSideX0) / (kSideX1 - kSideX0)));
        return kHitBatteryBar;
      }
    } else if (r.hit != kHitNone && inRect(rowRect(r), x, y)) {
      return r.hit;
    }
  }
  return kHitNone;
}

void renderChrome(const View& v, uint32_t* pixels, int w, int h, float scale) {
  g_scale = scale;
  g_theme = v.dark ? &kDarkTheme : &kLightTheme;
  std::memset(pixels, 0, (size_t)w * h * 4);
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  // BGRA in memory, premultiplied: SDL_PIXELFORMAT_ARGB8888 on a little-endian Mac.
  CGContextRef c = CGBitmapContextCreate(pixels, w, h, 8, (size_t)w * 4, cs,
                                         kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
  CGColorSpaceRelease(cs);
  if (!c) return;
  // Flip to y-down (like UIKit) and scale layout units to pixels.
  CGContextTranslateCTM(c, 0, h);
  CGContextScaleCTM(c, scale, -scale);
  CGContextSetAllowsAntialiasing(c, true);
  CGContextSetShouldAntialias(c, true);

  drawBackground(c, v);
  drawDevice(c, v);
  for (int i = 0; i < 3; ++i) drawPill(c, v, i);
  if (v.sidebar) {
    drawSidebar(c, v);
  } else {
    drawShowSidebarButton(c, v);
    if (showNowPlaying(v)) drawNowPlaying(c, v);
    if (showQrPill(v)) drawQrPill(c, v);
  }
  if (v.opened) drawToast(c, "Opened in your browser");
  CGContextRelease(c);
}

bool writePng(const char* path, const uint8_t* rgba, int w, int h) {
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef c = CGBitmapContextCreate((void*)rgba, w, h, 8, (size_t)w * 4, cs,
                                         kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(cs);
  if (!c) return false;
  CGImageRef img = CGBitmapContextCreateImage(c);
  CGContextRelease(c);
  CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)path, std::strlen(path), false);
  CGImageDestinationRef dst = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
  bool ok = false;
  if (dst) {
    CGImageDestinationAddImage(dst, img, nullptr);
    ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
  }
  CFRelease(url);
  CGImageRelease(img);
  return ok;
}

}  // namespace dassim::ui
