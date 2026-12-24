// Wi-Fi for the Mac (DasSim).
//
// There's no radio to drive, so DasSim pretends: joins take ~1 s and succeed
// (the Mac's own network does the real work), scans list a few made-up
// networks, and the hotspot is "on" while the firmware's web server is
// reachable from your browser. Test the failure paths with:
//   password "wrong"         -> WIFI_REASON_AUTH_FAIL (wrong password)
//   SSID "missing"           -> WIFI_REASON_NO_AP_FOUND
//   W key in the sim window  -> Wi-Fi drops / comes back
#pragma once
#include <cstdint>
#include <functional>
#include "IPAddress.h"
#include "WString.h"
#include "WiFiClient.h"

typedef enum { WIFI_MODE_NULL = 0, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA, WIFI_MODE_MAX } wifi_mode_t;
#define WIFI_OFF WIFI_MODE_NULL
#define WIFI_STA WIFI_MODE_STA
#define WIFI_AP WIFI_MODE_AP
#define WIFI_AP_STA WIFI_MODE_APSTA

typedef enum {
  WL_NO_SHIELD = 255, WL_STOPPED = 254, WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL = 1, WL_SCAN_COMPLETED = 2,
  WL_CONNECTED = 3, WL_CONNECT_FAILED = 4, WL_CONNECTION_LOST = 5, WL_DISCONNECTED = 6
} wl_status_t;

#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)

typedef enum {
  WIFI_AUTH_OPEN = 0, WIFI_AUTH_WEP, WIFI_AUTH_WPA_PSK, WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA_WPA2_PSK,
  WIFI_AUTH_ENTERPRISE, WIFI_AUTH_WPA2_ENTERPRISE = WIFI_AUTH_ENTERPRISE, WIFI_AUTH_WPA3_PSK, WIFI_AUTH_WPA2_WPA3_PSK,
  WIFI_AUTH_MAX
} wifi_auth_mode_t;

typedef enum {
  WIFI_REASON_UNSPECIFIED = 1, WIFI_REASON_AUTH_EXPIRE = 2, WIFI_REASON_AUTH_LEAVE = 3, WIFI_REASON_ASSOC_LEAVE = 8,
  WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT = 15, WIFI_REASON_BEACON_TIMEOUT = 200, WIFI_REASON_NO_AP_FOUND = 201,
  WIFI_REASON_AUTH_FAIL = 202, WIFI_REASON_ASSOC_FAIL = 203, WIFI_REASON_HANDSHAKE_TIMEOUT = 204,
  WIFI_REASON_CONNECTION_FAIL = 205, WIFI_REASON_AP_TSF_RESET = 206, WIFI_REASON_ROAMING = 207,
  WIFI_REASON_ASSOC_COMEBACK_TIME_TOO_LONG = 208, WIFI_REASON_SA_QUERY_TIMEOUT = 209,
  WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY = 210, WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD = 211,
  WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD = 212
} wifi_err_reason_t;

typedef enum {
  ARDUINO_EVENT_NONE = 0, ARDUINO_EVENT_WIFI_READY, ARDUINO_EVENT_WIFI_SCAN_DONE, ARDUINO_EVENT_WIFI_STA_START,
  ARDUINO_EVENT_WIFI_STA_STOP, ARDUINO_EVENT_WIFI_STA_CONNECTED, ARDUINO_EVENT_WIFI_STA_DISCONNECTED,
  ARDUINO_EVENT_WIFI_STA_AUTHMODE_CHANGE, ARDUINO_EVENT_WIFI_STA_GOT_IP, ARDUINO_EVENT_WIFI_STA_GOT_IP6,
  ARDUINO_EVENT_WIFI_STA_LOST_IP, ARDUINO_EVENT_WIFI_AP_START, ARDUINO_EVENT_WIFI_AP_STOP,
  ARDUINO_EVENT_WIFI_AP_STACONNECTED, ARDUINO_EVENT_WIFI_AP_STADISCONNECTED, ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED,
  ARDUINO_EVENT_MAX
} arduino_event_id_t;
typedef arduino_event_id_t WiFiEvent_t;

typedef struct { uint8_t ssid[33]; uint8_t ssid_len; uint8_t bssid[6]; uint8_t reason; int8_t rssi; } wifi_event_sta_disconnected_t;
typedef struct { uint8_t ssid[33]; uint8_t ssid_len; uint8_t bssid[6]; uint8_t channel; uint8_t authmode; } wifi_event_sta_connected_t;
typedef union {
  wifi_event_sta_connected_t wifi_sta_connected;
  wifi_event_sta_disconnected_t wifi_sta_disconnected;
} arduino_event_info_t;
typedef arduino_event_info_t WiFiEventInfo_t;
typedef struct { arduino_event_id_t event_id; arduino_event_info_t event_info; } arduino_event_t;

