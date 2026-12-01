// Pretend BLE stack with one fake iPhone (see NimBLEDevice.h).
#include <NimBLEDevice.h>
#include <host/ble_store.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>

#include "DasSim.h"
#include "window_ui.h"

namespace {
std::recursive_mutex g_lock;  // the "NimBLE task" lock: callbacks run one at a time
bool g_init = false;
std::string g_name;
NimBLEServer g_server;
NimBLEAdvertising g_adv;
NimBLEClient g_client;
bool g_serverMade = false;
std::vector<std::string> g_bonds;

const char* kPhoneAddr = "4a:53:49:4d:00:01";
const char* kPhoneName = "DasSim iPhone";
const uint16_t kHandle = 1;
NimBLEConnInfo g_conn;  // the fake phone's link (handle NONE when not connected)
// Pairing a new phone needs a yes on both sides, like the real thing: the
// watch answers through injectConfirmPasskey(), the phone through the
// sidebar card (Pair / Cancel). -1 = not answered yet.
bool g_pairing = false;
int g_watchAnswer = -1, g_phoneAnswer = -1;
uint32_t g_code = 0;

std::string bondsFile() { return dassim::dataDir() + "/ble_bonds.txt"; }
void loadBonds() {
  g_bonds.clear();
  std::ifstream in(bondsFile());
  std::string l;
  while (std::getline(in, l)) if (!l.empty()) g_bonds.push_back(l);
}
void saveBonds() {
  std::ofstream out(bondsFile(), std::ios::trunc);
  for (auto& b : g_bonds) out << b << "\n";
}
bool bonded(const std::string& a) { return std::find(g_bonds.begin(), g_bonds.end(), a) != g_bonds.end(); }

// Run a callback on the "NimBLE task" (another thread), like the real stack.
template <typename F> void onBleTask(F f) {
  std::thread([f] { std::lock_guard<std::recursive_mutex> l(g_lock); f(); }).detach();
}
}  // namespace

namespace dassim {
bool blePhoneConnected() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  return g_conn.handle != BLE_HS_CONN_HANDLE_NONE;
}

void bleTogglePhone() {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!g_init || !g_serverMade) {
    std::printf("[DasSim] BLE: firmware hasn't started Bluetooth; the fake iPhone has nothing to join\n");
    return;
  }
  if (g_conn.handle != BLE_HS_CONN_HANDLE_NONE) {
    std::printf("[DasSim] BLE: %s disconnects\n", kPhoneName);
    g_server.disconnect(kHandle, 0x13);
    return;
  }
  bool known = bonded(kPhoneAddr);
  if (!g_adv.isAdvertising() && !known) {
    std::printf("[DasSim] BLE: watch isn't advertising, so %s can't find it\n", kPhoneName);
    return;
  }
  std::printf("[DasSim] BLE: %s connects%s\n", kPhoneName, known ? " (already paired)" : "");
  std::fflush(stdout);
  g_conn = NimBLEConnInfo{};
  g_conn.handle = kHandle;
  g_conn.address = NimBLEAddress(kPhoneAddr, BLE_ADDR_RANDOM);
  g_adv.stop();  // a connection ends advertising
  onBleTask([] {
    if (auto* cb = g_server.callbacks()) cb->onConnect(&g_server, g_conn);
  });
}
}  // namespace dassim

std::string NimBLEClient::getValue(const NimBLEUUID& s, const NimBLEUUID& c) {
  if (s == NimBLEUUID(uint16_t(0x1800)) && c == NimBLEUUID(uint16_t(0x2A00))) return kPhoneName;
  return "";
}
bool NimBLEClient::isConnected() { return g_conn.handle != BLE_HS_CONN_HANDLE_NONE; }
bool NimBLEClient::disconnect(uint8_t r) { return g_server.disconnect(kHandle, r); }

bool NimBLEAdvertising::start(uint32_t, const NimBLEAddress*) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!g_init) return false;
  if (!on_) std::printf("[DasSim] BLE: advertising as \"%s\" (press I to connect the fake iPhone)\n",
                        (name_.empty() ? g_name : name_).c_str());
  on_ = true;
  return true;
}
bool NimBLEAdvertising::stop() { on_ = false; return true; }

