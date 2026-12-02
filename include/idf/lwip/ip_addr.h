#pragma once
#include <stdint.h>
typedef struct { uint32_t addr; } esp_ip4_addr_t;
typedef esp_ip4_addr_t ip4_addr_t;
#define esp_netif_ip4_makeu32(a, b, c, d) (((uint32_t)(a) & 0xff) | (((uint32_t)(b) & 0xff) << 8) | (((uint32_t)(c) & 0xff) << 16) | (((uint32_t)(d) & 0xff) << 24))
#define IP4_ADDR(ipaddr, a, b, c, d) ((ipaddr)->addr = esp_netif_ip4_makeu32(a, b, c, d))
#define ESP_IP4TOADDR(a, b, c, d) esp_netif_ip4_makeu32(a, b, c, d)
#define IPSTR "%d.%d.%d.%d"
#define IP2STR(ipaddr) (int)((ipaddr)->addr & 0xff), (int)(((ipaddr)->addr >> 8) & 0xff), (int)(((ipaddr)->addr >> 16) & 0xff), (int)(((ipaddr)->addr >> 24) & 0xff)
