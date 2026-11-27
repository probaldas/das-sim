// mDNS for the Mac (DasSim). Bonjour is built into macOS, so DasSim registers
// the service for real: it shows up as <name> on the local network
// (http://<name>.local/ points at the Mac once your firmware's web server runs).
#pragma once
#include <cstdint>
#include "WString.h"

class MDNSResponder {
 public:
  bool begin(const char* hostname);
  bool begin(const String& hostname) { return begin(hostname.c_str()); }
  void end();
  bool addService(const char* service, const char* proto, uint16_t port);
  bool addService(const String& s, const String& p, uint16_t port) { return addService(s.c_str(), p.c_str(), port); }
  bool addServiceTxt(const char*, const char*, const char*, const char*) { return true; }
  void setInstanceName(const String& name) { instance_ = name; }
 private:
  String host_, instance_;
};
extern MDNSResponder MDNS;
