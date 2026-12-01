#pragma once
#include "FreeRTOS.h"
#if __has_include(<esp_bit_defs.h>)
#include <esp_bit_defs.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef void* EventGroupHandle_t;
typedef uint32_t EventBits_t;
EventGroupHandle_t xEventGroupCreate(void);
void vEventGroupDelete(EventGroupHandle_t g);
EventBits_t xEventGroupSetBits(EventGroupHandle_t g, EventBits_t bits);
EventBits_t xEventGroupClearBits(EventGroupHandle_t g, EventBits_t bits);
EventBits_t xEventGroupGetBits(EventGroupHandle_t g);
EventBits_t xEventGroupWaitBits(EventGroupHandle_t g, EventBits_t bits, BaseType_t clearOnExit,
                                BaseType_t waitForAll, TickType_t wait);

#ifdef __cplusplus
}
#endif
