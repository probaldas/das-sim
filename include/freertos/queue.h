#pragma once
#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

// Fixed-size item queues (copy in, copy out), like FreeRTOS queues.
typedef void* QueueHandle_t;
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize);
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t wait);
#define xQueueSendToBack xQueueSend
#define xQueueSendFromISR(q, item, woken) xQueueSend(q, item, 0)
BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t wait);
BaseType_t xQueueReset(QueueHandle_t q);
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q);
void vQueueDelete(QueueHandle_t q);

#ifdef __cplusplus
}
#endif
