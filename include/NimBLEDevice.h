// NimBLE-Arduino for the Mac (DasSim): a pretend Bluetooth stack.
//
// Nothing goes over the air. Instead, a fake iPhone lives in the simulator so
// pairing screens can be tested: press I in the sim window and "DasSim iPhone"
// connects. If it isn't bonded yet, your firmware gets onConfirmPassKey() with
// a 6-digit code; confirm it and the phone is bonded (bonds are saved in
// <data dir>/ble_bonds.txt). Press I again to disconnect it.
//
// Once paired and connected, the fake iPhone also runs Apple Media Service
// (AMS) with a pretend player ("Spotify", 3 songs) that obeys play/pause,
// skip and volume commands. Start the sim with DASSIM_AMS_EMPTY=1 for an
// iPhone with nothing playing.
#pragma once
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <vector>
#include "WString.h"

#define BLE_HS_ADV_F_DISC_LTD 0x01
#define BLE_HS_ADV_F_DISC_GEN 0x02
#define BLE_HS_ADV_F_BREDR_UNSUP 0x04
#define BLE_HS_IO_DISPLAY_ONLY 0x00
#define BLE_HS_IO_DISPLAY_YESNO 0x01
#define BLE_HS_IO_KEYBOARD_ONLY 0x02
#define BLE_HS_IO_NO_INPUT_OUTPUT 0x03
#define BLE_HS_IO_KEYBOARD_DISPLAY 0x04
#define BLE_HS_CONN_HANDLE_NONE 0xFFFF
#define BLE_ADDR_PUBLIC 0
#define BLE_ADDR_RANDOM 1

class NimBLEAddress {
 public:
  NimBLEAddress() = default;
  NimBLEAddress(const std::string& s, uint8_t type = BLE_ADDR_PUBLIC) : s_(s), type_(type) {}
  bool operator==(const NimBLEAddress& o) const { return s_ == o.s_; }
  bool operator!=(const NimBLEAddress& o) const { return s_ != o.s_; }
  std::string toString() const { return s_; }
  operator std::string() const { return s_; }
  uint8_t getType() const { return type_; }
  bool isNull() const { return s_.empty(); }
 private:
  std::string s_;
  uint8_t type_ = BLE_ADDR_PUBLIC;
};

class NimBLEUUID {
 public:
  NimBLEUUID() = default;
  NimBLEUUID(uint16_t v) : v_(std::to_string(v)) {}
  NimBLEUUID(uint32_t v) : v_(std::to_string(v)) {}
  NimBLEUUID(const char* s) : v_(s ? s : "") {}
  NimBLEUUID(const std::string& s) : v_(s) {}
  bool operator==(const NimBLEUUID& o) const { return v_ == o.v_; }
  std::string toString() const { return v_; }
 private:
  std::string v_;
};

class NimBLEConnInfo {
 public:
  uint16_t getConnHandle() const { return handle; }
  NimBLEAddress getAddress() const { return address; }
  NimBLEAddress getIdAddress() const { return address; }
  bool isEncrypted() const { return encrypted; }
  bool isBonded() const { return bonded; }
  bool isAuthenticated() const { return encrypted; }
  bool isMaster() const { return false; }
  bool isSlave() const { return true; }
  uint16_t getMTU() const { return 185; }
  uint8_t getSecKeySize() const { return 16; }
  // DasSim fields
  uint16_t handle = BLE_HS_CONN_HANDLE_NONE;
  NimBLEAddress address;
  bool encrypted = false, bonded = false;
};

class NimBLEServer;
class NimBLEServerCallbacks {
 public:
  virtual ~NimBLEServerCallbacks() = default;
  virtual void onConnect(NimBLEServer*, NimBLEConnInfo&) {}
  virtual void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {}
  virtual void onMTUChange(uint16_t, NimBLEConnInfo&) {}
  virtual uint32_t onPassKeyDisplay() { return 123456; }
  virtual void onConfirmPassKey(NimBLEConnInfo&, uint32_t) {}
  virtual void onAuthenticationComplete(NimBLEConnInfo&) {}
  virtual void onIdentity(NimBLEConnInfo&) {}
};

class NimBLEAttValue {
 public:
  NimBLEAttValue() = default;
  NimBLEAttValue(const std::string& v) : v_(v) {}
  const uint8_t* data() const { return reinterpret_cast<const uint8_t*>(v_.data()); }
  size_t length() const { return v_.size(); }
  size_t size() const { return v_.size(); }
  const char* c_str() const { return v_.c_str(); }
  operator std::string() const { return v_; }
 private:
  std::string v_;
};

