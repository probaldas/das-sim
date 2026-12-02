// WifiManager from 78/esp-wifi-connect for DasSim. The Mac has no Wi-Fi
// radio for firmware to drive, so the watch stays offline: station mode
// reports Scanning, config mode reports an AP name and URL but serves nothing.
#pragma once
#ifdef __cplusplus
#include <functional>
#include <string>
enum class WifiEvent { Scanning, Connecting, Connected, Disconnected, ConfigModeEnter, ConfigModeExit };
struct WifiManagerConfig {
  std::string ssid_prefix = "ESP32";
  std::string language = "en-US";
  int station_scan_min_interval_seconds = 10;
  int station_scan_max_interval_seconds = 300;
};
class WifiManager {
 public:
  static WifiManager& GetInstance() { static WifiManager m; return m; }
  bool Initialize(const WifiManagerConfig& config);
  void SetEventCallback(std::function<void(WifiEvent, const std::string&)> cb) { cb_ = std::move(cb); }
  void StartStation();
  void StopStation();
  void StartConfigAp();
  void StopConfigAp();
  bool IsConnected() const { return false; }
  bool IsConfigMode() const { return config_mode_; }
  std::string GetSsid() const { return ""; }
  std::string GetIpAddress() const { return ""; }
  std::string GetApSsid() const { return config_.ssid_prefix + "-SIM"; }
  std::string GetApWebUrl() const { return "http://192.168.4.1"; }
  int GetRssi() const { return 0; }
 private:
  void emit(WifiEvent e, const std::string& d = "") { if (cb_) cb_(e, d); }
  WifiManagerConfig config_;
  std::function<void(WifiEvent, const std::string&)> cb_;
  bool config_mode_ = false;
};
#endif
