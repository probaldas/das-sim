// Fake hardware behind M5Unified: the RTC chip and the power chip (DasSim).
#include <M5Unified.h>

#include <atomic>
#include <ctime>

#include "DasSim.h"

namespace dassim {
time_t worldNow();     // clock.cpp
time_t rtcBootNow();
}

namespace m5 {
// RTC on the Mac clock (shifted by --off-for and --rtc-error, see clock.cpp).
// The chip holds whatever the firmware sets (normally UTC); DasSim keeps that
// as an offset from what the chip read at boot.
class RTC_DasSim : public RTC_Base {
 public:
  RTC_DasSim() : RTC_Base(0x32) {}
  bool begin(I2C_Class*) override { return true; }
  bool getDateTime(rtc_date_t* date, rtc_time_t* time) const override {
    time_t t = dassim::rtcBootNow() + offset_.load();
    tm u;
    gmtime_r(&t, &u);
    if (date) { date->year = (int16_t)(u.tm_year + 1900); date->month = (int8_t)(u.tm_mon + 1); date->date = (int8_t)u.tm_mday; date->weekDay = (int8_t)u.tm_wday; }
    if (time) { time->hours = (int8_t)u.tm_hour; time->minutes = (int8_t)u.tm_min; time->seconds = (int8_t)u.tm_sec; }
    return true;
  }
  bool setDateTime(const rtc_date_t* const date, const rtc_time_t* const time) override {
    rtc_date_t d; rtc_time_t t;
    getDateTime(&d, &t);
    if (date) d = *date;
    if (time) t = *time;
    tm u{};
    u.tm_year = d.year - 1900; u.tm_mon = d.month - 1; u.tm_mday = d.date;
    u.tm_hour = t.hours; u.tm_min = t.minutes; u.tm_sec = t.seconds;
    time_t set = timegm(&u);
    offset_ = (long)(set - dassim::rtcBootNow());
    long away = (long)(set - dassim::worldNow());
    if (away > 2 || away < -2) std::printf("[DasSim] RTC set %ld s away from the real time\n", away);
    return true;
  }
 private:
  mutable std::atomic<long> offset_{0};
};
RTC_Base* dassim_create_rtc(void) { return new RTC_DasSim(); }

// Power chip: what = 0 level %, 1 battery mV, 2 charging, 3 vibration.
int dassim_hw(int what, int arg) {
  auto& s = dassim::state();
  switch (what) {
    case 0: return s.batteryLevel;
    case 1: return 3300 + s.batteryLevel * 9;  // ~3.3 V empty .. ~4.2 V full (LiPo)
    case 2: return s.charging ? 1 : 0;
    case 3:
      if (arg && !s.vibration) std::printf("[DasSim] bzz (vibration %d)\n", arg);
      s.vibration = arg;
      return 1;
  }
  return 0;
}
}  // namespace m5
