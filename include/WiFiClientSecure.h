// TLS client (DasSim). HTTPClient handles https through libcurl, which checks
// certificates with the Mac's trust store, so these setters are accepted and
// ignored. Direct socket use over TLS isn't supported.
#pragma once
#include "WiFiClient.h"

class WiFiClientSecure : public WiFiClient {
 public:
  void setInsecure() { insecure_ = true; }
  void setCACert(const char*) {}
  void setCertificate(const char*) {}
  void setPrivateKey(const char*) {}
  void setCACertBundle(const uint8_t*) {}
  void setCACertBundle(const uint8_t*, size_t) {}
  void useBuiltinCACertBundle() {}  // Mac trust store via libcurl
  void setHandshakeTimeout(unsigned long) {}
  void setTimeout(unsigned long) {}
  bool insecure() const { return insecure_; }

 private:
  bool insecure_ = false;
};
typedef WiFiClientSecure NetworkClientSecure;
