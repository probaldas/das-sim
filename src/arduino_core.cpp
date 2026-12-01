// Arduino + ESP-IDF + FreeRTOS basics on top of POSIX (DasSim).
#include <Arduino.h>
#include <SDL.h>
#include <M5GFX.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <deque>
#include <mutex>
#include <pthread.h>
#include <random>
#include <thread>
#include <unistd.h>
#include <fcntl.h>
#include <sys/select.h>
#include <mach-o/dyld.h>

#include "DasSim.h"

// ---- time ------------------------------------------------------------------
static const auto kStart = std::chrono::steady_clock::now();
uint32_t millis() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kStart).count();
}
uint32_t micros() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - kStart).count();
}
int64_t esp_timer_get_time(void) {
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - kStart).count();
}
void delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void delayMicroseconds(uint32_t us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }
void yield() { std::this_thread::yield(); }
uint32_t EspClass::getCycleCount() { return micros() * 240; }

// ---- random ----------------------------------------------------------------
static std::mt19937& rng() { static std::mt19937 r{std::random_device{}()}; return r; }
uint32_t esp_random(void) { static std::random_device d; return d(); }
void esp_fill_random(void* buf, size_t len) { auto* p = (uint8_t*)buf; while (len--) *p++ = (uint8_t)esp_random(); }
long random(long max) { return max <= 0 ? 0 : (long)(rng()() % (uint32_t)max); }
long random(long min, long max) { return min >= max ? min : min + random(max - min); }
void randomSeed(unsigned long seed) { if (seed) rng().seed((uint32_t)seed); }

// ---- GPIO: M5GFX's emulated pin table (all HIGH at start). ----------------
// Keys in the sim window pull the pins M5Unified's PC build reads for buttons
// (39 BtnA, 38 BtnB, 37 BtnC, 36 BtnPWR). Firmware that reads the board's real
// button pins with digitalRead() sees the same keys through this alias table.
namespace dassim { int buttonPinAlias(int pin); }  // DasSim.cpp
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t pin, uint8_t v) { if (v) lgfx::gpio_hi(pin); else lgfx::gpio_lo(pin); }
int digitalRead(uint8_t pin) {
  int alias = dassim::buttonPinAlias(pin);
  return lgfx::gpio_in(alias >= 0 ? alias : pin) ? HIGH : LOW;
}
int analogRead(uint8_t) { return 0; }
void analogWrite(uint8_t, int) {}

// ---- CPU clock ---------------------------------------------------------------
static std::atomic<uint32_t> g_cpuMhz{240};
bool setCpuFrequencyMhz(uint32_t mhz) { g_cpuMhz = mhz; return true; }
uint32_t getCpuFrequencyMhz() { return g_cpuMhz; }
uint32_t getXtalFrequencyMhz() { return 40; }
uint32_t getApbFrequency() { return 80000000; }

// ---- heap ------------------------------------------------------------------
size_t heap_caps_get_free_size(uint32_t caps) { return (caps & MALLOC_CAP_SPIRAM) ? ESP.getFreePsram() : ESP.getFreeHeap(); }
size_t heap_caps_get_total_size(uint32_t caps) { return (caps & MALLOC_CAP_SPIRAM) ? ESP.getPsramSize() : ESP.getHeapSize(); }
size_t heap_caps_get_largest_free_block(uint32_t caps) { return (caps & MALLOC_CAP_SPIRAM) ? ESP.getMaxAllocPsram() : ESP.getMaxAllocHeap(); }

// ---- MAC address: a fixed, made-up one (locally administered bit set). ------
static const uint8_t kMac[6] = {0x02, 0xDA, 0x55, 0x51, 0x4D, 0x01};
esp_err_t esp_read_mac(uint8_t* mac, esp_mac_type_t type) {
  for (int i = 0; i < 6; ++i) mac[i] = kMac[i];
  if (type == ESP_MAC_WIFI_SOFTAP) mac[5] += 1;
  if (type == ESP_MAC_BT) mac[5] += 2;
  return ESP_OK;
}
esp_err_t esp_efuse_mac_get_default(uint8_t* mac) { return esp_read_mac(mac, ESP_MAC_BASE); }
uint64_t EspClass::getEfuseMac() {
  uint64_t v = 0;
  for (int i = 5; i >= 0; --i) v = (v << 8) | kMac[i];
  return v;
}

