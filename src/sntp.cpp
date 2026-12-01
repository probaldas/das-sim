// SNTP: the "time server" is the Mac's clock (shifted by --off-for). It
// answers straight away, or --ntp-delay ms after configTime()/configTzTime().
#include <esp_sntp.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>
#include <thread>

namespace dassim {
long ntpDelayMs();               // clock.cpp
void setSystemClockToWorld();
}

namespace {
std::atomic<int> g_status{SNTP_SYNC_STATUS_RESET};
std::atomic<unsigned> g_request{0};  // a newer request supersedes a pending answer
sntp_sync_time_cb_t g_cb = nullptr;
void answer() {
  dassim::setSystemClockToWorld();
  g_status = SNTP_SYNC_STATUS_COMPLETED;
  if (g_cb) { timeval tv; gettimeofday(&tv, nullptr); g_cb(&tv); }
}
void started() {
  long delay = dassim::ntpDelayMs();
  if (delay <= 0) { answer(); return; }
  g_status = SNTP_SYNC_STATUS_RESET;
  unsigned id = ++g_request;
  std::thread([delay, id] {
    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    if (g_request == id) answer();
  }).detach();
}
}
sntp_sync_status_t sntp_get_sync_status(void) { return (sntp_sync_status_t)g_status.load(); }
void sntp_set_time_sync_notification_cb(sntp_sync_time_cb_t cb) { g_cb = cb; }
void configTime(long gmtOffset, int dst, const char*, const char*, const char*) {
  // Same POSIX TZ string the ESP32 core builds (note the inverted sign).
  char tz[32];
  long off = -(gmtOffset + dst);
  std::snprintf(tz, sizeof tz, "UTC%+ld:%02ld", off / 3600, std::labs(off % 3600) / 60);
  setenv("TZ", tz, 1);
  tzset();
  started();
}
void configTzTime(const char* tz, const char*, const char*, const char*) {
  if (tz) { setenv("TZ", tz, 1); tzset(); }
  started();
}
bool getLocalTime(struct tm* info, uint32_t) {
  time_t now = time(nullptr);
  localtime_r(&now, info);
  return info->tm_year > 100;
}
