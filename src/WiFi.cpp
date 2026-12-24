#include <WiFi.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "DasSim.h"

uint32_t millis();

namespace dassim { extern std::atomic<uint32_t> g_webClientsSeen; }  // WebServer.cpp

namespace {
// What the firmware asked for, and what the fake radio is doing.
std::recursive_mutex g_lock;
wifi_mode_t g_mode = WIFI_OFF;
enum class Link { Idle, Joining, Up, Failed } g_link = Link::Idle;
std::string g_ssid, g_pass;
uint32_t g_joinAt = 0;
uint8_t g_failReason = 0;
bool g_wasUp = false;
bool g_apOn = false;
bool g_phoneJoined = false;      // pretend phone on the hotspot (see softAPgetStationNum)
uint32_t g_webClientsAtAp = 0;   // web clients seen before the hotspot came up

// Scan
std::atomic<int> g_scanState{-2};  // WIFI_SCAN_FAILED = nothing yet
uint32_t g_scanDoneAt = 0;
struct FakeNet { const char* ssid; int rssi; wifi_auth_mode_t auth; };
const FakeNet kNets[] = {
    {"DasSim Wi-Fi", -48, WIFI_AUTH_WPA2_PSK},
    {"Coffee Shop", -67, WIFI_AUTH_OPEN},
    {"Neighbour 5G-not", -79, WIFI_AUTH_WPA2_WPA3_PSK},
    {"missing", -90, WIFI_AUTH_WPA2_PSK},
};

struct Handler { wifi_event_id_t id; arduino_event_id_t filter; WiFiEventCb cb; WiFiEventFuncCb fcb; WiFiEventSysCb scb; };
std::vector<Handler> g_handlers;
wifi_event_id_t g_nextId = 1;
std::once_flag g_tickerOnce;

void fire(arduino_event_id_t ev, uint8_t reason = 0) {
  arduino_event_t e{};
  e.event_id = ev;
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    e.event_info.wifi_sta_disconnected.reason = reason;
    size_t n = std::min<size_t>(g_ssid.size(), 32);
    std::memcpy(e.event_info.wifi_sta_disconnected.ssid, g_ssid.data(), n);
    e.event_info.wifi_sta_disconnected.ssid_len = (uint8_t)n;
  }
  std::vector<Handler> hs;
  { std::lock_guard<std::recursive_mutex> l(g_lock); hs = g_handlers; }
  for (auto& h : hs) {
    if (h.filter != ARDUINO_EVENT_MAX && h.filter != ev) continue;
    if (h.cb) h.cb(ev);
    if (h.fcb) h.fcb(ev, e.event_info);
    if (h.scb) h.scb(&e);
  }
}

void startTicker() {
  std::call_once(g_tickerOnce, [] {
    std::thread([] {
      for (;;) {
        WiFi.dassimTick();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
      }
    }).detach();
  });
}

IPAddress macLanIp() {
  IPAddress best(127, 0, 0, 1);
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) return best;
  for (ifaddrs* a = list; a; a = a->ifa_next) {
    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
    if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
    uint32_t v = ((sockaddr_in*)a->ifa_addr)->sin_addr.s_addr;
    best = IPAddress(v);
    if (std::strcmp(a->ifa_name, "en0") == 0) break;  // prefer the main interface
  }
  freeifaddrs(list);
  return best;
}
}  // namespace

WiFiClass WiFi;

void WiFiClass::dassimTick() {
  std::unique_lock<std::recursive_mutex> l(g_lock);
  bool radio = (g_mode & WIFI_STA) != 0;
  bool simNet = dassim::state().wifiConnected;
  uint32_t now = millis();
  if (g_scanState == WIFI_SCAN_RUNNING && int32_t(now - g_scanDoneAt) >= 0) g_scanState = (int)(sizeof kNets / sizeof kNets[0]);

  if (g_link == Link::Joining && int32_t(now - g_joinAt) >= 0) {
    uint8_t reason = 0;
    if (!simNet || g_ssid == "missing") reason = WIFI_REASON_NO_AP_FOUND;
    else if (g_pass == "wrong") reason = WIFI_REASON_AUTH_FAIL;
    if (reason) {
      g_link = Link::Failed;
      g_failReason = reason;
      l.unlock();
      std::printf("[DasSim] Wi-Fi: could not join \"%s\" (%s)\n", g_ssid.c_str(),
                  reason == WIFI_REASON_AUTH_FAIL ? "wrong password" : "not found");
      fire(ARDUINO_EVENT_WIFI_STA_DISCONNECTED, reason);
      l.lock();
      if (autoReconnect_ && radio) { g_link = Link::Joining; g_joinAt = now + 3000; }
    } else {
      g_link = Link::Up;
      g_wasUp = true;
      l.unlock();
      std::printf("[DasSim] Wi-Fi: joined \"%s\" (really the Mac's network)\n", g_ssid.c_str());
      std::fflush(stdout);
      fire(ARDUINO_EVENT_WIFI_STA_CONNECTED);
      fire(ARDUINO_EVENT_WIFI_STA_GOT_IP);
      return;
    }
  }
  if (g_link == Link::Up && (!simNet || !radio)) {
    g_link = radio && autoReconnect_ ? Link::Joining : Link::Idle;
    g_joinAt = now + 1000;
    l.unlock();
    fire(ARDUINO_EVENT_WIFI_STA_DISCONNECTED, WIFI_REASON_BEACON_TIMEOUT);
  }
}

