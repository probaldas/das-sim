// DasSim's pretend I2C bus for ESP-IDF firmware, with pretend chips on it.
//
// On the watch, ESP-IDF firmware talks to the touch panel, RTC, power chip
// and IO expander over I2C itself (no M5Unified in between). Here every I2C
// call lands on this bus. A chip DasSim models answers like the real one;
// any other address NACKs, as an empty socket would.
//
// Chips (StopWatch addresses):
//   0x15 CST820 touch      fed by the mouse / scripted touches
//   0x32 RX8130 RTC        DasSim's pretend RTC (see clock.cpp)
//   0x4F M5IOE1 IO expander  register file (UID/version preset)
//   0x6E M5PM1 power chip    register file, battery mV from the sidebar
// The three ESP-IDF APIs (i2c_master, i2c_bus component, legacy driver/i2c)
// all end up in Chip::write()/read().
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include <M5GFX.h>
#include "i2c_bus.h"

namespace lgfx { inline namespace v1 { bool dassim_touch_override(touch_point_t* tp); } }  // script.cpp
namespace m5 { int dassim_hw(int what, int arg); }    // hardware.cpp
namespace dassim { time_t rtcBootNow(); }               // clock.cpp

namespace {

// A chip with 8-bit registers: a write sets the register pointer (first
// byte) then stores data; a read returns registers from the pointer on.
struct Chip {
  virtual ~Chip() = default;
  uint8_t reg[256] = {};
  uint8_t ptr = 0;
  virtual void onRead(uint8_t /*first*/, size_t /*len*/) {}
  virtual void onWrite(uint8_t /*r*/, uint8_t /*v*/) {}
  void write(const uint8_t* d, size_t n) {
    if (!n) return;
    ptr = d[0];
    for (size_t i = 1; i < n; i++) { reg[ptr] = d[i]; onWrite(ptr, d[i]); ptr++; }
  }
  void read(uint8_t* d, size_t n) {
    onRead(ptr, n);
    for (size_t i = 0; i < n; i++) d[i] = reg[(uint8_t)(ptr + i)];
    ptr += n;
  }
};

struct Cst820 : Chip {
  Cst820() { reg[0xA7] = 0xB7; reg[0xA9] = 0x01; }  // chip id, firmware version
  void onRead(uint8_t first, size_t) override {
    if (first > 0x06) return;
    lgfx::touch_point_t tp{};
    bool down = lgfx::dassim_touch_override(&tp) && tp.size > 0;
    reg[0x01] = 0;                      // gesture
    reg[0x02] = down ? 1 : 0;           // fingers
    uint8_t ev = down ? 2 : 1;          // 2 contact, 1 up
    reg[0x03] = (uint8_t)((ev << 6) | ((tp.x >> 8) & 0x0F));
    reg[0x04] = (uint8_t)(tp.x & 0xFF);
    reg[0x05] = (uint8_t)((tp.y >> 8) & 0x0F);
    reg[0x06] = (uint8_t)(tp.y & 0xFF);
  }
};

uint8_t bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

// RX8130: time registers 0x10..0x16 (BCD sec min hour wday mday month year).
// The chip keeps whatever firmware writes (normally UTC) as an offset from
// DasSim's pretend RTC, so --off-for / --rtc-error work as for Arduino firmware.
struct Rx8130 : Chip {
  long offset = 0;
  void onRead(uint8_t first, size_t len) override {
    if (first > 0x16 || first + len <= 0x10) return;
    time_t t = dassim::rtcBootNow() + offset;
    tm u;
    gmtime_r(&t, &u);
    reg[0x10] = bcd(u.tm_sec); reg[0x11] = bcd(u.tm_min); reg[0x12] = bcd(u.tm_hour);
    reg[0x13] = bcd(u.tm_wday); reg[0x14] = bcd(u.tm_mday); reg[0x15] = bcd(u.tm_mon + 1);
    reg[0x16] = bcd(u.tm_year % 100);
  }
  void onWrite(uint8_t r, uint8_t) override {
    if (r != 0x16) return;  // the year is written last in a 7-byte time write
    tm u{};
    u.tm_sec = unbcd(reg[0x10] & 0x7F); u.tm_min = unbcd(reg[0x11] & 0x7F); u.tm_hour = unbcd(reg[0x12] & 0x3F);
    u.tm_mday = unbcd(reg[0x14] & 0x3F); u.tm_mon = unbcd(reg[0x15] & 0x1F) - 1; u.tm_year = unbcd(reg[0x16]) + 100;
    offset = (long)(timegm(&u) - dassim::rtcBootNow());
  }
};

// M5IOE1: inputs read high (pulled up), outputs read back what was written.
struct M5Ioe1 : Chip {
  M5Ioe1() { reg[0x00] = 0x51; reg[0x01] = 0xE1; reg[0x02] = 0x10; reg[0x27] = 0xE4; reg[0x28] = 0x0C; }  // 3300 mV ref
  void onRead(uint8_t first, size_t len) override {
    if (first <= 0x08 && first + len > 0x07) {
      reg[0x07] = (uint8_t)((reg[0x05] & reg[0x03]) | (~reg[0x03] & 0xFF));
      reg[0x08] = (uint8_t)(((reg[0x06] & reg[0x04]) | (~reg[0x04])) & 0x3F);
    }
  }
};

struct M5Pm1 : Chip {
  M5Pm1() { reg[0x00] = 0x50; reg[0x01] = 0x01; reg[0x02] = 0x01; reg[0x03] = 0x10; }
  void onRead(uint8_t first, size_t len) override {
    if (first <= 0x23 && first + len > 0x22) {
      int mv = m5::dassim_hw(1, 0);
      reg[0x22] = (uint8_t)(mv & 0xFF);
      reg[0x23] = (uint8_t)((mv >> 8) & 0x0F);
    }
  }
};

std::recursive_mutex g_lock;
std::map<uint16_t, std::unique_ptr<Chip>>& chips() {
  static std::map<uint16_t, std::unique_ptr<Chip>> m;
  if (m.empty()) {
    m[0x15].reset(new Cst820);
    m[0x32].reset(new Rx8130);
    m[0x4F].reset(new M5Ioe1);
    m[0x6E].reset(new M5Pm1);
  }
  return m;
}
Chip* chip(uint16_t addr) {
  auto& m = chips();
  auto it = m.find(addr);
  return it == m.end() ? nullptr : it->second.get();
}
// DASSIM_I2C_TRACE=1 prints every transfer (address, bytes out, bytes in).
bool trace() { static bool t = std::getenv("DASSIM_I2C_TRACE") != nullptr; return t; }
void dump(const char* what, const uint8_t* d, size_t n) {
  std::printf(" %s", what);
  for (size_t i = 0; i < n; i++) std::printf(" %02x", d[i]);
}
esp_err_t xfer(uint16_t addr, const uint8_t* w, size_t wn, uint8_t* r, size_t rn) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  Chip* c = chip(addr);
  if (c) {
    if (wn) c->write(w, wn);
    if (rn) c->read(r, rn);
  }
  if (trace()) {
    std::printf("[DasSim i2c] 0x%02x%s", addr, c ? "" : " NACK");
    if (wn) dump("w", w, wn);
    if (rn && c) dump("r", r, rn);
    std::printf("\n");
  }
  return c ? ESP_OK : ESP_FAIL;  // no chip: NACK
}

}  // namespace

