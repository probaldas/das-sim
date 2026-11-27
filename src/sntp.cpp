#include <esp_sntp.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>

namespace {
sntp_sync_status_t g_status = SNTP_SYNC_STATUS_RESET;
sntp_sync_time_cb_t g_cb = nullptr;
void started() {
  g_status = SNTP_SYNC_STATUS_COMPLETED;
  if (g_cb) { timeval tv; gettimeofday(&tv, nullptr); g_cb(&tv); }
}
}
sntp_sync_status_t sntp_get_sync_status(void) { return g_status; }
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
