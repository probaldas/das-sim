// ESP-IDF system services for DasSim (used by ESP-IDF firmware; harmless for
// Arduino firmware): logging, error names, task notifications, event groups,
// esp_timer timers and the few FreeRTOS calls Arduino firmware never needs.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <mutex>
#include <pthread.h>
#include <thread>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

using Clock = std::chrono::steady_clock;
static std::chrono::milliseconds waitFor(TickType_t t) {
  return std::chrono::milliseconds(t == portMAX_DELAY ? 1000LL * 3600 * 24 * 365 : (long long)t);
}

// ---- Errors and logging ------------------------------------------------------
extern "C" const char* esp_err_to_name(esp_err_t code) {
  switch (code) {
    case ESP_OK: return "ESP_OK";
    case ESP_FAIL: return "ESP_FAIL";
    case ESP_ERR_NO_MEM: return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG: return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE: return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_INVALID_SIZE: return "ESP_ERR_INVALID_SIZE";
    case ESP_ERR_NOT_FOUND: return "ESP_ERR_NOT_FOUND";
    case ESP_ERR_NOT_SUPPORTED: return "ESP_ERR_NOT_SUPPORTED";
    case ESP_ERR_TIMEOUT: return "ESP_ERR_TIMEOUT";
    case ESP_ERR_NVS_NOT_FOUND: return "ESP_ERR_NVS_NOT_FOUND";
    case ESP_ERR_NVS_INVALID_LENGTH: return "ESP_ERR_NVS_INVALID_LENGTH";
    default: return "ERROR";
  }
}

static esp_log_level_t g_logLevel = ESP_LOG_INFO;
extern "C" void esp_log_level_set(const char*, esp_log_level_t level) { g_logLevel = level; }
extern "C" uint32_t esp_log_timestamp(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
extern "C" void dassim_esp_log(esp_log_level_t level, const char* tag, const char* fmt, ...) {
  if (level > g_logLevel) return;
  static const char kLetters[] = "NEWIDV";
  static std::mutex lock;
  std::lock_guard<std::mutex> l(lock);
  std::printf("%c (%u) %s: ", kLetters[level], (unsigned)esp_log_timestamp(), tag ? tag : "");
  va_list ap;
  va_start(ap, fmt);
  std::vprintf(fmt, ap);
  va_end(ap);
  std::printf("\n");
  std::fflush(stdout);
}

extern "C" esp_reset_reason_t esp_reset_reason(void) { return ESP_RST_POWERON; }
extern "C" size_t heap_caps_get_minimum_free_size(uint32_t caps) { return heap_caps_get_free_size(caps) * 9 / 10; }

// ---- FreeRTOS extras -----------------------------------------------------------
extern "C" BaseType_t xPortGetCoreID(void) { return 1; }
extern "C" void vTaskDelayUntil(TickType_t* previous, TickType_t increment) {
  TickType_t target = *previous + increment, now = xTaskGetTickCount();
  if ((int32_t)(target - now) > 0) vTaskDelay(target - now);
  *previous = target;
}
extern "C" void vTaskSuspend(TaskHandle_t) {}
extern "C" void vTaskResume(TaskHandle_t) {}

namespace {
struct Notify {
  std::mutex m;
  std::condition_variable cv;
  uint32_t value = 0;
  bool pending = false;
};
std::mutex g_notifyLock;
std::map<TaskHandle_t, Notify*> g_notify;
Notify& notifyFor(TaskHandle_t t) {
  std::lock_guard<std::mutex> l(g_notifyLock);
  auto*& n = g_notify[t];
  if (!n) n = new Notify;  // lives as long as the program, like the task
  return *n;
}
}  // namespace

extern "C" BaseType_t xTaskNotifyGive(TaskHandle_t task) {
  if (!task) return pdFAIL;
  Notify& n = notifyFor(task);
  { std::lock_guard<std::mutex> l(n.m); n.value++; n.pending = true; }
  n.cv.notify_all();
  return pdPASS;
}
extern "C" uint32_t ulTaskNotifyTake(BaseType_t clearOnExit, TickType_t wait) {
  Notify& n = notifyFor(xTaskGetCurrentTaskHandle());
  std::unique_lock<std::mutex> l(n.m);
  n.cv.wait_for(l, waitFor(wait), [&] { return n.value > 0; });
  uint32_t v = n.value;
  if (v) n.value = clearOnExit ? 0 : v - 1;
  n.pending = false;
  return v;
}
extern "C" BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action) {
  if (!task) return pdFAIL;
  Notify& n = notifyFor(task);
  {
    std::lock_guard<std::mutex> l(n.m);
    switch (action) {
      case eSetBits: n.value |= value; break;
      case eIncrement: n.value++; break;
      case eSetValueWithOverwrite: n.value = value; break;
      case eSetValueWithoutOverwrite: if (n.pending) return pdFAIL; n.value = value; break;
      case eNoAction: break;
    }
    n.pending = true;
  }
  n.cv.notify_all();
  return pdPASS;
}
extern "C" BaseType_t xTaskNotifyWait(uint32_t clearOnEntry, uint32_t clearOnExit, uint32_t* value, TickType_t wait) {
  Notify& n = notifyFor(xTaskGetCurrentTaskHandle());
  std::unique_lock<std::mutex> l(n.m);
  if (!n.pending) n.value &= ~clearOnEntry;
  bool got = n.cv.wait_for(l, waitFor(wait), [&] { return n.pending; });
  if (value) *value = n.value;
  if (got) { n.value &= ~clearOnExit; n.pending = false; }
  return got ? pdTRUE : pdFALSE;
}