bool NimBLEServer::disconnect(uint16_t handle, uint8_t reason) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (handle != kHandle || g_conn.handle == BLE_HS_CONN_HANDLE_NONE) return false;
  NimBLEConnInfo was = g_conn;
  g_conn.handle = BLE_HS_CONN_HANDLE_NONE;
  g_pairing = false;
  onBleTask([was, reason] {
    NimBLEConnInfo c = was;
    if (auto* cb = g_server.callbacks()) cb->onDisconnect(&g_server, c, 0x200 + reason);
    if (g_server.advertisesOnDisconnect()) g_adv.start();
  });
  return true;
}
NimBLEConnInfo NimBLEServer::getPeerInfoByHandle(uint16_t h) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  return h == kHandle && g_conn.handle == kHandle ? g_conn : NimBLEConnInfo{};
}
NimBLEConnInfo NimBLEServer::getPeerInfo(uint8_t i) { return i == 0 ? getPeerInfoByHandle(kHandle) : NimBLEConnInfo{}; }
NimBLEClient* NimBLEServer::getClient(const NimBLEConnInfo& info) { return info.handle == kHandle ? &g_client : nullptr; }
uint8_t NimBLEServer::getConnectedCount() { return g_conn.handle == kHandle ? 1 : 0; }

bool NimBLEDevice::init(const std::string& name) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_name = name;
  if (!g_init) loadBonds();
  g_init = true;
  return true;
}
bool NimBLEDevice::deinit(bool) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  g_adv.stop();
  g_conn.handle = BLE_HS_CONN_HANDLE_NONE;
  g_pairing = false;
  g_init = false;
  g_serverMade = false;
  return true;
}
bool NimBLEDevice::isInitialized() { return g_init; }
bool NimBLEDevice::setDeviceName(const std::string& n) { g_name = n; return true; }
NimBLEServer* NimBLEDevice::createServer() { g_serverMade = true; return &g_server; }
NimBLEServer* NimBLEDevice::getServer() { return g_serverMade ? &g_server : nullptr; }
NimBLEAdvertising* NimBLEDevice::getAdvertising() { return &g_adv; }

bool NimBLEDevice::startSecurity(uint16_t handle, int*) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (handle != kHandle || g_conn.handle != kHandle) return false;
  if (bonded(kPhoneAddr)) {
    // Known phone: re-encrypt with the stored keys, no prompt.
    onBleTask([] {
      g_conn.encrypted = g_conn.bonded = true;
      if (auto* cb = g_server.callbacks()) cb->onAuthenticationComplete(g_conn);
    });
  } else {
    static std::mt19937 rng{std::random_device{}()};
    uint32_t code = rng() % 1000000;
    g_code = code;
    g_pairing = true;
    g_watchAnswer = g_phoneAnswer = -1;
    std::printf("[DasSim] BLE: %s asks to pair, code %06u. Pair (Return) or Cancel (Esc) in the sidebar, "
                "and confirm on the watch too\n", kPhoneName, code);
    std::fflush(stdout);
    onBleTask([code] {
      if (auto* cb = g_server.callbacks()) cb->onConfirmPassKey(g_conn, code);
    });
  }
  return true;
}
namespace {
// Both sides answered (or one said no): finish pairing. Caller holds g_lock.
void finishPairingIfDecided() {
  if (!g_pairing) return;
  bool no = g_watchAnswer == 0 || g_phoneAnswer == 0;
  if (!no && !(g_watchAnswer == 1 && g_phoneAnswer == 1)) return;
  g_pairing = false;
  bool ok = !no;
  const char* who = g_phoneAnswer == 0 ? "on the iPhone" : "on the watch";
  onBleTask([ok, who] {
    if (ok) {
      g_conn.encrypted = g_conn.bonded = true;
      if (!bonded(kPhoneAddr)) { g_bonds.push_back(kPhoneAddr); saveBonds(); }
      std::printf("[DasSim] BLE: paired with %s\n", kPhoneName);
    } else {
      g_conn.encrypted = g_conn.bonded = false;
      std::printf("[DasSim] BLE: pairing cancelled %s\n", who);
    }
    std::fflush(stdout);
    if (auto* cb = g_server.callbacks()) cb->onAuthenticationComplete(g_conn);
  });
}
}  // namespace

