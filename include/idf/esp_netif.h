// esp_netif for DasSim: interfaces exist but carry nothing (offline).
#pragma once
#include "esp_err.h"
#include "lwip/ip_addr.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct dassim_netif esp_netif_t;
typedef struct { esp_ip4_addr_t ip; esp_ip4_addr_t netmask; esp_ip4_addr_t gw; } esp_netif_ip_info_t;
esp_err_t esp_netif_init(void);
esp_netif_t* esp_netif_create_default_wifi_ap(void);
esp_netif_t* esp_netif_create_default_wifi_sta(void);
void esp_netif_destroy_default_wifi(void* netif);
void esp_netif_destroy(esp_netif_t* netif);
esp_err_t esp_netif_set_ip_info(esp_netif_t* netif, const esp_netif_ip_info_t* info);
esp_err_t esp_netif_get_ip_info(esp_netif_t* netif, esp_netif_ip_info_t* info);
esp_err_t esp_netif_dhcps_start(esp_netif_t* netif);
esp_err_t esp_netif_dhcps_stop(esp_netif_t* netif);
esp_err_t esp_netif_set_hostname(esp_netif_t* netif, const char* name);
#ifdef __cplusplus
}
#endif
