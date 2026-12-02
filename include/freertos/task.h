#pragma once
#include "FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                   UBaseType_t prio, TaskHandle_t* handle, BaseType_t core);
static inline BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                     UBaseType_t prio, TaskHandle_t* handle) {
  return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, handle, tskNO_AFFINITY);
}
// vTaskDelete(nullptr) ends the calling task (pthread_exit), like on the watch.
void vTaskDelete(TaskHandle_t task);
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t* previous, TickType_t increment);
#define xTaskDelayUntil(prev, inc) (vTaskDelayUntil((prev), (inc)), pdTRUE)
TickType_t xTaskGetTickCount(void);
#define xTaskGetTickCountFromISR xTaskGetTickCount
TaskHandle_t xTaskGetCurrentTaskHandle(void);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
static inline void taskYIELD(void) {}
void vTaskSuspend(TaskHandle_t task);
void vTaskResume(TaskHandle_t task);

// Direct-to-task notifications (a counting semaphore per task).
BaseType_t xTaskNotifyGive(TaskHandle_t task);
#define vTaskNotifyGiveFromISR(task, woken) ((void)xTaskNotifyGive(task))
uint32_t ulTaskNotifyTake(BaseType_t clearOnExit, TickType_t wait);
typedef enum { eNoAction = 0, eSetBits, eIncrement, eSetValueWithOverwrite, eSetValueWithoutOverwrite } eNotifyAction;
BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action);
#define xTaskNotifyFromISR(task, value, action, woken) xTaskNotify(task, value, action)
BaseType_t xTaskNotifyWait(uint32_t clearOnEntry, uint32_t clearOnExit, uint32_t* value, TickType_t wait);

#ifdef __cplusplus
}
#endif
