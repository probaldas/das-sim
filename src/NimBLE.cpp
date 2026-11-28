// Pretend BLE stack with one fake iPhone (see NimBLEDevice.h).
#include <NimBLEDevice.h>
#include <host/ble_store.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>

#include "DasSim.h"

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
bool g_awaitingConfirm = false;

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
  g_awaitingConfirm = false;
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
    g_awaitingConfirm = true;
    std::printf("[DasSim] BLE: %s shows pairing code %06u; confirm it on the watch\n", kPhoneName, code);
    std::fflush(stdout);
    onBleTask([code] {
      if (auto* cb = g_server.callbacks()) cb->onConfirmPassKey(g_conn, code);
    });
  }
  return true;
}
bool NimBLEDevice::injectConfirmPasskey(const NimBLEConnInfo& info, bool accept) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  if (info.handle != kHandle || !g_awaitingConfirm) return false;
  g_awaitingConfirm = false;
  // The fake phone always taps "Pair" too.
  onBleTask([accept] {
    if (accept) {
      g_conn.encrypted = g_conn.bonded = true;
      if (!bonded(kPhoneAddr)) { g_bonds.push_back(kPhoneAddr); saveBonds(); }
      std::printf("[DasSim] BLE: paired with %s\n", kPhoneName);
    } else {
      g_conn.encrypted = g_conn.bonded = false;
      std::printf("[DasSim] BLE: pairing rejected\n");
    }
    if (auto* cb = g_server.callbacks()) cb->onAuthenticationComplete(g_conn);
  });
  return true;
}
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
