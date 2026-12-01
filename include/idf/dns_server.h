// DnsServer from 78/esp-wifi-connect (captive portal DNS). DasSim: no-op.
#pragma once
#include "lwip/ip_addr.h"
#ifdef __cplusplus
class DnsServer {
 public:
  void Start(esp_ip4_addr_t gateway) { (void)gateway; }
  void Stop() {}
};
#endif
