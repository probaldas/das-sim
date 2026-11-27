// SNTP for the Mac (DasSim): the Mac already keeps its clock synced, so a time
// sync "completes" as soon as the firmware starts one.
#pragma once
#include <cstdint>

typedef enum { SNTP_SYNC_STATUS_RESET, SNTP_SYNC_STATUS_COMPLETED, SNTP_SYNC_STATUS_IN_PROGRESS } sntp_sync_status_t;
typedef enum { SNTP_SYNC_MODE_IMMED, SNTP_SYNC_MODE_SMOOTH } sntp_sync_mode_t;
sntp_sync_status_t sntp_get_sync_status(void);
inline void sntp_set_sync_mode(sntp_sync_mode_t) {}
inline void sntp_set_sync_interval(uint32_t) {}
inline bool sntp_enabled(void) { return true; }
inline void sntp_stop(void) {}
inline void esp_sntp_stop(void) {}
typedef void (*sntp_sync_time_cb_t)(struct timeval* tv);
void sntp_set_time_sync_notification_cb(sntp_sync_time_cb_t cb);
#define esp_sntp_enabled sntp_enabled

// Arduino-ESP32 helpers that start SNTP and set the time zone.
void configTime(long gmtOffset_sec, int daylightOffset_sec, const char* server1, const char* server2 = nullptr,
                const char* server3 = nullptr);
void configTzTime(const char* tz, const char* server1, const char* server2 = nullptr, const char* server3 = nullptr);
bool getLocalTime(struct tm* info, uint32_t ms = 5000);