class NimBLERemoteCharacteristic {
 public:
  typedef std::function<void(NimBLERemoteCharacteristic*, uint8_t*, size_t, bool)> notify_callback;
  explicit NimBLERemoteCharacteristic(const std::string& uuid) : uuid_(uuid) {}
  bool subscribe(bool notifications = true, const notify_callback cb = nullptr, bool response = true) const;
  bool unsubscribe(bool response = true) const;
  bool writeValue(const uint8_t* data, size_t length, bool response = false) const;
  NimBLEAttValue readValue(time_t* timestamp = nullptr);
  NimBLEUUID getUUID() const { return NimBLEUUID(uuid_); }
  // DasSim
  std::string uuid_;
  mutable notify_callback cb_;
};

class NimBLERemoteService {
 public:
  NimBLERemoteCharacteristic* getCharacteristic(const NimBLEUUID& uuid);
};

class NimBLEClient {
 public:
  // The fake iPhone offers Apple Media Service while it's paired and connected.
  NimBLERemoteService* getService(const NimBLEUUID& uuid);
  // Reading the iPhone's GAP Device Name (0x1800/0x2A00) gives its name.
  std::string getValue(const NimBLEUUID& service, const NimBLEUUID& chr);
  bool isConnected();
  bool disconnect(uint8_t = 0x13);
};

class NimBLEAdvertisementData {
 public:
  bool setFlags(uint8_t) { return true; }
  bool setName(const std::string& n, bool = true) { name = n; return true; }
  bool addData(const uint8_t*, size_t) { return true; }
  bool addData(const std::vector<uint8_t>&) { return true; }
  bool setAppearance(uint16_t) { return true; }
  bool setCompleteServices(const NimBLEUUID&) { return true; }
  bool addServiceUUID(const NimBLEUUID&) { return true; }
  bool setManufacturerData(const std::string&) { return true; }
  bool setShortName(const std::string& n) { name = n; return true; }
  void clearData() { name.clear(); }
  std::string name;
};

class NimBLEAdvertising {
 public:
  bool start(uint32_t durationMs = 0, const NimBLEAddress* dir = nullptr);
  bool stop();
  bool isAdvertising() { return on_; }
  bool setAdvertisementData(const NimBLEAdvertisementData&) { return true; }
  bool setScanResponseData(const NimBLEAdvertisementData& d) { if (!d.name.empty()) name_ = d.name; return true; }
  void setMinInterval(uint16_t) {}
  void setMaxInterval(uint16_t) {}
  bool setName(const std::string& n) { name_ = n; return true; }
  const std::string& name() const { return name_; }  // DasSim: for the fake iPhone's card
  bool addServiceUUID(const NimBLEUUID&) { return true; }
  void enableScanResponse(bool) {}
  void setAppearance(uint16_t) {}
 private:
  bool on_ = false;
  std::string name_;
};

class NimBLEServer {
 public:
  void setCallbacks(NimBLEServerCallbacks* cb, bool deleteCallbacks = true) { (void)deleteCallbacks; cb_ = cb; }
  void advertiseOnDisconnect(bool on) { advOnDisconnect_ = on; }
  void start() {}
  bool disconnect(uint16_t handle, uint8_t reason = 0x13);
  bool disconnect(const NimBLEConnInfo& info, uint8_t reason = 0x13) { return disconnect(info.getConnHandle(), reason); }
  NimBLEConnInfo getPeerInfoByHandle(uint16_t handle);
  NimBLEConnInfo getPeerInfo(uint8_t index);
  NimBLEClient* getClient(const NimBLEConnInfo&);
  uint8_t getConnectedCount();
  NimBLEServerCallbacks* callbacks() { return cb_; }
  bool advertisesOnDisconnect() const { return advOnDisconnect_; }
 private:
  NimBLEServerCallbacks* cb_ = nullptr;
  bool advOnDisconnect_ = true;
};

class NimBLEDevice {
 public:
  static bool init(const std::string& deviceName);
  static bool deinit(bool clearAll = false);
  static bool isInitialized();
  static bool setDeviceName(const std::string& name);
  static void setSecurityAuth(bool bonding, bool mitm, bool sc) { (void)bonding; (void)mitm; (void)sc; }
  static void setSecurityIOCap(uint8_t) {}
  static void setPower(int8_t) {}
  static void setMTU(uint16_t) {}
  static NimBLEServer* createServer();
  static NimBLEServer* getServer();
  static NimBLEAdvertising* getAdvertising();
  static bool startAdvertising(uint32_t ms = 0) { return getAdvertising()->start(ms); }
  static bool stopAdvertising() { return getAdvertising()->stop(); }
  static bool startSecurity(uint16_t connHandle, int* rc = nullptr);
  static bool injectConfirmPasskey(const NimBLEConnInfo& info, bool accept);
  static bool injectPassKey(const NimBLEConnInfo&, uint32_t) { return true; }
  static int getNumBonds();
  static NimBLEAddress getBondedAddress(int index);
  static bool isBonded(const NimBLEAddress& address);
  static bool deleteBond(const NimBLEAddress& address);
  static bool deleteAllBonds();
  static NimBLEAddress getAddress();
};
