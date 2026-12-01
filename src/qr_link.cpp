// Which QR code is on the emulated screen, and opening or copying it.
//
// Two M5GFX hooks feed this (see scripts/dassim_patch.py):
//   dassim_qr_seen(text)       lgfx_qrcode_initText() encoded `text`. Both M5GFX's
//                              qrcode() and firmware's own QR drawing go through it.
//   dassim_panel_write(w, h)   the firmware wrote a w x h block to the panel.
//
// Firmware draws a frame and then pushes it, or clears the screen and then
// draws on it directly. Either way, a whole-screen write starts a new frame.
// So: a QR code is on screen from the moment it's encoded until a whole-screen
// write arrives with no QR code encoded since the previous one. A screen that
// redraws (a countdown, say) encodes its QR code again every frame, so it
// stays put; a screen that doesn't redraw just keeps its last frame, which is
// still showing the QR code. Drawing into a canvas (M5Canvas) never touches the
// panel, only its pushSprite() does, which is exactly the frame boundary.
#include "qr_link.h"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "window_ui.h"

extern char** environ;

namespace dassim {
int webMacPort(int watchPort);  // WebServer.cpp: the Mac port a watch port is served on, or -1
std::string macLanIpString();    // WiFi.cpp
void hotspotPhoneJoined();       // WiFi.cpp

namespace qr {
namespace {

std::mutex& g_lock = *new std::mutex;  // never destroyed: the hooks may run during exit
std::string g_onScreen;          // payload on screen, empty for none
bool g_seenThisFrame = false;    // a QR code was encoded since the last whole-screen write

using Clock = std::chrono::steady_clock;
Clock::time_point g_copiedAt, g_openedAt;
constexpr auto kFeedback = std::chrono::milliseconds(1600);

void announce(const std::string& payload) {
  if (payload.empty()) std::printf("[DasSim] QR code gone from the screen\n");
  else std::printf("[DasSim] QR code on screen: %s\n", payload.c_str());
  std::fflush(stdout);
}

bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

// "WIFI:T:WPA;S:name;P:pass;;" (with \ escaping ; , : " and \).
void parseWifi(const std::string& s, Info* info) {
  size_t i = 5;  // after "WIFI:"
  while (i < s.size()) {
    size_t colon = s.find(':', i);
    if (colon == std::string::npos) break;
    std::string key = s.substr(i, colon - i), value;
    size_t j = colon + 1;
    for (; j < s.size() && s[j] != ';'; ++j) {
      if (s[j] == '\\' && j + 1 < s.size()) ++j;
      value += s[j];
    }
    if (key == "S") info->ssid = value;
    else if (key == "P") info->password = value;
    i = j + 1;
    if (i < s.size() && s[i] == ';') break;  // ";;" ends it
  }
}

// Splits "scheme://host:port/rest". Returns false for anything else.
bool splitUrl(const std::string& url, std::string* scheme, std::string* host, int* port, std::string* rest) {
  size_t sep = url.find("://");
  if (sep == std::string::npos) return false;
  *scheme = url.substr(0, sep);
  size_t hostStart = sep + 3;
  size_t end = url.find_first_of("/?#", hostStart);
  std::string hostPort = url.substr(hostStart, end == std::string::npos ? std::string::npos : end - hostStart);
  *rest = end == std::string::npos ? "" : url.substr(end);
  size_t colon = hostPort.rfind(':');
  if (colon != std::string::npos && hostPort.find(']') == std::string::npos) {
    *host = hostPort.substr(0, colon);
    *port = std::atoi(hostPort.c_str() + colon + 1);
  } else {
    *host = hostPort;
    *port = *scheme == "https" ? 443 : 80;
  }
  return true;
}

bool isMacHost(const std::string& host) {
  return host == "localhost" || host == "127.0.0.1" || host == macLanIpString();
}

Info classify(const std::string& payload) {
  Info info;
  info.payload = payload;
  if (payload.empty()) return info;
  if (startsWith(payload, "WIFI:")) {
    info.kind = Kind::Wifi;
    parseWifi(payload, &info);
    info.shown = info.ssid;
    return info;
  }
  std::string scheme, host, rest;
  int port;
  if ((startsWith(payload, "http://") || startsWith(payload, "https://")) &&
      splitUrl(payload, &scheme, &host, &port, &rest)) {
    info.kind = Kind::Url;
    info.shown = payload.substr(scheme.size() + 3);
    info.local = isMacHost(host);
    return info;
  }
  info.kind = Kind::Text;
  info.shown = payload;
  return info;
}

// The watch's web server listens on port 80; on the Mac it may have had to
// take another port (80 busy). Point links at wherever it really is.
std::string macUrl(const std::string& url) {
  std::string scheme, host, rest;
  int port;
  if (!splitUrl(url, &scheme, &host, &port, &rest) || scheme != "http" || !isMacHost(host)) return url;
  int mac = webMacPort(port);
  if (mac <= 0 || mac == port) return url;
  return scheme + "://" + host + ":" + std::to_string(mac) + (rest.empty() ? "/" : rest);
}

bool run(const char* const argv[], const std::string* input = nullptr) {
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  int fds[2] = {-1, -1};
  if (input) {
    if (pipe(fds) != 0) return false;
    posix_spawn_file_actions_adddup2(&fa, fds[0], 0);
    posix_spawn_file_actions_addclose(&fa, fds[1]);
  }
  pid_t pid;
  int err = posix_spawn(&pid, argv[0], &fa, nullptr, const_cast<char* const*>(argv), environ);
  posix_spawn_file_actions_destroy(&fa);
  if (input) {
    close(fds[0]);
    if (!err) (void)!write(fds[1], input->data(), input->size());
    close(fds[1]);
  }
  if (err) return false;
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool openInBrowser(const std::string& url) {
  const char* argv[] = {"/usr/bin/open", url.c_str(), nullptr};
  bool ok = run(argv);
  std::printf("[DasSim] %s %s in the browser\n", ok ? "opened" : "could not open", url.c_str());
  std::fflush(stdout);
  if (ok) {
    std::lock_guard<std::mutex> l(g_lock);
    g_openedAt = Clock::now();
  }
  return ok;
}

}  // namespace

Info current() {
  // The window asks every pass of its loop: classify each payload once.
  static Info cached;
  std::string payload;
  {
    std::lock_guard<std::mutex> l(g_lock);
    payload = g_onScreen;
    if (payload == cached.payload) return cached;
  }
  Info info = classify(payload);
  std::lock_guard<std::mutex> l(g_lock);
  cached = info;
  return info;
}

bool open() {
  Info info = current();
  if (info.kind == Kind::Url) return openInBrowser(macUrl(info.payload));
  if (info.kind == Kind::Wifi) {
    // As if a phone had scanned the code and joined the hotspot; its setup
    // page is served by the firmware's WebServer (port 80 on the watch).
    hotspotPhoneJoined();
    int port = webMacPort(80);
    if (port <= 0) {
      std::printf("[DasSim] the watch's setup page isn't being served (no WebServer on port 80)\n");
      std::fflush(stdout);
      return false;
    }
    return openInBrowser("http://localhost" + (port == 80 ? std::string() : ":" + std::to_string(port)) + "/");
  }
  return false;
}

bool copy() {
  Info info = current();
  if (info.kind == Kind::None) return false;
  std::string text = info.kind == Kind::Url ? macUrl(info.payload) : info.payload;
  const char* argv[] = {"/usr/bin/pbcopy", nullptr};
  bool ok = run(argv, &text);
  if (ok) {
    std::lock_guard<std::mutex> l(g_lock);
    g_copiedAt = Clock::now();
  }
  return ok;
}

bool recentlyCopied() {
  std::lock_guard<std::mutex> l(g_lock);
  return g_copiedAt != Clock::time_point() && Clock::now() - g_copiedAt < kFeedback;
}
bool recentlyOpened() {
  std::lock_guard<std::mutex> l(g_lock);
  return g_openedAt != Clock::time_point() && Clock::now() - g_openedAt < kFeedback + std::chrono::milliseconds(400);
}

}  // namespace qr
}  // namespace dassim

// ---- hooks called from M5GFX (see dassim_patch.py) ---------------------------

extern "C" void dassim_qr_seen(const char* text) {
  using namespace dassim::qr;
  std::string s = text ? text : "";
  std::lock_guard<std::mutex> l(g_lock);
  g_seenThisFrame = true;
  if (s != g_onScreen) {
    g_onScreen = s;
    announce(s);
  }
}

namespace lgfx { inline namespace v1 {
void dassim_panel_write(int w, int h) {
  using namespace dassim::qr;
  // "Whole screen": nearly all of the 466 x 466 panel (DasOrb pushes 466 x 466).
  constexpr int kMin = (int)(dassim::ui::kPanelSize * 0.9f);
  if (w < kMin || h < kMin) return;
  std::lock_guard<std::mutex> l(g_lock);
  if (!g_seenThisFrame && !g_onScreen.empty()) {
    g_onScreen.clear();
    announce(g_onScreen);
  }
  g_seenThisFrame = false;
}
}}  // namespace lgfx::v1
