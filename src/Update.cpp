// Firmware updates and the two firmware slots, pretended. See Update.h.
#include "Update.h"

#include <CommonCrypto/CommonDigest.h>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <sys/stat.h>
#include "DasSim.h"
#include "esp_ota_ops.h"

namespace {
constexpr size_t kSlot = 0x640000;  // default_16MB.csv
bool g_trialOver = false;
}  // namespace

UpdateClass Update;

bool UpdateClass::fail(uint8_t error) {
  abort();
  error_ = error;
  return false;
}

bool UpdateClass::begin(size_t size) {
  abort();
  error_ = UPDATE_ERROR_OK;
  if (size == 0) return fail(UPDATE_ERROR_SIZE);
  if (size > kSlot) return fail(UPDATE_ERROR_SPACE);
  size_ = size;
  return true;
}

bool UpdateClass::setSHA256(const char* expected) {
  if (!size_ || !expected || std::strlen(expected) != 64) return false;
  sha256_ = expected;
  return true;
}

size_t UpdateClass::write(uint8_t* data, size_t len) {
  if (!size_ || hasError()) return 0;
  if (len > remaining()) { fail(UPDATE_ERROR_SPACE); return 0; }
  if (data_.empty() && len && data[0] != 0xE9) { fail(UPDATE_ERROR_MAGIC_BYTE); return 0; }
  data_.append((const char*)data, len);
  return len;
}

bool UpdateClass::end(bool evenIfRemaining) {
  if (hasError() || !size_) return false;
  if (!isFinished() && !evenIfRemaining) return fail(UPDATE_ERROR_ABORT);
  if (!sha256_.empty()) {
    unsigned char sum[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data_.data(), (CC_LONG)data_.size(), sum);
    char hex[2 * sizeof sum + 1];
    for (size_t i = 0; i < sizeof sum; ++i) std::snprintf(hex + 2 * i, 3, "%02x", sum[i]);
    if (strcasecmp(hex, sha256_.c_str())) return fail(UPDATE_ERROR_SHA256);
  }
  const std::string dir = dassim::dataDir() + "/ota", path = dir + "/firmware.bin";
  ::mkdir(dassim::dataDir().c_str(), 0755);
  ::mkdir(dir.c_str(), 0755);
  FILE* f = std::fopen(path.c_str(), "wb");
  const bool ok = f && std::fwrite(data_.data(), 1, data_.size(), f) == data_.size();
  if (f) std::fclose(f);
  if (!ok) return fail(UPDATE_ERROR_WRITE);
  std::printf("[DasSim] update of %zu bytes saved as %s (it can't run on the Mac)\n", data_.size(), path.c_str());
  size_ = 0;
  data_.clear();
  return true;
}

void UpdateClass::abort() {
  error_ = size_ ? UPDATE_ERROR_ABORT : error_;
  size_ = 0;
  data_.clear();
  sha256_.clear();
}

const char* UpdateClass::errorString() const {
  switch (error_) {
    case UPDATE_ERROR_OK: return "No Error";
    case UPDATE_ERROR_WRITE: return "Flash Write Failed";
    case UPDATE_ERROR_SPACE: return "Not Enough Space";
    case UPDATE_ERROR_SIZE: return "Bad Size Given";
    case UPDATE_ERROR_MAGIC_BYTE: return "Wrong Magic Byte";
    case UPDATE_ERROR_ABORT: return "Aborted";
    case UPDATE_ERROR_SHA256: return "SHA256 Check Failed";
    default: return "UNKNOWN";
  }
}

extern "C" {
const esp_partition_t* esp_ota_get_running_partition(void) {
  static const esp_partition_t slot = {0x10000, (uint32_t)kSlot, "app0"};
  return &slot;
}
// DASSIM_OTA_TRIAL=1 plays the first start of a freshly installed version.
esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* state) {
  const char* trial = std::getenv("DASSIM_OTA_TRIAL");
  *state = trial && *trial == '1' && !g_trialOver ? ESP_OTA_IMG_PENDING_VERIFY : ESP_OTA_IMG_VALID;
  return ESP_OK;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) {
  g_trialOver = true;
  return ESP_OK;
}
}
