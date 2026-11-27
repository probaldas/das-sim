#include <ESPmDNS.h>
#include <dns_sd.h>
#include <arpa/inet.h>
#include <cstdio>
#include <vector>

MDNSResponder MDNS;

namespace { std::vector<DNSServiceRef> g_refs; }

bool MDNSResponder::begin(const char* hostname) {
  host_ = hostname ? hostname : "";
  std::printf("[DasSim] mDNS name \"%s\" (services are advertised by this Mac via Bonjour)\n", host_.c_str());
  return true;
}
void MDNSResponder::end() {
  for (auto r : g_refs) DNSServiceRefDeallocate(r);
  g_refs.clear();
}
bool MDNSResponder::addService(const char* service, const char* proto, uint16_t port) {
  std::string type = std::string("_") + service + "._" + proto;
  DNSServiceRef ref = nullptr;
  const char* name = instance_.length() ? instance_.c_str() : host_.c_str();
  if (DNSServiceRegister(&ref, 0, 0, name, type.c_str(), nullptr, nullptr, htons(port), 0, nullptr, nullptr, nullptr) !=
      kDNSServiceErr_NoError)
    return false;
  g_refs.push_back(ref);
  return true;
}
