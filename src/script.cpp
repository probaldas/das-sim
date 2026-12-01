// Scripted input: dassim --script <file>
//
// Drive the firmware without touching the mouse, for demos, screenshots and
// automated checks (think XCUITest, but a plain text file). One command per
// line; '#' starts a comment. Times are milliseconds since the firmware
// started, or "+N" for N ms after the previous line.
//
//   1000  tap 233 233          # touch down/up at x,y (panel pixels)
//   +500  hold 233 233 800     # press and hold for 800 ms
//   +500  swipe 400 233 60 233 # drag from (400,233) to (60,233), 250 ms
//   +500  swipe 233 60 233 400 600   # ... over 600 ms
//   +500  press a              # click a button: a (yellow), b (blue), p (power)
//   +500  press b 1500         # hold a button for 1.5 s
//   +500  key c                # same as pressing C in the window ([ ] c w i , . - =)
//   +500  key space            # named keys: space, return, esc
//   +500  shot out/home.png    # save a screenshot (466x466 PNG)
//   +500  winshot out/win.png  # save the whole window (frame, pills, sidebar)
//   +500  mouse down 330 320   # mouse on the window: down / move / up at x y
//                              # in window layout units (screen centre = 330 320)
//   +500  mouse wheel 780 -5   # scroll wheel at x (sidebar is x > 660); -5 = 5 notches down
//   +500  quit
#include <M5GFX.h>

#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "DasSim.h"

uint32_t millis();

namespace dassim {
void simKey(int sym);  // DasSim.cpp
void requestWindowShot(const char* path);  // window.cpp
void scriptMouse(const char* what, float x, float y);

namespace {
struct Cmd { uint32_t at; std::string verb; std::vector<std::string> args; int line; };
std::vector<Cmd> g_cmds;
size_t g_next = 0;
uint32_t g_t0 = 0;

// Touch currently injected by the script (read by the touch panel hook).
std::mutex g_touchLock;
struct Gesture { bool active = false; uint32_t start = 0, dur = 0; int x1, y1, x2, y2; } g_gesture;
struct Button { bool active = false; uint32_t until = 0; std::vector<int> gpios; } g_button;

int gpioFor(const std::string& b) { return b == "a" ? 39 : b == "b" ? 38 : b == "p" ? 36 : -1; }
}  // namespace

bool loadScript(const char* path) {
  std::ifstream in(path);
  if (!in) { std::printf("[DasSim] can't read script %s\n", path); return false; }
  std::string line;
  uint32_t prev = 0;
  int n = 0;
  while (std::getline(in, line)) {
    ++n;
    auto hash = line.find('#');
    if (hash != std::string::npos) line.erase(hash);
    std::istringstream ls(line);
    std::string when, verb;
    if (!(ls >> when >> verb)) continue;
    uint32_t at = when[0] == '+' ? prev + (uint32_t)std::stoul(when.substr(1)) : (uint32_t)std::stoul(when);
    Cmd c{at, verb, {}, n};
    std::string a;
    while (ls >> a) c.args.push_back(a);
    g_cmds.push_back(c);
    prev = at;
  }
  std::printf("[DasSim] script %s: %zu steps\n", path, g_cmds.size());
  return true;
}

void runScript() {
  uint32_t now = millis();
  if (!g_t0) g_t0 = now;
  uint32_t t = now - g_t0;
  {
    std::lock_guard<std::mutex> l(g_touchLock);
    if (g_button.active && int32_t(now - g_button.until) >= 0) {
      for (int g : g_button.gpios) lgfx::gpio_hi(g);
      g_button.active = false;
    }
  }
  while (g_next < g_cmds.size() && g_cmds[g_next].at <= t) {
    const Cmd& c = g_cmds[g_next++];
    auto num = [&](size_t i, int d) { return i < c.args.size() ? std::atoi(c.args[i].c_str()) : d; };
    std::lock_guard<std::mutex> l(g_touchLock);
    if (c.verb == "tap" || c.verb == "hold") {
      int x = num(0, 233), y = num(1, 233);
      g_gesture = {true, now, (uint32_t)(c.verb == "tap" ? 80 : num(2, 600)), x, y, x, y};
    } else if (c.verb == "swipe" || c.verb == "drag") {
      g_gesture = {true, now, (uint32_t)num(4, 250), num(0, 233), num(1, 233), num(2, 233), num(3, 233)};
    } else if (c.verb == "press") {
      // "press a 120", or several buttons at once: "press a+b 1500".
      std::vector<int> gs;
      std::string names = c.args.empty() ? "" : c.args[0];
      for (size_t p = 0; p <= names.size();) {
        size_t e = names.find('+', p);
        if (e == std::string::npos) e = names.size();
        int g = gpioFor(names.substr(p, e - p));
        if (g >= 0) gs.push_back(g);
        p = e + 1;
      }
      if (!gs.empty()) {
        for (int g : gs) lgfx::gpio_lo(g);
        g_button = {true, now + (uint32_t)num(1, 120), gs};
      }
    } else if (c.verb == "key" && !c.args.empty()) {
      const std::string& k = c.args[0];
      simKey(k == "space" ? ' ' : k == "return" ? '\r' : k == "esc" ? 27 : k[0]);
    } else if (c.verb == "shot") {
      saveScreenshot(c.args.empty() ? nullptr : c.args[0].c_str());
    } else if (c.verb == "winshot" && !c.args.empty()) {
      requestWindowShot(c.args[0].c_str());
    } else if (c.verb == "mouse" && !c.args.empty()) {
      scriptMouse(c.args[0].c_str(), (float)num(1, 0), (float)num(2, 0));
    } else if (c.verb == "quit") {
      requestQuit();
    } else {
      std::printf("[DasSim] script line %d: unknown command \"%s\"\n", c.line, c.verb.c_str());
    }
  }
}
}  // namespace dassim

namespace dassim { bool mouseTouch(lgfx::touch_point_t* tp); }  // window.cpp

namespace lgfx { inline namespace v1 {
// All touches come through here: a scripted gesture if one is running,
// otherwise the mouse on the screen.
bool dassim_touch_override(touch_point_t* tp) {
  std::lock_guard<std::mutex> l(dassim::g_touchLock);
  auto& g = dassim::g_gesture;
  if (!g.active) return dassim::mouseTouch(tp);
  uint32_t el = millis() - g.start;
  if (el > g.dur) {
    // One release report, then hand touch back to the mouse.
    g.active = false;
    tp->x = (int16_t)g.x2; tp->y = (int16_t)g.y2; tp->size = 0; tp->id = 0;
    return true;
  }
  float f = g.dur ? (float)el / (float)g.dur : 1.0f;
  tp->x = (int16_t)std::lround(g.x1 + (g.x2 - g.x1) * f);
  tp->y = (int16_t)std::lround(g.y1 + (g.y2 - g.y1) * f);
  tp->size = 1;
  tp->id = 0;
  return true;
}
}}  // namespace lgfx::v1