bool NimBLEDevice::injectConfirmPasskey(const NimBLEConnInfo& info, bool accept) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (info.handle != kHandle || !g_pairing || g_watchAnswer != -1) return false;
  g_watchAnswer = accept ? 1 : 0;
  if (accept && g_phoneAnswer == -1)
    std::printf("[DasSim] BLE: watch said yes; waiting for Pair on the iPhone card (Return)\n");
  finishPairingIfDecided();
  return true;
}

namespace dassim {
// The phone's Pair / Cancel buttons.
void blePhoneAnswer(bool accept) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!g_pairing || g_phoneAnswer != -1) return;
  g_phoneAnswer = accept ? 1 : 0;
  if (accept && g_watchAnswer == -1)
    std::printf("[DasSim] BLE: iPhone said Pair; waiting for the watch\n");
  std::fflush(stdout);
  finishPairingIfDecided();
}
}  // namespace dassim
int NimBLEDevice::getNumBonds() { std::lock_guard<std::recursive_mutex> l(g_lock); return (int)g_bonds.size(); }
NimBLEAddress NimBLEDevice::getBondedAddress(int i) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  return i >= 0 && i < (int)g_bonds.size() ? NimBLEAddress(g_bonds[i]) : NimBLEAddress();
}
bool NimBLEDevice::isBonded(const NimBLEAddress& a) { std::lock_guard<std::recursive_mutex> l(g_lock); return bonded(a.toString()); }
bool NimBLEDevice::deleteBond(const NimBLEAddress& a) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  auto it = std::find(g_bonds.begin(), g_bonds.end(), a.toString());
  if (it == g_bonds.end()) return false;
  g_bonds.erase(it);
  saveBonds();
  return true;
}
bool NimBLEDevice::deleteAllBonds() { std::lock_guard<std::recursive_mutex> l(g_lock); g_bonds.clear(); saveBonds(); return true; }
NimBLEAddress NimBLEDevice::getAddress() { return NimBLEAddress("02:da:55:51:4d:03"); }
int ble_store_clear(void) { NimBLEDevice::deleteAllBonds(); return 0; }