// ---- driver/i2c_master.h -------------------------------------------------------
struct dassim_i2c_bus { int port; };
struct dassim_i2c_dev { dassim_i2c_bus* bus; uint16_t addr; };
static dassim_i2c_bus g_buses[I2C_NUM_MAX] = {{0}, {1}};

extern "C" esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t* cfg, i2c_master_bus_handle_t* out) {
  int port = cfg && cfg->i2c_port >= 0 && cfg->i2c_port < I2C_NUM_MAX ? cfg->i2c_port : 0;
  *out = &g_buses[port];
  return ESP_OK;
}
extern "C" esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t) { return ESP_OK; }
extern "C" esp_err_t i2c_master_get_bus_handle(i2c_port_t port, i2c_master_bus_handle_t* out) {
  if (port < 0 || port >= I2C_NUM_MAX) return ESP_ERR_INVALID_ARG;
  *out = &g_buses[port];
  return ESP_OK;
}
extern "C" esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus, const i2c_device_config_t* cfg,
                                               i2c_master_dev_handle_t* out) {
  if (!bus || !cfg || !out) return ESP_ERR_INVALID_ARG;
  *out = new dassim_i2c_dev{bus, cfg->device_address};
  return ESP_OK;
}
extern "C" esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t dev) { delete dev; return ESP_OK; }
extern "C" esp_err_t i2c_master_transmit(i2c_master_dev_handle_t dev, const uint8_t* d, size_t n, int) {
  return dev ? xfer(dev->addr, d, n, nullptr, 0) : ESP_ERR_INVALID_ARG;
}
extern "C" esp_err_t i2c_master_receive(i2c_master_dev_handle_t dev, uint8_t* d, size_t n, int) {
  return dev ? xfer(dev->addr, nullptr, 0, d, n) : ESP_ERR_INVALID_ARG;
}
extern "C" esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t dev, const uint8_t* w, size_t wn,
                                                 uint8_t* r, size_t rn, int) {
  return dev ? xfer(dev->addr, w, wn, r, rn) : ESP_ERR_INVALID_ARG;
}
extern "C" esp_err_t i2c_master_probe(i2c_master_bus_handle_t, uint16_t addr, int) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  return chip(addr) ? ESP_OK : ESP_ERR_NOT_FOUND;
}
extern "C" esp_err_t i2c_master_bus_reset(i2c_master_bus_handle_t) { return ESP_OK; }
extern "C" esp_err_t i2c_master_bus_wait_all_done(i2c_master_bus_handle_t, int) { return ESP_OK; }

