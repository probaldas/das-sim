// Draws the simulator window's chrome with Core Graphics and Core Text, the
// same C APIs UIKit/AppKit drawing sits on (CGContext, CGPath, CTLine).
// window.cpp uploads the result into an SDL texture over the panel.
#if !defined(__APPLE__)
#error "DasSim's window chrome uses Core Graphics (macOS). Other platforms need their own chrome_*.cpp."
#endif

#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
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
    add(Row::Toggle, kHitWifi, "Wi-Fi network", "W", 30);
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
  CTFontRef body, bold, small, heading, cap;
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
    CFRelease(mono);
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
  fillRound(c, r, 5, Color(0x55555C));                                    // edge (thicker at the bottom)
  fillRound(c, CGRectMake(r.origin.x + 1, r.origin.y + 1, r.size.width - 2, r.size.height - 3), 4,
            Color(0x3A3A40));
  text(c, label, fonts().cap, Color(0xFFFFFF), r.origin.x + r.size.width / 2, r.origin.y + 15, 1);
}

void drawBackground(CGContextRef c, const View& v) {
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGFloat comps[] = {0x23 / 255.0, 0x23 / 255.0, 0x27 / 255.0, 1, 0x14 / 255.0, 0x14 / 255.0, 0x16 / 255.0, 1};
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
    CGContextSetFillColorWithColor(c, Color(0x1C1C1F));
    CGContextFillRect(c, CGRectMake(kStageW, 0, kSidebarW, kStageH));
    CGContextSetFillColorWithColor(c, Color(0x000000));
    CGContextFillRect(c, CGRectMake(kStageW, 0, 1, kStageH));
  }
}

void drawDevice(CGContextRef c, const View& v) {
  const Outline& o = shapes();
  CGContextSaveGState(c);
  CGContextTranslateCTM(c, kDevX, kDevY);
  CGContextScaleCTM(c, kDevScale, kDevScale);

  // Drop shadow under the whole device (one layer, so it's one shadow).
  shadow(c, 0, 10, 24, Color(0x000000, 0.8f));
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
  shadow(c, 0, 2, 8, Color(0x000000, 0.4f));
  fillRound(c, r, kPillH / 2, Color(down ? 0x34343C : hover ? 0x34343A : 0x2A2A2E));
  CGContextRestoreGState(c);
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), kPillH / 2, down ? Color(b.lit) : Color(0xFFFFFF, 0.12f), 1);
  fillCircle(c, -kPillW / 2 + 17, 0, 5, Color(b.color));
  text(c, b.name, fonts().bold, Color(0xEEEEEE), -kPillW / 2 + 29, 4.5f);
  keycap(c, capRect(kPillW / 2 - 7, -kCap / 2), b.key);
  CGContextRestoreGState(c);
}

void toggleSwitch(CGContextRef c, float x, float y, bool on) {
  CGRect r = CGRectMake(x, y, 30, 18);
  fillRound(c, r, 9, on ? Color(0x30D158) : Color(0x48484E));
  fillCircle(c, on ? x + 21 : x + 9, y + 9, 7, Color(0xF2F2F2));
}

void drawSidebar(CGContextRef c, const View& v) {
  const Fonts& f = fonts();
  for (const Row& r : rows()) {
    if (r.hit != kHitNone && r.kind != Row::BatteryBar && (v.hover == r.hit || v.active == r.hit)) {
      fillRound(c, rowRect(r), 6, Color(0xFFFFFF, v.active == r.hit ? 0.10f : 0.05f));
    }
    float mid = r.y + r.h / 2;
    float base = mid + 4.5f;
    switch (r.kind) {
      case Row::Heading:
        text(c, r.label, f.heading, Color(0x8A8A8E), kSideX0, r.y + 12, 0, 0.7f);
        break;
      case Row::Note:
        text(c, r.label, f.small, Color(0x77777C), kSideX0, r.y + 12);
        break;
      case Row::Button: {
        const ButtonSpec& b = kButtons[r.button];
        fillCircle(c, kSideX0 + 5, mid, 5, Color(b.color));
        text(c, r.label, f.body, Color(0xDDDDDD), kSideX0 + 18, base);
        CGRect cap = capRect(kSideX1, mid - kCap / 2);
        keycap(c, cap, r.key);
        if (v.pressed[r.button]) strokeRound(c, CGRectInset(cap, -1.5f, -1.5f), 6, Color(b.lit), 1.5f);
        break;
      }
      case Row::Battery: {
        float w = text(c, "Battery ", f.body, Color(0xDDDDDD), kSideX0, base);
        std::string pct = std::to_string(v.battery) + "%";
        text(c, pct.c_str(), f.bold, Color(0xFFFFFF), kSideX0 + w, base);
        CGRect up = capRect(kSideX1, mid - kCap / 2), dn = capRect(kSideX1 - kCap - 6, mid - kCap / 2);
        for (auto [rect, hit, label] : {std::tuple{dn, kHitBatteryDown, "["}, std::tuple{up, kHitBatteryUp, "]"}}) {
          if (v.hover == hit || v.active == hit)
            fillRound(c, CGRectInset(rect, -3, -3), 7, Color(0xFFFFFF, v.active == hit ? 0.14f : 0.07f));
          keycap(c, rect, label);
        }
        break;
      }
      case Row::BatteryBar: {
        CGRect bar = CGRectMake(kSideX0, r.y + 3, kSideX1 - kSideX0, 5);
        fillRound(c, bar, 2.5f, Color(0x3A3A3E, v.hover == r.hit ? 1.0f : 0.8f));
        uint32_t col = v.charging || v.battery > 20 ? 0x30D158 : v.battery > 10 ? 0xFF9F0A : 0xFF453A;
        float w = bar.size.width * v.battery / 100.0f;
        if (w > 0) fillRound(c, CGRectMake(bar.origin.x, bar.origin.y, std::fmax(w, 5), 5), 2.5f, Color(col));
        break;
      }
      case Row::Toggle: {
        bool on = r.hit == kHitCharging ? v.charging : r.hit == kHitWifi ? v.wifi : v.phone;
        text(c, r.label, f.body, Color(0xDDDDDD), kSideX0, base);
        toggleSwitch(c, kSideX1 - kCap - 10 - 30, mid - 9, on);
        keycap(c, capRect(kSideX1, mid - kCap / 2), r.key);
        break;
      }
      case Row::Tool:
        text(c, r.label, f.body, Color(0xDDDDDD), kSideX0, base);
        keycap(c, capRect(kSideX1, mid - kCap / 2), r.key);
        break;
    }
  }
}

void drawShowSidebarButton(CGContextRef c, const View& v) {
  CGRect r = showSidebarRect();
  bool hot = v.hover == kHitShowSidebar || v.active == kHitShowSidebar;
  fillRound(c, r, r.size.height / 2, Color(hot ? 0x34343A : 0x2A2A2E));
  strokeRound(c, CGRectInset(r, 0.5f, 0.5f), r.size.height / 2, Color(0xFFFFFF, 0.12f), 1);
  text(c, "Show sidebar", fonts().body, Color(0xDDDDDD), r.origin.x + 14, r.origin.y + 20.5f);
  keycap(c, capRect(r.origin.x + r.size.width - 6, r.origin.y + 5), "H");
}

}  // namespace

// ---- public ----------------------------------------------------------------------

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
  if (!v.sidebar) return inRect(showSidebarRect(), x, y) ? kHitShowSidebar : kHitNone;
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
  if (v.sidebar) drawSidebar(c, v); else drawShowSidebarButton(c, v);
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
