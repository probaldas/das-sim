// HTTPClient for the Mac (DasSim), built on libcurl (ships with macOS).
// Requests really go out over the Mac's network, so APIs, weather, time zone
// lookups etc. behave as they would on the watch. With Wi-Fi "off" in the sim
// (W key, or --offline) requests fail the way they would on the watch.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "WString.h"
#include "WiFiClient.h"

#define HTTPCLIENT_DEFAULT_TCP_TIMEOUT 5000
#define HTTPC_ERROR_CONNECTION_REFUSED (-1)
#define HTTPC_ERROR_SEND_HEADER_FAILED (-2)
#define HTTPC_ERROR_SEND_PAYLOAD_FAILED (-3)
#define HTTPC_ERROR_NOT_CONNECTED (-4)
#define HTTPC_ERROR_CONNECTION_LOST (-5)
#define HTTPC_ERROR_NO_STREAM (-6)
#define HTTPC_ERROR_NO_HTTP_SERVER (-7)
#define HTTPC_ERROR_TOO_LESS_RAM (-8)
#define HTTPC_ERROR_ENCODING (-9)
#define HTTPC_ERROR_STREAM_WRITE (-10)
#define HTTPC_ERROR_READ_TIMEOUT (-11)

typedef enum {
  HTTP_CODE_OK = 200, HTTP_CODE_CREATED = 201, HTTP_CODE_NO_CONTENT = 204, HTTP_CODE_MOVED_PERMANENTLY = 301,
  HTTP_CODE_FOUND = 302, HTTP_CODE_NOT_MODIFIED = 304, HTTP_CODE_BAD_REQUEST = 400, HTTP_CODE_UNAUTHORIZED = 401,
  HTTP_CODE_FORBIDDEN = 403, HTTP_CODE_NOT_FOUND = 404, HTTP_CODE_TOO_MANY_REQUESTS = 429,
  HTTP_CODE_INTERNAL_SERVER_ERROR = 500, HTTP_CODE_SERVICE_UNAVAILABLE = 503
} t_http_codes;

typedef enum { HTTPC_DISABLE_FOLLOW_REDIRECTS, HTTPC_STRICT_FOLLOW_REDIRECTS, HTTPC_FORCE_FOLLOW_REDIRECTS } followRedirects_t;

class HTTPClient {
 public:
  HTTPClient() = default;
  ~HTTPClient() { end(); }
  bool begin(const String& url) { url_ = url.c_str(); return !url_.empty(); }
  bool begin(WiFiClient&, const String& url) { return begin(url); }
  bool begin(const String& host, uint16_t port, const String& uri = "/", bool https = false) {
    url_ = std::string(https ? "https://" : "http://") + host.c_str() + ":" + std::to_string(port) + uri.c_str();
    return true;
  }
  bool begin(WiFiClient&, const String& host, uint16_t port, const String& uri = "/", bool https = false) {
    return begin(host, port, uri, https);
  }
  void end() { body_.clear(); respHeaders_.clear(); reqHeaders_.clear(); code_ = 0; }
  void setConnectTimeout(int32_t ms) { connectTimeoutMs_ = ms; }
  void setTimeout(uint16_t ms) { timeoutMs_ = ms; }
  void setUserAgent(const String& ua) { userAgent_ = ua.c_str(); }
  void setAuthorization(const char* user, const char* pass) { auth_ = std::string(user) + ":" + pass; }
  void setFollowRedirects(followRedirects_t f) { follow_ = f != HTTPC_DISABLE_FOLLOW_REDIRECTS; }
  void setReuse(bool) {}
  void useHTTP10(bool) {}
  void addHeader(const String& name, const String& value, bool first = false, bool replace = true);
  void collectHeaders(const char* keys[], size_t count);
  String header(const char* name);
  bool hasHeader(const char* name);
  int headers() { return (int)respHeaders_.size(); }

  int GET() { return sendRequest("GET"); }
  int POST(const String& payload) { return sendRequest("POST", (const uint8_t*)payload.c_str(), payload.length()); }
  int POST(const uint8_t* p, size_t n) { return sendRequest("POST", p, n); }
  int PUT(const String& payload) { return sendRequest("PUT", (const uint8_t*)payload.c_str(), payload.length()); }
  int PATCH(const String& payload) { return sendRequest("PATCH", (const uint8_t*)payload.c_str(), payload.length()); }
  int sendRequest(const char* method, const String& payload) {
    return sendRequest(method, (const uint8_t*)payload.c_str(), payload.length());
  }
  int sendRequest(const char* method, const uint8_t* payload = nullptr, size_t size = 0);

  String getString() { return String(body_); }
  int getSize() { return (int)body_.size(); }
  const std::string& body() const { return body_; }
  int writeToStream(Stream* s) { if (!s) return HTTPC_ERROR_NO_STREAM; s->write((const uint8_t*)body_.data(), body_.size()); return (int)body_.size(); }
  WiFiClient& getStream();
  WiFiClient* getStreamPtr() { return &getStream(); }
  bool connected() { return false; }
  static String errorToString(int error);

 private:
  std::string url_, userAgent_ = "ESP32HTTPClient", auth_;
  std::vector<std::pair<std::string, std::string>> reqHeaders_;
  std::vector<std::string> collect_;
  std::map<std::string, std::string> respHeaders_;  // lower-case names
  std::string body_;
  int code_ = 0;
  int32_t connectTimeoutMs_ = 5000;
  uint16_t timeoutMs_ = HTTPCLIENT_DEFAULT_TCP_TIMEOUT;
  bool follow_ = false;
};