// ---- restart: relaunch this program with the same arguments ---------------
static int g_argc = 0;
static char** g_argv = nullptr;
namespace dassim { void rememberArgs(int argc, char** argv) { g_argc = argc; g_argv = argv; } }
void esp_restart(void) {
  std::printf("[DasSim] firmware called restart(); relaunching\n");
  std::fflush(stdout);
  char path[4096]; uint32_t n = sizeof path;
  if (g_argv && _NSGetExecutablePath(path, &n) == 0) execv(path, g_argv);
  std::exit(0);
}
void EspClass::deepSleep(uint64_t us) {
  std::printf("[DasSim] deep sleep for %llu ms, then restart\n", (unsigned long long)(us / 1000));
  delay((uint32_t)(us / 1000));
  esp_restart();
}
EspClass ESP;

// ---- Serial: stdout, plus a stdin reader thread for serial commands --------
static std::mutex g_inLock;
static std::deque<uint8_t> g_in;
static std::once_flag g_inOnce;
static void startStdinReader() {
  std::call_once(g_inOnce, [] {
    if (!isatty(STDIN_FILENO) && lseek(STDIN_FILENO, 0, SEEK_CUR) == 0) { /* file/pipe is fine too */ }
    std::thread([] {
      uint8_t buf[256];
      for (;;) {
        ssize_t n = ::read(STDIN_FILENO, buf, sizeof buf);
        if (n <= 0) return;
        std::lock_guard<std::mutex> l(g_inLock);
        g_in.insert(g_in.end(), buf, buf + n);
      }
    }).detach();
  });
}
int HardwareSerial::available() { startStdinReader(); std::lock_guard<std::mutex> l(g_inLock); return (int)g_in.size(); }
int HardwareSerial::read() {
  startStdinReader();
  std::lock_guard<std::mutex> l(g_inLock);
  if (g_in.empty()) return -1;
  int c = g_in.front(); g_in.pop_front(); return c;
}
int HardwareSerial::peek() { startStdinReader(); std::lock_guard<std::mutex> l(g_inLock); return g_in.empty() ? -1 : g_in.front(); }
void HardwareSerial::flush() { std::fflush(stdout); }
size_t HardwareSerial::write(uint8_t c) {
  if (c != '\r') std::fputc(c, stdout);
  if (c == '\n') std::fflush(stdout);
  return 1;
}
size_t HardwareSerial::write(const uint8_t* buf, size_t n) {
  for (size_t i = 0; i < n; ++i) if (buf[i] != '\r') std::fputc(buf[i], stdout);
  std::fflush(stdout);
  return n;
}
HardwareSerial Serial;

// ---- FreeRTOS --------------------------------------------------------------
static std::recursive_mutex g_critical;
void dassim_critical_enter() { g_critical.lock(); }
void dassim_critical_exit() { g_critical.unlock(); }

namespace {
struct TaskStart { TaskFunction_t fn; void* arg; std::string name; };
void* taskTrampoline(void* p) {
  std::unique_ptr<TaskStart> s(static_cast<TaskStart*>(p));
  pthread_setname_np(s->name.c_str());
  s->fn(s->arg);
  return nullptr;  // a FreeRTOS task must not return, but be forgiving
}
}  // namespace

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t,
                                   TaskHandle_t* handle, BaseType_t) {
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  // FreeRTOS stack sizes are in bytes on ESP32; give generous Mac stacks.
  size_t sz = std::max<size_t>(stack * 4, 512 * 1024);
  pthread_attr_setstacksize(&attr, sz);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_t t;
  auto* s = new TaskStart{fn, arg, name ? name : "task"};
  int r = pthread_create(&t, &attr, taskTrampoline, s);
  pthread_attr_destroy(&attr);
  if (r != 0) { delete s; return pdFAIL; }
  if (handle) *handle = (TaskHandle_t)t;
  return pdPASS;
}
void vTaskDelete(TaskHandle_t task) {
  if (task == nullptr || pthread_equal((pthread_t)task, pthread_self())) pthread_exit(nullptr);
  // Deleting another task isn't supported (FreeRTOS kills it; POSIX can't safely).
}
void vTaskDelay(TickType_t ticks) { delay(ticks); }
TickType_t xTaskGetTickCount() { return millis(); }
TaskHandle_t xTaskGetCurrentTaskHandle() { return (TaskHandle_t)pthread_self(); }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 4096; }

