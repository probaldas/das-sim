// DNSServer (captive portal DNS) for the Mac (DasSim): accepted and ignored.
// The Mac's own DNS keeps working; open the portal page at http://localhost/.
#pragma once
#include <cstdint>
#include "IPAddress.h"
#include "WString.h"

enum class DNSReplyCode { NoError = 0, FormError = 1, ServerFailure = 2, NonExistentDomain = 3, NotImplemented = 4,
                          Refused = 5 };
class DNSServer {
 public:
  bool start(uint16_t port, const String& domain, const IPAddress& ip) { (void)port; (void)domain; (void)ip; running_ = true; return true; }
  bool start() { running_ = true; return true; }
  void stop() { running_ = false; }
  void processNextRequest() {}
  void setErrorReplyCode(const DNSReplyCode&) {}
  void setTTL(const uint32_t&) {}
 private:
  bool running_ = false;
};