// ---- Event groups --------------------------------------------------------------
namespace {
struct EventGroup { std::mutex m; std::condition_variable cv; EventBits_t bits = 0; };
}
extern "C" EventGroupHandle_t xEventGroupCreate(void) { return new EventGroup; }
extern "C" void vEventGroupDelete(EventGroupHandle_t g) { delete static_cast<EventGroup*>(g); }
extern "C" EventBits_t xEventGroupSetBits(EventGroupHandle_t h, EventBits_t bits) {
  auto* g = static_cast<EventGroup*>(h);
  EventBits_t v;
  { std::lock_guard<std::mutex> l(g->m); v = (g->bits |= bits); }
  g->cv.notify_all();
  return v;
}
extern "C" EventBits_t xEventGroupClearBits(EventGroupHandle_t h, EventBits_t bits) {
  auto* g = static_cast<EventGroup*>(h);
  std::lock_guard<std::mutex> l(g->m);
  EventBits_t v = g->bits;
  g->bits &= ~bits;
  return v;
}
extern "C" EventBits_t xEventGroupGetBits(EventGroupHandle_t h) {
  auto* g = static_cast<EventGroup*>(h);
  std::lock_guard<std::mutex> l(g->m);
  return g->bits;
}
extern "C" EventBits_t xEventGroupWaitBits(EventGroupHandle_t h, EventBits_t bits, BaseType_t clearOnExit,
                                           BaseType_t waitForAll, TickType_t wait) {
  auto* g = static_cast<EventGroup*>(h);
  std::unique_lock<std::mutex> l(g->m);
  auto ok = [&] { return waitForAll ? (g->bits & bits) == bits : (g->bits & bits) != 0; };
  bool got = g->cv.wait_for(l, waitFor(wait), ok);
  EventBits_t v = g->bits;
  if (got && clearOnExit) g->bits &= ~bits;
  return v;
}

// ---- esp_timer -----------------------------------------------------------------
struct esp_timer {
  esp_timer_create_args_t args;
  std::mutex m;
  std::condition_variable cv;
  uint64_t generation = 0;  // bumped on every start/stop so old waits end
  bool active = false;
};
static void timerRun(esp_timer* t, uint64_t gen, uint64_t us, bool periodic) {
  std::unique_lock<std::mutex> l(t->m);
  auto due = Clock::now() + std::chrono::microseconds(us);
  while (true) {
    if (t->cv.wait_until(l, due, [&] { return t->generation != gen; })) return;  // stopped/restarted
    if (!periodic) t->active = false;
    l.unlock();
    t->args.callback(t->args.arg);
    l.lock();
    if (!periodic || t->generation != gen) return;
    due += std::chrono::microseconds(us);
  }
}
static esp_err_t timerStart(esp_timer* t, uint64_t us, bool periodic) {
  if (!t) return ESP_ERR_INVALID_ARG;
  uint64_t gen;
  { std::lock_guard<std::mutex> l(t->m); gen = ++t->generation; t->active = true; }
  t->cv.notify_all();
  std::thread(timerRun, t, gen, us, periodic).detach();
  return ESP_OK;
}
extern "C" esp_err_t esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* out) {
  if (!args || !out || !args->callback) return ESP_ERR_INVALID_ARG;
  auto* t = new esp_timer;
  t->args = *args;
  *out = t;
  return ESP_OK;
}
extern "C" esp_err_t esp_timer_start_once(esp_timer_handle_t t, uint64_t us) { return timerStart(t, us, false); }
extern "C" esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { return timerStart(t, us, true); }
extern "C" esp_err_t esp_timer_stop(esp_timer_handle_t t) {
  if (!t) return ESP_ERR_INVALID_ARG;
  { std::lock_guard<std::mutex> l(t->m); t->generation++; t->active = false; }
  t->cv.notify_all();
  return ESP_OK;
}
extern "C" esp_err_t esp_timer_delete(esp_timer_handle_t t) {
  esp_timer_stop(t);
  // Kept alive: a detached timer thread may still hold it for a moment.
  return ESP_OK;
}
extern "C" bool esp_timer_is_active(esp_timer_handle_t t) {
  if (!t) return false;
  std::lock_guard<std::mutex> l(t->m);
  return t->active;
}
