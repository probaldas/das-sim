// Arduino core API for the Mac (DasSim).
// On the watch this comes from the ESP32 Arduino core; here it maps to POSIX
// and SDL. Only what M5Stack-style firmware commonly uses is provided.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "WString.h"
#include "Print.h"
#include "Stream.h"
#include "esp_arduino_shim.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

using std::max;
using std::min;

typedef bool boolean;
typedef uint8_t byte;
typedef unsigned int word;

#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09

#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105

// PROGMEM helpers: reuse M5GFX's definitions so the two never disagree.
#if __has_include(<lgfx/utility/pgmspace.h>)
#include <lgfx/utility/pgmspace.h>
#else
#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
static inline void* memcpy_P(void* d, const void* s, size_t n) { return memcpy(d, s, n); }
#endif
#ifndef PGM_P
#define PGM_P const char*
#endif
#ifndef pgm_read_ptr
#define pgm_read_ptr(a) (*(void* const*)(a))
#endif
#define strlen_P strlen
#define strcmp_P strcmp
#define IRAM_ATTR
#define DRAM_ATTR
#define RTC_DATA_ATTR
#define EXT_RAM_ATTR

// The Arduino core makes the loop task's stack size configurable this way.
// Mac threads have big stacks, so this is a no-op.
#define SET_LOOP_TASK_STACK_SIZE(sz)

template <typename T, typename L, typename H>
constexpr T constrain(T x, L lo, H hi) { return x < (T)lo ? (T)lo : (x > (T)hi ? (T)hi : x); }
inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
  if (in_max == in_min) return out_min;
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
#define sq(x) ((x) * (x))
#define bit(b) (1UL << (b))
#define bitRead(v, b) (((v) >> (b)) & 0x01)
#define bitSet(v, b) ((v) |= (1UL << (b)))
#define bitClear(v, b) ((v) &= ~(1UL << (b)))
#define lowByte(w) ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> 8))

uint32_t millis();
uint32_t micros();
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
void yield();

long random(long max);
long random(long min, long max);
void randomSeed(unsigned long seed);

// CPU clock: the Mac doesn't change speed, but remember what was asked.
bool setCpuFrequencyMhz(uint32_t mhz);
uint32_t getCpuFrequencyMhz();
uint32_t getXtalFrequencyMhz();
uint32_t getApbFrequency();

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
int analogRead(uint8_t pin);
void analogWrite(uint8_t pin, int val);

// Serial = the terminal that launched the simulator (stdout / stdin).
class HardwareSerial : public Stream {
 public:
  void begin(unsigned long baud = 115200, uint32_t config = 0, int8_t rx = -1, int8_t tx = -1, bool invert = false,
             unsigned long timeout_ms = 20000UL, uint8_t rxfifo_full_thrhd = 112) {
    (void)baud; (void)config; (void)rx; (void)tx; (void)invert; (void)timeout_ms; (void)rxfifo_full_thrhd;
  }
  void end() {}
  void setDebugOutput(bool) {}
  size_t setRxBufferSize(size_t n) { return n; }
  size_t setTxBufferSize(size_t n) { return n; }
  void setTxTimeoutMs(uint32_t) {}  // the USB port's (HWCDC); the terminal never makes a print wait
  int available() override;
  int read() override;
  int peek() override;
  void flush() override;
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t n) override;
  using Print::write;
  int availableForWrite() override { return 4096; }
  operator bool() const { return true; }
};
extern HardwareSerial Serial;
typedef HardwareSerial HWCDC;
typedef HardwareSerial USBCDC;
