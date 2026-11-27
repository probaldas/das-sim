// Arduino WebServer for the Mac (DasSim): a small blocking HTTP/1.1 server on
// a real socket. The firmware's pages open in the Mac's browser
// (http://localhost/) and, because it listens on all interfaces, from a phone
// on the same Wi-Fi at the Mac's address.
//
// Port 80 works without root on current macOS. If the port is taken, DasSim
// uses the next free one (8080, 8081, ...) and prints the address.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "FS.h"
#include "WString.h"
#include "WiFiClient.h"

typedef enum { HTTP_ANY = 0, HTTP_GET = 1, HTTP_HEAD = 2, HTTP_POST = 4, HTTP_PUT = 8, HTTP_PATCH = 16,
               HTTP_DELETE = 32, HTTP_OPTIONS = 64 } HTTPMethod;
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
#define HTTP_UPLOAD_BUFLEN 1436
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
#define CONTENT_LENGTH_NOT_SET ((size_t)-2)

struct HTTPUpload {
  HTTPUploadStatus status;
  String filename;
  String name;
  String type;
  size_t totalSize;
  size_t currentSize;
  uint8_t buf[HTTP_UPLOAD_BUFLEN];
};

class WebServer {
 public:
  typedef std::function<void(void)> THandlerFunction;
  explicit WebServer(int port = 80) : port_(port) {}
  ~WebServer() { stop(); }
  void begin();
  void begin(uint16_t port) { port_ = port; begin(); }
  void stop();
  void close() { stop(); }
  void handleClient();
  void enableCORS(bool on = true) { cors_ = on; }
  void enableCrossOrigin(bool on = true) { cors_ = on; }
  void enableDelay(bool) {}

  void on(const String& uri, THandlerFunction fn) { on(uri, HTTP_ANY, fn); }
  void on(const String& uri, HTTPMethod method, THandlerFunction fn) { routes_.push_back({uri.c_str(), method, fn, nullptr}); }
  void on(const String& uri, HTTPMethod method, THandlerFunction fn, THandlerFunction upload) {
    routes_.push_back({uri.c_str(), method, fn, upload});
  }
  void onNotFound(THandlerFunction fn) { notFound_ = fn; }
  void onFileUpload(THandlerFunction fn) { fileUpload_ = fn; }

  // request
  String uri() { return String(uri_); }
  HTTPMethod method() { return method_; }
  String arg(const String& name);
  String arg(int i);
  String argName(int i);
  int args() { return (int)args_.size(); }
  bool hasArg(const String& name);
  String header(const String& name);
  String header(int i);
  String headerName(int i);
  int headers() { return (int)headers_.size(); }
  bool hasHeader(const String& name);
  void collectHeaders(const char* [], size_t) {}  // DasSim keeps all request headers
  String hostHeader() { return header("Host"); }
  HTTPUpload& upload() { return upload_; }
  WiFiClient client() { return client_; }

  // response
  void sendHeader(const String& name, const String& value, bool first = false);
  void setContentLength(size_t len) { contentLength_ = len; }
  void send(int code, const char* type = nullptr, const String& content = String());
  void send(int code, const String& type, const String& content) { send(code, type.c_str(), content); }
  void send(int code, const char* type, const char* content) { send(code, type, String(content)); }
  void send(int code, const char* type, const uint8_t* content, size_t len) { sendRaw(code, type, (const char*)content, len); }
  void send_P(int code, PGM_P type, PGM_P content) { sendRaw(code, type, content, content ? std::strlen(content) : 0); }
  void send_P(int code, PGM_P type, PGM_P content, size_t len) { sendRaw(code, type, content, len); }
  void sendContent(const String& s) { sendContent(s.c_str(), s.length()); }
  void sendContent(const char* s, size_t len);
  void sendContent_P(PGM_P s) { sendContent(s, std::strlen(s)); }
  void sendContent_P(PGM_P s, size_t n) { sendContent(s, n); }
  size_t streamFile(fs::File& file, const String& type, int code = 200);
  bool authenticate(const char*, const char*) { return true; }
  void requestAuthentication() {}
  static String urlDecode(const String& s);

 private:
  struct Route { std::string uri; HTTPMethod method; THandlerFunction fn, upload; };
  bool readRequest(int fd);
  void parseQuery(const std::string& q);
  void parseMultipart(const std::string& body, const std::string& boundary, Route* route);
  void sendRaw(int code, const char* type, const char* data, size_t len);
  void writeHead(int code, const char* type, size_t len);
  void dispatch();

  int port_;
  int listenFd_ = -1;
  bool cors_ = false;
  std::vector<Route> routes_;
  THandlerFunction notFound_, fileUpload_;
  // current request
  WiFiClient client_;
  int fd_ = -1;
  std::string uri_, body_;
  HTTPMethod method_ = HTTP_GET;
  std::vector<std::pair<std::string, std::string>> args_, headers_, respHeaders_;
  HTTPUpload upload_{};
  bool headSent_ = false, chunked_ = false;
  size_t contentLength_ = CONTENT_LENGTH_NOT_SET;
};
