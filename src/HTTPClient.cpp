#include <HTTPClient.h>

#include <curl/curl.h>
#include <algorithm>
#include <mutex>

#include <WiFi.h>

#include "DasSim.h"

namespace dassim { long long offForSeconds(); }  // clock.cpp

namespace {
// With --off-for, the pretend world runs ahead of the Mac, so web servers'
// Date headers have to move with it.
void shiftDate(std::string& date, long long by) {
  tm t{};
  if (!by || !strptime(date.c_str(), "%a, %d %b %Y %H:%M:%S", &t)) return;
  time_t s = timegm(&t) + (time_t)by;
  gmtime_r(&s, &t);
  char buf[40];
  strftime(buf, sizeof buf, "%a, %d %b %Y %H:%M:%S GMT", &t);
  date = buf;
}
std::once_flag g_curlInit;
std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
size_t onBody(char* p, size_t sz, size_t n, void* ud) { static_cast<std::string*>(ud)->append(p, sz * n); return sz * n; }
size_t onHeader(char* p, size_t sz, size_t n, void* ud) {
  std::string line(p, sz * n);
  auto* m = static_cast<std::map<std::string, std::string>*>(ud);
  if (line.rfind("HTTP/", 0) == 0) { m->clear(); return sz * n; }  // new response (redirect)
  auto colon = line.find(':');
  if (colon != std::string::npos) {
    std::string v = line.substr(colon + 1);
    while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(0, 1);
    while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
    (*m)[lower(line.substr(0, colon))] = v;
  }
  return sz * n;
}

// Memory stream over the response body for getStream().
class BodyStream : public WiFiClient {
 public:
  void reset(const std::string* b) { body_ = b; pos_ = 0; }
  int available() override { return body_ ? (int)(body_->size() - pos_) : 0; }
  int read() override { return available() ? (uint8_t)(*body_)[pos_++] : -1; }
  int peek() override { return available() ? (uint8_t)(*body_)[pos_] : -1; }
  uint8_t connected() override { return available() > 0; }
  void stop() override { body_ = nullptr; }
 private:
  const std::string* body_ = nullptr;
  size_t pos_ = 0;
};
thread_local BodyStream t_stream;
}  // namespace

void HTTPClient::addHeader(const String& name, const String& value, bool first, bool replace) {
  std::string n = name.c_str();
  if (replace)
    reqHeaders_.erase(std::remove_if(reqHeaders_.begin(), reqHeaders_.end(),
                                     [&](auto& h) { return lower(h.first) == lower(n); }),
                      reqHeaders_.end());
  if (first) reqHeaders_.insert(reqHeaders_.begin(), {n, value.c_str()});
  else reqHeaders_.push_back({n, value.c_str()});
}
void HTTPClient::collectHeaders(const char* keys[], size_t count) {
  collect_.clear();
  for (size_t i = 0; i < count; ++i) collect_.push_back(lower(keys[i]));
}
String HTTPClient::header(const char* name) {
  auto it = respHeaders_.find(lower(name));
  return it == respHeaders_.end() ? String() : String(it->second);
}
bool HTTPClient::hasHeader(const char* name) { return respHeaders_.count(lower(name)) > 0; }

int HTTPClient::sendRequest(const char* method, const uint8_t* payload, size_t size) {
  body_.clear();
  respHeaders_.clear();
  // Like the watch: no network joined, no request.
  if (WiFi.status() != WL_CONNECTED) return code_ = HTTPC_ERROR_CONNECTION_REFUSED;
  std::call_once(g_curlInit, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
  CURL* c = curl_easy_init();
  if (!c) return code_ = HTTPC_ERROR_TOO_LESS_RAM;
  curl_slist* hdrs = nullptr;
  for (auto& h : reqHeaders_) hdrs = curl_slist_append(hdrs, (h.first + ": " + h.second).c_str());
  curl_easy_setopt(c, CURLOPT_URL, url_.c_str());
  curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
  if (payload && size) {
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, payload);
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)size);
  }
  curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
  curl_easy_setopt(c, CURLOPT_USERAGENT, userAgent_.c_str());
  if (!auth_.empty()) curl_easy_setopt(c, CURLOPT_USERPWD, auth_.c_str());
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, follow_ ? 1L : 0L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, (long)connectTimeoutMs_);
  curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, (long)std::max<int>(timeoutMs_, connectTimeoutMs_) * 2);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onBody);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &body_);
  curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, onHeader);
  curl_easy_setopt(c, CURLOPT_HEADERDATA, &respHeaders_);
  curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");  // let curl handle gzip
  CURLcode r = curl_easy_perform(c);
  long status = 0;
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
  curl_slist_free_all(hdrs);
  curl_easy_cleanup(c);
  if (r == CURLE_OPERATION_TIMEDOUT) return code_ = HTTPC_ERROR_READ_TIMEOUT;
  if (r != CURLE_OK) return code_ = HTTPC_ERROR_CONNECTION_REFUSED;
  // The ESP32 client only keeps headers you asked for with collectHeaders().
  for (auto it = respHeaders_.begin(); it != respHeaders_.end();)
    it = std::find(collect_.begin(), collect_.end(), it->first) == collect_.end() ? respHeaders_.erase(it) : std::next(it);
  auto date = respHeaders_.find("date");
  if (date != respHeaders_.end()) shiftDate(date->second, dassim::offForSeconds());
  return code_ = (int)status;
}

WiFiClient& HTTPClient::getStream() { t_stream.reset(&body_); return t_stream; }

String HTTPClient::errorToString(int e) {
  switch (e) {
    case HTTPC_ERROR_CONNECTION_REFUSED: return "connection refused";
    case HTTPC_ERROR_SEND_HEADER_FAILED: return "send header failed";
    case HTTPC_ERROR_SEND_PAYLOAD_FAILED: return "send payload failed";
    case HTTPC_ERROR_NOT_CONNECTED: return "not connected";
    case HTTPC_ERROR_CONNECTION_LOST: return "connection lost";
    case HTTPC_ERROR_NO_STREAM: return "no stream";
    case HTTPC_ERROR_NO_HTTP_SERVER: return "no HTTP server";
    case HTTPC_ERROR_TOO_LESS_RAM: return "too less ram";
    case HTTPC_ERROR_ENCODING: return "Transfer-Encoding not supported";
    case HTTPC_ERROR_STREAM_WRITE: return "Stream write error";
    case HTTPC_ERROR_READ_TIMEOUT: return "read Timeout";
    default: return String();
  }
}