// ---- i2c_bus component ---------------------------------------------------------
namespace { struct BusDev { i2c_master_bus_handle_t bus; uint8_t addr; }; }
extern "C" i2c_bus_handle_t i2c_bus_create(i2c_port_t port, const i2c_config_t*) {
  return &g_buses[(port >= 0 && port < I2C_NUM_MAX) ? port : 0];
}
extern "C" esp_err_t i2c_bus_delete(i2c_bus_handle_t* bus) { if (bus) *bus = nullptr; return ESP_OK; }
extern "C" uint8_t i2c_bus_scan(i2c_bus_handle_t, uint8_t* buf, uint8_t num) {
  std::lock_guard<std::recursive_mutex> l(g_lock);
  uint8_t n = 0;
  for (auto& kv : chips()) { if (n < num && buf) buf[n] = (uint8_t)kv.first; n++; }
  return n;
}
extern "C" uint32_t i2c_bus_get_current_clk_speed(i2c_bus_handle_t) { return 400000; }
extern "C" i2c_master_bus_handle_t i2c_bus_get_internal_bus_handle(i2c_bus_handle_t bus) {
  return static_cast<i2c_master_bus_handle_t>(bus);
}
extern "C" i2c_bus_device_handle_t i2c_bus_device_create(i2c_bus_handle_t bus, uint8_t addr, uint32_t) {
  return bus ? new BusDev{static_cast<i2c_master_bus_handle_t>(bus), addr} : nullptr;
}
extern "C" esp_err_t i2c_bus_device_delete(i2c_bus_device_handle_t* dev) {
  if (!dev) return ESP_ERR_INVALID_ARG;
  delete static_cast<BusDev*>(*dev);
  *dev = nullptr;
  return ESP_OK;
}
extern "C" uint8_t i2c_bus_device_get_address(i2c_bus_device_handle_t dev) {
  return dev ? static_cast<BusDev*>(dev)->addr : NULL_I2C_DEV_ADDR;
}
static esp_err_t busRead(i2c_bus_device_handle_t dev, uint8_t mem, size_t n, uint8_t* d) {
  if (!dev) return ESP_ERR_INVALID_ARG;
  auto* b = static_cast<BusDev*>(dev);
  if (mem == NULL_I2C_MEM_ADDR) return xfer(b->addr, nullptr, 0, d, n);
  return xfer(b->addr, &mem, 1, d, n);
}
static esp_err_t busWrite(i2c_bus_device_handle_t dev, uint8_t mem, size_t n, const uint8_t* d) {
  if (!dev) return ESP_ERR_INVALID_ARG;
  auto* b = static_cast<BusDev*>(dev);
  if (mem == NULL_I2C_MEM_ADDR) return xfer(b->addr, d, n, nullptr, 0);
  std::vector<uint8_t> buf(n + 1);
  buf[0] = mem;
  if (n) std::memcpy(buf.data() + 1, d, n);
  return xfer(b->addr, buf.data(), buf.size(), nullptr, 0);
}
extern "C" esp_err_t i2c_bus_read_byte(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t* d) { return busRead(dev, mem, 1, d); }
extern "C" esp_err_t i2c_bus_read_bytes(i2c_bus_device_handle_t dev, uint8_t mem, size_t n, uint8_t* d) { return busRead(dev, mem, n, d); }
extern "C" esp_err_t i2c_bus_read_bit(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t bit, uint8_t* d) {
  uint8_t v = 0;
  esp_err_t r = busRead(dev, mem, 1, &v);
  *d = (v >> bit) & 1;
  return r;
}
extern "C" esp_err_t i2c_bus_write_byte(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t d) { return busWrite(dev, mem, 1, &d); }
extern "C" esp_err_t i2c_bus_write_bytes(i2c_bus_device_handle_t dev, uint8_t mem, size_t n, const uint8_t* d) { return busWrite(dev, mem, n, d); }
extern "C" esp_err_t i2c_bus_write_bit(i2c_bus_device_handle_t dev, uint8_t mem, uint8_t bit, uint8_t d) {
  uint8_t v = 0;
  esp_err_t r = busRead(dev, mem, 1, &v);
  if (r != ESP_OK) return r;
  v = (uint8_t)((v & ~(1 << bit)) | ((d & 1) << bit));
  return busWrite(dev, mem, 1, &v);
}
extern "C" esp_err_t i2c_bus_read_reg16(i2c_bus_device_handle_t dev, uint16_t mem, size_t n, uint8_t* d) {
  if (!dev) return ESP_ERR_INVALID_ARG;
  uint8_t a[2] = {(uint8_t)(mem >> 8), (uint8_t)mem};
  return xfer(static_cast<BusDev*>(dev)->addr, a, 2, d, n);
}
extern "C" esp_err_t i2c_bus_write_reg16(i2c_bus_device_handle_t dev, uint16_t mem, size_t n, const uint8_t* d) {
  if (!dev) return ESP_ERR_INVALID_ARG;
  std::vector<uint8_t> buf(n + 2);
  buf[0] = (uint8_t)(mem >> 8); buf[1] = (uint8_t)mem;
  if (n) std::memcpy(buf.data() + 2, d, n);
  return xfer(static_cast<BusDev*>(dev)->addr, buf.data(), buf.size(), nullptr, 0);
}

// ---- legacy driver/i2c.h -------------------------------------------------------
extern "C" esp_err_t i2c_param_config(i2c_port_t, const i2c_config_t*) { return ESP_OK; }
extern "C" esp_err_t i2c_driver_install(i2c_port_t, i2c_mode_t, size_t, size_t, int) { return ESP_OK; }
extern "C" esp_err_t i2c_driver_delete(i2c_port_t) { return ESP_OK; }
extern "C" esp_err_t i2c_master_write_to_device(i2c_port_t, uint8_t addr, const uint8_t* d, size_t n, TickType_t) {
  return xfer(addr, d, n, nullptr, 0);
}
extern "C" esp_err_t i2c_master_read_from_device(i2c_port_t, uint8_t addr, uint8_t* d, size_t n, TickType_t) {
  return xfer(addr, nullptr, 0, d, n);
}
extern "C" esp_err_t i2c_master_write_read_device(i2c_port_t, uint8_t addr, const uint8_t* w, size_t wn,
                                                  uint8_t* r, size_t rn, TickType_t) {
  return xfer(addr, w, wn, r, rn);
}
