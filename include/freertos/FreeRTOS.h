// FreeRTOS for the Mac (DasSim): tasks are pthreads, ticks are milliseconds.
// Plain C compatible, so ESP-IDF C drivers can include it too.
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
typedef void* TaskHandle_t;
typedef void (*TaskFunction_t)(void*);
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portMAX_DELAY 0xffffffffUL
#define portTICK_PERIOD_MS 1
#define portTICK_RATE_MS 1
#define configTICK_RATE_HZ 1000
#define configMAX_PRIORITIES 25
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTICKS_TO_MS(t) ((uint32_t)(t))
#define tskNO_AFFINITY 0x7fffffff
#define tskIDLE_PRIORITY 0
#define CONFIG_ARDUINO_RUNNING_CORE 1
#define ARDUINO_RUNNING_CORE 1
#define portYIELD_FROM_ISR(...) ((void)0)
#define portNUM_PROCESSORS 2
#define configNUMBER_OF_CORES 2

// Spinlocks become a recursive mutex shared by every portMUX (simple + safe).
typedef struct { int unused; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
void dassim_critical_enter(void);
void dassim_critical_exit(void);
#define portENTER_CRITICAL(mux) dassim_critical_enter()
#define portEXIT_CRITICAL(mux) dassim_critical_exit()
#define portENTER_CRITICAL_ISR(mux) dassim_critical_enter()
#define portEXIT_CRITICAL_ISR(mux) dassim_critical_exit()
#define taskENTER_CRITICAL(mux) dassim_critical_enter()
#define taskEXIT_CRITICAL(mux) dassim_critical_exit()
BaseType_t xPortGetCoreID(void);
#define xPortInIsrContext() 0

// Semaphores / mutexes (enough for the common xSemaphoreTake/Give pattern).
typedef void* SemaphoreHandle_t;
typedef struct { void* unused[4]; } StaticSemaphore_t;
SemaphoreHandle_t xSemaphoreCreateMutex(void);
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max, UBaseType_t initial);
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
#define xSemaphoreCreateBinaryStatic(buf) xSemaphoreCreateBinary()
#define xSemaphoreCreateMutexStatic(buf) xSemaphoreCreateMutex()
#define xSemaphoreTakeRecursive xSemaphoreTake
#define xSemaphoreGiveRecursive xSemaphoreGive
#define xSemaphoreGiveFromISR(s, woken) xSemaphoreGive(s)
#define xSemaphoreTakeFromISR(s, woken) xSemaphoreTake(s, 0)
void vSemaphoreDelete(SemaphoreHandle_t s);

#ifdef __cplusplus
}
#endif