// ---------------------------------------------------------------- fake Apple Media Service
// A pretend player on the fake iPhone, speaking AMS the way iOS does: the
// watch subscribes per entity by writing [entity, attr, attr...] to Entity
// Update, gets the current values pushed straight away, then a notification
// [entity, attr, flags, value...] whenever one changes. Values longer than a
// packet are cut (flag 1) and read in full through Entity Attribute.
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace {
const char* kAmsService = "89D3502B-0F36-433A-8EF4-C502AD55F8DC";
const char* kAmsRemote = "9B3C81D8-57B1-4A8A-B8DF-0E56F7CA51C2";
const char* kAmsUpdate = "2F7CABCE-808D-411F-9A0C-BB92BA96C102";
const char* kAmsAttr = "C6B2F38C-23AB-46D8-A6AB-A3A870BBD5D7";
constexpr size_t kMaxValue = 185 - 3 - 3;  // MTU minus ATT header minus AMS header

struct Song { const char* title; const char* artist; const char* album; double duration; };
const Song kSongs[] = {
    {"Midnight City", "M83", "Hurry Up, We\xE2\x80\x99re Dreaming", 244},
    {"Bohemian Rhapsody (Remastered 2011) - Live at Wembley Stadium, July 1986", "Queen", "Live at Wembley", 354},
    {"Strobe", "deadmau5", "For Lack of a Better Name", 637},
};

NimBLERemoteService g_ams;
NimBLERemoteCharacteristic g_remote(kAmsRemote), g_update(kAmsUpdate), g_attr(kAmsAttr);
std::vector<uint8_t> g_subs[3];  // attributes the watch asked for, per entity
uint8_t g_attrSel[2] = {0, 0};   // what Entity Attribute reads next
int g_song = 0;
bool g_playing = true;
bool g_empty = std::getenv("DASSIM_AMS_EMPTY") != nullptr;
double g_elapsed = 83;  // at g_since
std::chrono::steady_clock::time_point g_since = std::chrono::steady_clock::now();
int g_volume = 6;  // of 16 steps, like the iPhone

double nowElapsed() {
  double e = g_elapsed;
  if (g_playing) e += std::chrono::duration<double>(std::chrono::steady_clock::now() - g_since).count();
  return std::min(e, kSongs[g_song].duration);
}

std::string amsValue(uint8_t entity, uint8_t attr) {
  char b[64];
  if (entity == 0) {  // Player
    if (attr == 0) return g_empty ? "" : "Spotify";
    if (attr == 1) {
      if (g_empty) return "";
      snprintf(b, sizeof(b), "%d,%.1f,%.3f", g_playing ? 1 : 0, g_playing ? 1.0 : 0.0, nowElapsed());
      return b;
    }
    if (attr == 2) { snprintf(b, sizeof(b), "%.4f", g_volume / 16.0); return b; }
  } else if (entity == 2 && !g_empty) {  // Track
    const Song& s = kSongs[g_song];
    if (attr == 0) return s.artist;
    if (attr == 1) return s.album;
    if (attr == 2) return s.title;
    if (attr == 3) { snprintf(b, sizeof(b), "%.3f", s.duration); return b; }
  }
  return "";
}

bool amsReady() { return g_conn.handle == kHandle && g_conn.encrypted; }

// Push these attributes (if subscribed) to the watch, on the "NimBLE task".
void amsNotify(uint8_t entity, std::vector<uint8_t> attrs) {
  if (!amsReady() || !g_update.cb_) return;
  std::vector<std::vector<uint8_t>> packets;
  for (uint8_t a : attrs) {
    if (std::find(g_subs[entity].begin(), g_subs[entity].end(), a) == g_subs[entity].end()) continue;
    std::string v = amsValue(entity, a);
    uint8_t flags = 0;
    if (v.size() > kMaxValue) { v.resize(kMaxValue); flags = 1; }
    std::vector<uint8_t> p = {entity, a, flags};
    p.insert(p.end(), v.begin(), v.end());
    packets.push_back(p);
  }
  if (packets.empty()) return;
  onBleTask([packets] {
    for (auto p : packets)
      if (g_update.cb_) g_update.cb_(&g_update, p.data(), p.size(), true);
  });
}

// A remote command: from the watch over AMS, or (fromPhone) a tap on the
// phone itself, i.e. a button in the sidebar card.
void amsCommand(uint8_t cmd, bool fromPhone = false) {
  const char* names[] = {"Play", "Pause", "Play/Pause", "Next", "Previous", "Volume up", "Volume down"};
  std::printf("[DasSim] %s: %s\n", fromPhone ? "iPhone" : "AMS", cmd < 7 ? names[cmd] : "?");
  std::fflush(stdout);
  if (g_empty && cmd <= 2) {  // resume: the last app starts playing
    g_empty = false;
    g_playing = true;
    g_since = std::chrono::steady_clock::now();
    amsNotify(0, {0, 1});
    amsNotify(2, {0, 1, 2, 3});
    return;
  }
  auto setPlaying = [](bool on) {
    g_elapsed = nowElapsed();
    g_since = std::chrono::steady_clock::now();
    g_playing = on;
    amsNotify(0, {1});
  };
  auto change = [](int song) {
    g_song = (song + 3) % 3;
    g_elapsed = 0;
    g_since = std::chrono::steady_clock::now();
    amsNotify(2, {0, 1, 2, 3});
    amsNotify(0, {1});
  };
  switch (cmd) {
    case 0: setPlaying(true); break;
    case 1: setPlaying(false); break;
    case 2: setPlaying(!g_playing); break;
    case 3: change(g_song + 1); break;
    case 4: if (nowElapsed() > 3) change(g_song); else change(g_song - 1); break;
    case 5: g_volume = std::min(16, g_volume + 1); amsNotify(0, {2}); break;
    case 6: g_volume = std::max(0, g_volume - 1); amsNotify(0, {2}); break;
  }
}
}  // namespace

