// ESP-IDF networking for DasSim: Wi-Fi, netif, events and the HTTP server.
// The Mac gives firmware no Wi-Fi radio to drive, so these accept their
// settings and report "no network": WifiManager stays scanning, the config
// access point is announced but nothing is served (httpd_start fails).
#include <cstdio>
#include <cstring>

#include <Preferences.h>
#include "esp_wifi.h"
#include "esp_http_server.h"
#include "wifi_manager.h"
#include "ssid_manager.h"

ESP_EVENT_DEFINE_BASE(WIFI_EVENT);
ESP_EVENT_DEFINE_BASE(IP_EVENT);

struct dassim_netif { esp_netif_ip_info_t ip{}; };

extern "C" esp_err_t esp_event_loop_create_default(void) { return ESP_OK; }
extern "C" esp_err_t esp_event_loop_delete_default(void) { return ESP_OK; }
extern "C" esp_err_t esp_event_handler_register(esp_event_base_t, int32_t, esp_event_handler_t, void*) { return ESP_OK; }
extern "C" esp_err_t esp_event_handler_unregister(esp_event_base_t, int32_t, esp_event_handler_t) { return ESP_OK; }
extern "C" esp_err_t esp_event_handler_instance_register(esp_event_base_t, int32_t, esp_event_handler_t, void*,
                                                         esp_event_handler_instance_t* inst) {
  if (inst) *inst = nullptr;
  return ESP_OK;
}
extern "C" esp_err_t esp_event_handler_instance_unregister(esp_event_base_t, int32_t, esp_event_handler_instance_t) { return ESP_OK; }

extern "C" esp_err_t esp_netif_init(void) { return ESP_OK; }
extern "C" esp_netif_t* esp_netif_create_default_wifi_ap(void) { return new dassim_netif; }
extern "C" esp_netif_t* esp_netif_create_default_wifi_sta(void) { return new dassim_netif; }
extern "C" void esp_netif_destroy_default_wifi(void* n) { delete static_cast<dassim_netif*>(n); }
extern "C" void esp_netif_destroy(esp_netif_t* n) { delete n; }
extern "C" esp_err_t esp_netif_set_ip_info(esp_netif_t* n, const esp_netif_ip_info_t* i) { if (n && i) n->ip = *i; return ESP_OK; }
extern "C" esp_err_t esp_netif_get_ip_info(esp_netif_t* n, esp_netif_ip_info_t* i) { if (n && i) *i = n->ip; return ESP_OK; }
extern "C" esp_err_t esp_netif_dhcps_start(esp_netif_t*) { return ESP_OK; }
extern "C" esp_err_t esp_netif_dhcps_stop(esp_netif_t*) { return ESP_OK; }
extern "C" esp_err_t esp_netif_set_hostname(esp_netif_t*, const char*) { return ESP_OK; }

static wifi_mode_t g_mode = WIFI_MODE_NULL;
static wifi_config_t g_cfg[2];
extern "C" esp_err_t esp_wifi_init(const wifi_init_config_t*) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_deinit(void) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_set_mode(wifi_mode_t m) { g_mode = m; return ESP_OK; }
extern "C" esp_err_t esp_wifi_get_mode(wifi_mode_t* m) { if (m) *m = g_mode; return ESP_OK; }
extern "C" esp_err_t esp_wifi_set_config(wifi_interface_t i, wifi_config_t* c) { if (c) g_cfg[i & 1] = *c; return ESP_OK; }
extern "C" esp_err_t esp_wifi_get_config(wifi_interface_t i, wifi_config_t* c) { if (c) *c = g_cfg[i & 1]; return ESP_OK; }
extern "C" esp_err_t esp_wifi_set_ps(wifi_ps_type_t) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_set_storage(wifi_storage_t) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_start(void) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_stop(void) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_connect(void) { return ESP_OK; }
extern "C" esp_err_t esp_wifi_disconnect(void) { return ESP_OK; }