namespace {
struct Sem {
  std::timed_mutex m;          // mutex kinds
  std::recursive_timed_mutex rm;
  std::mutex cvm; std::condition_variable cv; int count = 0;  // binary kind
  int kind;  // 0 mutex, 1 recursive, 2 binary, 3 counting
  int max = 1;
};
}
SemaphoreHandle_t xSemaphoreCreateMutex() { auto* s = new Sem; s->kind = 0; return s; }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { auto* s = new Sem; s->kind = 1; return s; }
SemaphoreHandle_t xSemaphoreCreateBinary() { auto* s = new Sem; s->kind = 2; return s; }
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max, UBaseType_t initial) {
  auto* s = new Sem; s->kind = 3; s->max = (int)max; s->count = (int)initial; return s;
}
BaseType_t xSemaphoreTake(SemaphoreHandle_t h, TickType_t wait) {
  auto* s = (Sem*)h;
  auto d = std::chrono::milliseconds(wait == portMAX_DELAY ? 1000LL * 3600 * 24 * 365 : wait);
  if (s->kind == 0) return s->m.try_lock_for(d) ? pdTRUE : pdFALSE;
  if (s->kind == 1) return s->rm.try_lock_for(d) ? pdTRUE : pdFALSE;
  std::unique_lock<std::mutex> l(s->cvm);
  if (!s->cv.wait_for(l, d, [&] { return s->count > 0; })) return pdFALSE;
  s->count = s->kind == 3 ? s->count - 1 : 0;
  return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t h) {
  auto* s = (Sem*)h;
  if (s->kind == 0) { s->m.unlock(); return pdTRUE; }
  if (s->kind == 1) { s->rm.unlock(); return pdTRUE; }
  {
    std::lock_guard<std::mutex> l(s->cvm);
    if (s->kind == 3) { if (s->count >= s->max) return pdFALSE; s->count++; } else s->count = 1;
  }
  s->cv.notify_one();
  return pdTRUE;
}
void vSemaphoreDelete(SemaphoreHandle_t h) { delete (Sem*)h; }

// ---------------------------------------------------------------- FreeRTOS queues
#include <freertos/queue.h>
#include <condition_variable>
#include <deque>
#include <vector>
namespace {
struct SimQueue {
  std::mutex m;
  std::condition_variable cv;
  std::deque<std::vector<uint8_t>> items;
  size_t length, size;
};
}  // namespace
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize) {
  auto* q = new SimQueue;
  q->length = length;
  q->size = itemSize;
  return q;
}
BaseType_t xQueueSend(QueueHandle_t h, const void* item, TickType_t wait) {
  auto* q = static_cast<SimQueue*>(h);
  std::unique_lock<std::mutex> l(q->m);
  if (q->items.size() >= q->length) {
    if (!wait || !q->cv.wait_for(l, std::chrono::milliseconds(wait), [q] { return q->items.size() < q->length; }))
      return pdFALSE;
  }
  const uint8_t* p = static_cast<const uint8_t*>(item);
  q->items.emplace_back(p, p + q->size);
  q->cv.notify_all();
  return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t h, void* item, TickType_t wait) {
  auto* q = static_cast<SimQueue*>(h);
  std::unique_lock<std::mutex> l(q->m);
  if (q->items.empty()) {
    if (!wait || !q->cv.wait_for(l, std::chrono::milliseconds(wait), [q] { return !q->items.empty(); }))
      return pdFALSE;
  }
  memcpy(item, q->items.front().data(), q->size);
  q->items.pop_front();
  q->cv.notify_all();
  return pdTRUE;
}
BaseType_t xQueueReset(QueueHandle_t h) {
  auto* q = static_cast<SimQueue*>(h);
  std::lock_guard<std::mutex> l(q->m);
  q->items.clear();
  q->cv.notify_all();
  return pdTRUE;
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t h) {
  auto* q = static_cast<SimQueue*>(h);
  std::lock_guard<std::mutex> l(q->m);
  return q->items.size();
}
void vQueueDelete(QueueHandle_t h) { delete static_cast<SimQueue*>(h); }