typedef void (*WiFiEventCb)(arduino_event_id_t event);
typedef std::function<void(arduino_event_id_t event, arduino_event_info_t info)> WiFiEventFuncCb;
typedef void (*WiFiEventSysCb)(arduino_event_t* event);
typedef size_t wifi_event_id_t;

typedef enum { WIFI_PS_NONE, WIFI_PS_MIN_MODEM, WIFI_PS_MAX_MODEM } wifi_ps_type_t;
typedef enum { WIFI_POWER_19_5dBm = 78, WIFI_POWER_8_5dBm = 34, WIFI_POWER_2dBm = 8 } wifi_power_t;

class WiFiClass {
 public:
  // mode / power
  bool mode(wifi_mode_t m);
  wifi_mode_t getMode();
  bool enableSTA(bool on) { return mode((wifi_mode_t)(on ? (getMode() | WIFI_STA) : (getMode() & ~WIFI_STA))); }
  bool enableAP(bool on) { return mode((wifi_mode_t)(on ? (getMode() | WIFI_AP) : (getMode() & ~WIFI_AP))); }
  bool setSleep(bool) { return true; }
  bool setSleep(wifi_ps_type_t) { return true; }
  bool setTxPower(wifi_power_t) { return true; }
  void persistent(bool) {}
  bool setAutoReconnect(bool on) { autoReconnect_ = on; return true; }
  bool getAutoReconnect() { return autoReconnect_; }
  bool setHostname(const char* name) { hostname_ = name ? name : ""; return true; }
  const char* getHostname() { return hostname_.c_str(); }

  // station
  wl_status_t begin(const char* ssid, const char* pass = nullptr, int32_t channel = 0, const uint8_t* bssid = nullptr,
                    bool connect = true);
  wl_status_t begin(const String& ssid, const String& pass = String()) { return begin(ssid.c_str(), pass.c_str()); }
  wl_status_t begin();
  bool disconnect(bool wifioff = false, bool eraseap = false);
  bool reconnect();
  wl_status_t status();
  // Short name for a disconnect reason, as the ESP32 core gives it ("AUTH_FAIL").
  const char* disconnectReasonName(wifi_err_reason_t reason);
  bool isConnected() { return status() == WL_CONNECTED; }
  String SSID();
  int8_t RSSI();
  String BSSIDstr() { return "02:DA:55:00:00:01"; }
  uint8_t channel() { return 6; }
  IPAddress localIP();
  IPAddress gatewayIP();
  IPAddress subnetMask() { return IPAddress(255, 255, 255, 0); }
  IPAddress dnsIP(uint8_t = 0) { return gatewayIP(); }
  String macAddress();
  uint8_t* macAddress(uint8_t* mac);
  bool config(IPAddress, IPAddress, IPAddress, IPAddress = IPAddress(), IPAddress = IPAddress()) { return true; }
  bool waitForConnectResult(unsigned long timeoutMs = 60000);

  // scan
  int16_t scanNetworks(bool async = false, bool show_hidden = false, bool passive = false, uint32_t max_ms_per_chan = 300,
                       uint8_t channel = 0, const char* ssid = nullptr, const uint8_t* bssid = nullptr);
  int16_t scanComplete();
  void scanDelete();
  String SSID(uint8_t i);
  int32_t RSSI(uint8_t i);
  wifi_auth_mode_t encryptionType(uint8_t i);
  int32_t channel(uint8_t) { return 6; }

  // soft AP (the setup hotspot)
  bool softAP(const char* ssid, const char* pass = nullptr, int channel = 1, int hidden = 0, int max_conn = 4,
              bool ftm = false);
  bool softAP(const String& ssid, const String& pass = String()) { return softAP(ssid.c_str(), pass.c_str()); }
  bool softAPConfig(IPAddress local, IPAddress gateway, IPAddress subnet, IPAddress dhcp_start = IPAddress());
  bool softAPdisconnect(bool wifioff = false);
  uint8_t softAPgetStationNum();
  IPAddress softAPIP() { return apIp_; }
  String softAPSSID() { return apSsid_; }
  String softAPmacAddress() { return "02:DA:55:51:4D:02"; }

  // events (fired from a background thread, like the ESP32 event task)
  wifi_event_id_t onEvent(WiFiEventCb cb, arduino_event_id_t event = ARDUINO_EVENT_MAX);
  wifi_event_id_t onEvent(WiFiEventFuncCb cb, arduino_event_id_t event = ARDUINO_EVENT_MAX);
  wifi_event_id_t onEvent(WiFiEventSysCb cb, arduino_event_id_t event = ARDUINO_EVENT_MAX);
  void removeEvent(wifi_event_id_t id);

  // DasSim: called by the sim's ticker thread.
  void dassimTick();

 private:
  bool autoReconnect_ = true;
  std::string hostname_ = "dasorb";
  std::string apSsid_;
  IPAddress apIp_ = IPAddress(192, 168, 4, 1);
};
extern WiFiClass WiFi;