// ---- HTTP server: not available yet ------------------------------------------------
extern "C" esp_err_t httpd_start(httpd_handle_t* h, const httpd_config_t*) {
  std::printf("[DasSim] esp_http_server isn't simulated yet; the firmware's web page won't be served\n");
  if (h) *h = nullptr;
  return ESP_FAIL;
}
extern "C" esp_err_t httpd_stop(httpd_handle_t) { return ESP_OK; }
extern "C" esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t*) { return ESP_ERR_INVALID_STATE; }
extern "C" bool httpd_uri_match_wildcard(const char* ref, const char* uri, size_t upto) {
  size_t n = std::strlen(ref);
  if (n && ref[n - 1] == '*') return std::strncmp(ref, uri, n - 1) == 0;
  return std::strlen(ref) == upto && std::strncmp(ref, uri, upto) == 0;
}
extern "C" esp_err_t httpd_resp_send(httpd_req_t*, const char*, ssize_t) { return ESP_FAIL; }
extern "C" esp_err_t httpd_resp_sendstr(httpd_req_t*, const char*) { return ESP_FAIL; }
extern "C" esp_err_t httpd_resp_send_chunk(httpd_req_t*, const char*, ssize_t) { return ESP_FAIL; }
extern "C" esp_err_t httpd_resp_send_err(httpd_req_t*, httpd_err_code_t, const char*) { return ESP_FAIL; }
extern "C" esp_err_t httpd_resp_set_type(httpd_req_t*, const char*) { return ESP_OK; }
extern "C" esp_err_t httpd_resp_set_status(httpd_req_t*, const char*) { return ESP_OK; }
extern "C" esp_err_t httpd_resp_set_hdr(httpd_req_t*, const char*, const char*) { return ESP_OK; }
extern "C" int httpd_req_recv(httpd_req_t*, char*, size_t) { return -1; }
extern "C" size_t httpd_req_get_url_query_len(httpd_req_t*) { return 0; }
extern "C" esp_err_t httpd_req_get_url_query_str(httpd_req_t*, char*, size_t) { return ESP_ERR_NOT_FOUND; }
extern "C" esp_err_t httpd_query_key_value(const char* q, const char* key, char* val, size_t len) {
  if (!q || !key || !val || !len) return ESP_ERR_INVALID_ARG;
  size_t kn = std::strlen(key);
  for (const char* p = q; *p;) {
    const char* amp = std::strchr(p, '&');
    size_t seg = amp ? (size_t)(amp - p) : std::strlen(p);
    if (seg > kn && std::strncmp(p, key, kn) == 0 && p[kn] == '=') {
      size_t vn = std::min(seg - kn - 1, len - 1);
      std::memcpy(val, p + kn + 1, vn);
      val[vn] = 0;
      return ESP_OK;
    }
    p += seg + (amp ? 1 : 0);
    if (!amp) break;
  }
  return ESP_ERR_NOT_FOUND;
}

// ---- 78/esp-wifi-connect -------------------------------------------------------------
bool WifiManager::Initialize(const WifiManagerConfig& config) { config_ = config; return true; }
void WifiManager::StartStation() {
  std::printf("[DasSim] Wi-Fi station started (no radio on the Mac: stays offline)\n");
  emit(WifiEvent::Scanning);
}
void WifiManager::StopStation() {}
void WifiManager::StartConfigAp() { config_mode_ = true; emit(WifiEvent::ConfigModeEnter); }
void WifiManager::StopConfigAp() {
  if (!config_mode_) return;
  config_mode_ = false;
  emit(WifiEvent::ConfigModeExit);
}

// SsidManager keeps its list in NVS namespace "wifi" (ssid, ssid1.., password..).
const std::vector<SsidItem>& SsidManager::GetSsidList() {
  list_.clear();
  Preferences p;
  if (p.begin("wifi", true)) {
    for (int i = 0; i < 10; i++) {
      std::string k = i ? "ssid" + std::to_string(i) : "ssid";
      std::string pk = i ? "password" + std::to_string(i) : "password";
      if (!p.isKey(k.c_str())) continue;
      list_.push_back({p.getString(k.c_str()).c_str(), p.getString(pk.c_str()).c_str()});
    }
    p.end();
  }
  return list_;
}
void SsidManager::AddSsid(const std::string& ssid, const std::string& password) {
  Preferences p;
  if (!p.begin("wifi", false)) return;
  p.putString("ssid", ssid.c_str());
  p.putString("password", password.c_str());
  p.end();
}
void SsidManager::RemoveSsid(int) { Clear(); }
void SsidManager::SetDefaultSsid(int) {}
void SsidManager::Clear() {
  Preferences p;
  if (p.begin("wifi", false)) { p.clear(); p.end(); }
}
