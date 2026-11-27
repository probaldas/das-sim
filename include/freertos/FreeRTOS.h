// FreeRTOS for the Mac (DasSim): tasks are pthreads, ticks are milliseconds.
#pragma once
#include <cstdint>
#include <mutex>

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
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
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define tskNO_AFFINITY 0x7fffffff
#define CONFIG_ARDUINO_RUNNING_CORE 1
#define ARDUINO_RUNNING_CORE 1

// Spinlocks become a recursive mutex shared by every portMUX (simple + safe).
struct portMUX_TYPE { int unused; };
#define portMUX_INITIALIZER_UNLOCKED {0}
void dassim_critical_enter();
void dassim_critical_exit();
#define portENTER_CRITICAL(mux) dassim_critical_enter()
#define portEXIT_CRITICAL(mux) dassim_critical_exit()
#define portENTER_CRITICAL_ISR(mux) dassim_critical_enter()
#define portEXIT_CRITICAL_ISR(mux) dassim_critical_exit()
#define taskENTER_CRITICAL(mux) dassim_critical_enter()
#define taskEXIT_CRITICAL(mux) dassim_critical_exit()

// Semaphores / mutexes (enough for the common xSemaphoreTake/Give pattern).
typedef void* SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateMutex();
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex();
SemaphoreHandle_t xSemaphoreCreateBinary();
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
#define xSemaphoreTakeRecursive xSemaphoreTake
#define xSemaphoreGiveRecursive xSemaphoreGive
void vSemaphoreDelete(SemaphoreHandle_t s);