bool WiFiClass::mode(wifi_mode_t m) {
  startTicker();
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!(m & WIFI_STA) && g_link != Link::Idle) { g_link = Link::Idle; }
  if (!(m & WIFI_AP)) g_apOn = g_phoneJoined = false;
  g_mode = m;
  return true;
}
wifi_mode_t WiFiClass::getMode() { std::lock_guard<std::recursive_mutex> l(g_lock); return g_mode; }

wl_status_t WiFiClass::begin(const char* ssid, const char* pass, int32_t, const uint8_t*, bool connect) {
  startTicker();
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!(g_mode & WIFI_STA)) g_mode = (wifi_mode_t)(g_mode | WIFI_STA);
  g_ssid = ssid ? ssid : "";
  g_pass = pass ? pass : "";
  if (!connect) return WL_DISCONNECTED;
  g_link = Link::Joining;
  g_joinAt = millis() + 900;  // a believable join time
  return WL_DISCONNECTED;
}
wl_status_t WiFiClass::begin() { return begin(g_ssid.c_str(), g_pass.c_str()); }
bool WiFiClass::reconnect() { return begin() != WL_CONNECT_FAILED; }

bool WiFiClass::disconnect(bool wifioff, bool eraseap) {
  bool wasUp;
  {
    std::lock_guard<std::recursive_mutex> l(g_lock);
    wasUp = g_link == Link::Up;
    g_link = Link::Idle;
    if (eraseap) { g_ssid.clear(); g_pass.clear(); }
    if (wifioff) g_mode = (wifi_mode_t)(g_mode & ~WIFI_STA);
  }
  if (wasUp) fire(ARDUINO_EVENT_WIFI_STA_DISCONNECTED, WIFI_REASON_ASSOC_LEAVE);
  return true;
}

wl_status_t WiFiClass::status() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (g_mode == WIFI_OFF) return WL_STOPPED;
  switch (g_link) {
    case Link::Up: return WL_CONNECTED;
    case Link::Failed: return g_failReason == WIFI_REASON_NO_AP_FOUND ? WL_NO_SSID_AVAIL : WL_CONNECT_FAILED;
    case Link::Joining: return WL_DISCONNECTED;
    default: return g_wasUp ? WL_DISCONNECTED : WL_IDLE_STATUS;
  }
}
bool WiFiClass::waitForConnectResult(unsigned long timeoutMs) {
  uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    wl_status_t s = status();
    if (s == WL_CONNECTED || s == WL_CONNECT_FAILED || s == WL_NO_SSID_AVAIL) return s == WL_CONNECTED;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return false;
}
String WiFiClass::SSID() { std::lock_guard<std::recursive_mutex> l(g_lock); return g_link == Link::Up ? String(g_ssid) : String(); }
int8_t WiFiClass::RSSI() { return status() == WL_CONNECTED ? (int8_t)dassim::state().rssi : 0; }
IPAddress WiFiClass::localIP() { return status() == WL_CONNECTED ? macLanIp() : IPAddress(); }
IPAddress WiFiClass::gatewayIP() { IPAddress ip = localIP(); if (ip != IPAddress()) ip[3] = 1; return ip; }
String WiFiClass::macAddress() { return "02:DA:55:51:4D:01"; }
uint8_t* WiFiClass::macAddress(uint8_t* mac) { const uint8_t m[6] = {2, 0xDA, 0x55, 0x51, 0x4D, 1}; std::memcpy(mac, m, 6); return mac; }

int16_t WiFiClass::scanNetworks(bool async, bool, bool, uint32_t, uint8_t, const char*, const uint8_t*) {
  startTicker();
  g_scanDoneAt = millis() + 1500;
  g_scanState = WIFI_SCAN_RUNNING;
  if (async) return WIFI_SCAN_RUNNING;
  while (scanComplete() == WIFI_SCAN_RUNNING) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  return scanComplete();
}
int16_t WiFiClass::scanComplete() { return (int16_t)g_scanState.load(); }
void WiFiClass::scanDelete() { g_scanState = WIFI_SCAN_FAILED; }
static bool scanIndexOk(uint8_t i) { return g_scanState > 0 && i < g_scanState; }
String WiFiClass::SSID(uint8_t i) { return scanIndexOk(i) ? String(kNets[i].ssid) : String(); }
int32_t WiFiClass::RSSI(uint8_t i) { return scanIndexOk(i) ? kNets[i].rssi : 0; }
wifi_auth_mode_t WiFiClass::encryptionType(uint8_t i) { return scanIndexOk(i) ? kNets[i].auth : WIFI_AUTH_OPEN; }

