// SsidManager from 78/esp-wifi-connect, stored in NVS namespace "wifi" (DasSim).
#pragma once
#ifdef __cplusplus
#include <string>
#include <vector>
struct SsidItem { std::string ssid; std::string password; };
class SsidManager {
 public:
  static SsidManager& GetInstance() { static SsidManager m; return m; }
  void AddSsid(const std::string& ssid, const std::string& password);
  void RemoveSsid(int index);
  void SetDefaultSsid(int index);
  void Clear();
  const std::vector<SsidItem>& GetSsidList();
 private:
  std::vector<SsidItem> list_;
};
#endif