NimBLERemoteService* NimBLEClient::getService(const NimBLEUUID& uuid) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!amsReady() || !(uuid == NimBLEUUID(kAmsService))) return nullptr;
  for (auto& s : g_subs) s.clear();
  g_update.cb_ = nullptr;
  return &g_ams;
}

NimBLERemoteCharacteristic* NimBLERemoteService::getCharacteristic(const NimBLEUUID& uuid) {
  if (uuid == NimBLEUUID(kAmsRemote)) return &g_remote;
  if (uuid == NimBLEUUID(kAmsUpdate)) return &g_update;
  if (uuid == NimBLEUUID(kAmsAttr)) return &g_attr;
  return nullptr;
}

bool NimBLERemoteCharacteristic::subscribe(bool, const notify_callback cb, bool) const {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!amsReady()) return false;
  cb_ = cb;
  return true;
}
bool NimBLERemoteCharacteristic::unsubscribe(bool) const { cb_ = nullptr; return true; }

bool NimBLERemoteCharacteristic::writeValue(const uint8_t* data, size_t len, bool) const {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!amsReady() || len < 1) return false;
  std::this_thread::sleep_for(std::chrono::milliseconds(15));  // a round trip over the air
  if (uuid_ == kAmsRemote) {
    amsCommand(data[0]);
  } else if (uuid_ == kAmsUpdate) {
    if (data[0] > 2) return false;
    g_subs[data[0]].assign(data + 1, data + len);
    amsNotify(data[0], g_subs[data[0]]);
  } else if (uuid_ == kAmsAttr && len >= 2) {
    g_attrSel[0] = data[0];
    g_attrSel[1] = data[1];
  }
  return true;
}

NimBLEAttValue NimBLERemoteCharacteristic::readValue(time_t*) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!amsReady() || uuid_ != kAmsAttr) return NimBLEAttValue();
  return NimBLEAttValue(amsValue(g_attrSel[0], g_attrSel[1]));
}

// ---------------------------------------------------------------- the sidebar card
namespace dassim {
// Media buttons on the phone's card (AMS command numbers: 2 play/pause,
// 3 next, 4 previous, 5 volume up, 6 volume down).
void blePhoneMedia(int cmd) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (!amsReady() || cmd < 0 || cmd > 6) return;
  amsCommand((uint8_t)cmd, true);
}

// What the card shows. Called every frame by the window, so never wait for
// the BLE lock: if a callback holds it, show what we had last time.
void blePhoneCard(ui::PhoneCard* out) {
  static ui::PhoneCard last;
  std::unique_lock<std::recursive_mutex> l(g_lock, std::try_to_lock);
  if (!l.owns_lock()) { *out = last; return; }
  ui::PhoneCard p;
  if (g_conn.handle == kHandle) {
    p.mode = g_pairing ? ui::PhoneCard::Pairing : g_conn.encrypted ? ui::PhoneCard::Connected
                                                                   : ui::PhoneCard::Connecting;
    p.phoneAccepted = g_phoneAnswer == 1;
    p.code = g_code;
    p.watchName = g_adv.name().empty() ? g_name : g_adv.name();
    p.hasSong = !g_empty;
    p.playing = !g_empty && g_playing;
    if (!g_empty) {
      p.title = kSongs[g_song].title;
      p.artist = kSongs[g_song].artist;
      p.elapsed = (int)nowElapsed();
      p.duration = (int)kSongs[g_song].duration;
    }
    p.volume = g_volume;
    p.songs = (int)(sizeof(kSongs) / sizeof(kSongs[0]));
  }
  last = p;
  *out = p;
}
}  // namespace dassim