bool WiFiClass::softAP(const char* ssid, const char* pass, int, int, int, bool) {
  startTicker();
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_mode = (wifi_mode_t)(g_mode | WIFI_AP);
  if (!g_apOn) { g_phoneJoined = false; g_webClientsAtAp = dassim::g_webClientsSeen; }
  g_apOn = true;
  apSsid_ = ssid ? ssid : "";
  std::printf("[DasSim] hotspot \"%s\" is up (password \"%s\"). DasSim has no real hotspot:\n"
              "         open the firmware's web pages from this Mac's browser at http://localhost/\n",
              apSsid_.c_str(), pass ? pass : "");
  std::fflush(stdout);
  return true;
}
bool WiFiClass::softAPConfig(IPAddress local, IPAddress, IPAddress, IPAddress) { apIp_ = local; return true; }
bool WiFiClass::softAPdisconnect(bool wifioff) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_apOn = false;
  g_phoneJoined = false;
  if (wifioff) g_mode = (wifi_mode_t)(g_mode & ~WIFI_AP);
  return true;
}
// A "phone" counts as joined to the hotspot once a browser has talked to the
// firmware's web server (see WebServer.cpp) since the hotspot came up, or
// when the window's "Join and open setup" says one did (qr_link.cpp).
namespace dassim {
void hotspotPhoneJoined() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!g_apOn) return;
  if (!g_phoneJoined) std::printf("[DasSim] a phone joined hotspot \"%s\" (pretend)\n", WiFi.softAPSSID().c_str());
  std::fflush(stdout);
  g_phoneJoined = true;
}
std::string macLanIpString() { return macLanIp().toString().c_str(); }
}  // namespace dassim
uint8_t WiFiClass::softAPgetStationNum() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  return g_apOn && (g_phoneJoined || dassim::g_webClientsSeen != g_webClientsAtAp) ? 1 : 0;
}

wifi_event_id_t WiFiClass::onEvent(WiFiEventCb cb, arduino_event_id_t ev) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_handlers.push_back({g_nextId, ev, cb, nullptr, nullptr});
  return g_nextId++;
}
wifi_event_id_t WiFiClass::onEvent(WiFiEventFuncCb cb, arduino_event_id_t ev) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_handlers.push_back({g_nextId, ev, nullptr, cb, nullptr});
  return g_nextId++;
}
wifi_event_id_t WiFiClass::onEvent(WiFiEventSysCb cb, arduino_event_id_t ev) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_handlers.push_back({g_nextId, ev, nullptr, nullptr, cb});
  return g_nextId++;
}
void WiFiClass::removeEvent(wifi_event_id_t id) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  for (auto it = g_handlers.begin(); it != g_handlers.end(); ++it)
    if (it->id == id) { g_handlers.erase(it); return; }
}

// Same names as the ESP32 core's STAClass::disconnectReasonName, for the reasons DasSim defines.
const char* WiFiClass::disconnectReasonName(wifi_err_reason_t reason) {
  switch (reason) {
    case WIFI_REASON_UNSPECIFIED: return "UNSPECIFIED";
    case WIFI_REASON_AUTH_EXPIRE: return "AUTH_EXPIRE";
    case WIFI_REASON_AUTH_LEAVE: return "AUTH_LEAVE";
    case WIFI_REASON_ASSOC_LEAVE: return "ASSOC_LEAVE";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "4WAY_HANDSHAKE_TIMEOUT";
    case WIFI_REASON_BEACON_TIMEOUT: return "BEACON_TIMEOUT";
    case WIFI_REASON_NO_AP_FOUND: return "NO_AP_FOUND";
    case WIFI_REASON_AUTH_FAIL: return "AUTH_FAIL";
    case WIFI_REASON_ASSOC_FAIL: return "ASSOC_FAIL";
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "HANDSHAKE_TIMEOUT";
    case WIFI_REASON_CONNECTION_FAIL: return "CONNECTION_FAIL";
    case WIFI_REASON_AP_TSF_RESET: return "AP_TSF_RESET";
    case WIFI_REASON_ROAMING: return "ROAMING";
    case WIFI_REASON_ASSOC_COMEBACK_TIME_TOO_LONG: return "ASSOC_COMEBACK_TIME_TOO_LONG";
    case WIFI_REASON_SA_QUERY_TIMEOUT: return "SA_QUERY_TIMEOUT";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY: return "NO_AP_FOUND_W_COMPATIBLE_SECURITY";
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD: return "NO_AP_FOUND_IN_AUTHMODE_THRESHOLD";
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD: return "NO_AP_FOUND_IN_RSSI_THRESHOLD";
  }
  return "UNKNOWN";
}
