// The watch's clocks, pretend edition (DasSim).
//
// On the watch there are three clocks:
//   - the world's time (what a time server or a web server's Date header says)
//   - the RTC chip, which keeps counting while the watch is off
//   - the system clock (time(), gettimeofday()), which starts near 1970 at
//     every boot until the firmware sets it (M5.begin() copies the RTC in,
//     then NTP corrects it once Wi-Fi is up)
//
// By default all three follow the Mac, and the system clock is set from the
// RTC at boot, so nothing looks different. The options below pull them apart
// to test what firmware does after a long power-off:
//
//   --off-for 6h       the world (and the RTC) is 6 hours ahead of the Mac:
//                      run once, quit, run again with this, and the watch
//                      behaves as if it had been off for 6 hours
//   --rtc-error -2h    the RTC reads 2 hours early (it drifted, or lost power)
//   --ntp-delay 20000  the time server answers 20 s after configTzTime()
//
// The firmware's time(), gettimeofday() and settimeofday() calls land here
// instead of the Mac's (a definition in the program wins over libSystem's),
// so settimeofday() moves the pretend system clock, never the Mac's.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <sys/time.h>

namespace dassim {
namespace {
std::atomic<long long> g_worldShiftUs{0};  // world = Mac + this
std::atomic<long long> g_rtcErrorUs{0};    // RTC chip at boot = world + this
std::atomic<long> g_ntpDelayMs{0};
std::atomic<long long> g_sysOffsetUs{0};  // system clock = Mac + this
std::once_flag g_bootClock;

long long macNowUs() {
  timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

// Like a fresh ESP32: the system clock starts at 0 (1 Jan 1970) at boot.
void bootClock() {
  std::call_once(g_bootClock, [] { g_sysOffsetUs = -macNowUs(); });
}

long long sysNowUs() {
  bootClock();
  return macNowUs() + g_sysOffsetUs.load();
}
}  // namespace

// "6h", "90m", "45s", "2d", "-2h" or plain seconds -> seconds. False if not a duration.
bool parseDuration(const char* s, long long* seconds) {
  char* end = nullptr;
  double v = std::strtod(s, &end);
  if (end == s) return false;
  long long mul = 1;
  if (*end == 'm') mul = 60;
  else if (*end == 'h') mul = 3600;
  else if (*end == 'd') mul = 86400;
  else if (*end == 's' || *end == 0) mul = 1;
  else return false;
  *seconds = (long long)(v * mul);
  return true;
}

void setOffFor(long long seconds) { g_worldShiftUs = seconds * 1000000; }
void setRtcError(long long seconds) { g_rtcErrorUs = seconds * 1000000; }
void setNtpDelayMs(long ms) { g_ntpDelayMs = ms; }
long ntpDelayMs() { return g_ntpDelayMs; }
long long offForSeconds() { return g_worldShiftUs / 1000000; }

time_t worldNow() { return (time_t)((macNowUs() + g_worldShiftUs.load()) / 1000000); }
// The RTC chip's reading before the firmware has set it.
time_t rtcBootNow() { return (time_t)((macNowUs() + g_worldShiftUs.load() + g_rtcErrorUs.load()) / 1000000); }

// What an NTP answer does: the system clock jumps to the world's time.
void setSystemClockToWorld() {
  bootClock();
  g_sysOffsetUs = g_worldShiftUs.load();
}

void printClockOptions() {
  if (g_worldShiftUs || g_rtcErrorUs || g_ntpDelayMs)
    std::printf("[DasSim] clocks: off for %lld s, RTC error %+lld s, NTP answers after %ld ms\n",
                (long long)(g_worldShiftUs / 1000000), (long long)(g_rtcErrorUs / 1000000), g_ntpDelayMs.load());
}
}  // namespace dassim

// ---- the system clock calls the firmware makes --------------------------------
extern "C" {
time_t time(time_t* out) {
  time_t t = (time_t)(dassim::sysNowUs() / 1000000);
  if (out) *out = t;
  return t;
}

int gettimeofday(struct timeval* __restrict tv, void* __restrict) {
  if (tv) {
    long long us = dassim::sysNowUs();
    tv->tv_sec = (time_t)(us / 1000000);
    tv->tv_usec = (suseconds_t)(us % 1000000);
  }
  return 0;
}

int settimeofday(const struct timeval* tv, const struct timezone*) {
  if (!tv) return 0;
  dassim::bootClock();
  long long target = (long long)tv->tv_sec * 1000000 + tv->tv_usec;
  dassim::g_sysOffsetUs = target - dassim::macNowUs();
  return 0;
}
}
