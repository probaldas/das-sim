#include <WebServer.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <mutex>
#include <vector>

#include <WiFi.h>

#include "DasSim.h"

uint32_t millis();

namespace dassim {
std::atomic<uint32_t> g_webClientsSeen{0};

// Running servers: the port the firmware asked for (on the watch) and the
// port it really got on the Mac (80 may be taken). Newest last.
namespace {
struct Listening { const WebServer* server; int watchPort, macPort; };
// Never destroyed: firmware's global WebServers stop() in their destructors at exit.
std::mutex& g_serversLock = *new std::mutex;
std::vector<Listening>& g_servers = *new std::vector<Listening>;
}
void noteListening(const WebServer* s, int watchPort, int macPort) {
  std::lock_guard<std::mutex> l(g_serversLock);
  for (auto it = g_servers.begin(); it != g_servers.end(); ++it)
    if (it->server == s) { g_servers.erase(it); break; }
  if (macPort > 0) g_servers.push_back({s, watchPort, macPort});
}
// Where the newest server for a watch port is on the Mac, or -1 (qr_link.cpp).
int webMacPort(int watchPort) {
  std::lock_guard<std::mutex> l(g_serversLock);
  for (auto it = g_servers.rbegin(); it != g_servers.rend(); ++it)
    if (it->watchPort == watchPort) return it->macPort;
  return -1;
}
}  // namespace dassim

namespace {
const char* reason(int code) {
  switch (code) {
    case 200: return "OK"; case 201: return "Created"; case 204: return "No Content";
    case 301: return "Moved Permanently"; case 302: return "Found"; case 303: return "See Other";
    case 304: return "Not Modified"; case 400: return "Bad Request"; case 401: return "Unauthorized";
    case 403: return "Forbidden"; case 404: return "Not Found"; case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large"; case 415: return "Unsupported Media Type";
    case 500: return "Internal Server Error"; case 503: return "Service Unavailable";
    default: return "";
  }
}
std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool sendAll(int fd, const char* p, size_t n) {
  while (n) {
    ssize_t k = ::send(fd, p, n, 0);
    if (k < 0) { if (errno == EINTR || errno == EAGAIN) { usleep(500); continue; } return false; }
    p += k; n -= (size_t)k;
  }
  return true;
}
}  // namespace

String WebServer::urlDecode(const String& in) {
  std::string s = in.c_str(), out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '+') out += ' ';
    else if (s[i] == '%' && i + 2 < s.size()) { out += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
    else out += s[i];
  }
  return String(out);
}

void WebServer::begin() {
  stop();
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
  int port = port_;
  for (int attempt = 0; attempt < 20; ++attempt) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (::bind(fd, (sockaddr*)&a, sizeof a) == 0) break;
    port = (attempt == 0 && port_ < 8080) ? 8080 : port + 1;
    if (attempt == 19) { std::printf("[DasSim] WebServer: no free port near %d\n", port_); ::close(fd); return; }
  }
  ::listen(fd, 8);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  listenFd_ = fd;
  dassim::noteListening(this, port_, port);
  std::printf("[DasSim] web server (port %d on the watch) is at http://localhost%s\n", port_,
              port == 80 ? "/" : (":" + std::to_string(port) + "/").c_str());
  std::fflush(stdout);
}

void WebServer::stop() {
  if (listenFd_ >= 0) { ::close(listenFd_); dassim::noteListening(this, port_, -1); }
  listenFd_ = -1;
}

bool WebServer::readRequest(int fd) {
  std::string data;
  char buf[8192];
  size_t headerEnd = std::string::npos, need = 0;
  uint32_t start = millis();
  while (millis() - start < 5000) {
    pollfd p{fd, POLLIN, 0};
    if (::poll(&p, 1, 100) <= 0) continue;
    ssize_t k = ::recv(fd, buf, sizeof buf, 0);
    if (k <= 0) break;
    data.append(buf, (size_t)k);
    if (headerEnd == std::string::npos) {
      headerEnd = data.find("\r\n\r\n");
      if (headerEnd == std::string::npos) continue;
      std::string head = lower(data.substr(0, headerEnd));
      auto cl = head.find("\ncontent-length:");
      need = cl == std::string::npos ? 0 : (size_t)std::strtoul(head.c_str() + cl + 16, nullptr, 10);
    }
    if (data.size() >= headerEnd + 4 + need) break;
    if (need > 8 * 1024 * 1024) return false;
  }
  if (headerEnd == std::string::npos) return false;

  // Request line + headers
  std::string head = data.substr(0, headerEnd);
  body_ = data.substr(headerEnd + 4);
  size_t eol = head.find("\r\n");
  std::string line = head.substr(0, eol);
  size_t sp1 = line.find(' '), sp2 = line.rfind(' ');
  if (sp1 == std::string::npos || sp2 <= sp1) return false;
  std::string m = line.substr(0, sp1), target = line.substr(sp1 + 1, sp2 - sp1 - 1);
  method_ = m == "GET" ? HTTP_GET : m == "POST" ? HTTP_POST : m == "PUT" ? HTTP_PUT : m == "DELETE" ? HTTP_DELETE
          : m == "PATCH" ? HTTP_PATCH : m == "HEAD" ? HTTP_HEAD : m == "OPTIONS" ? HTTP_OPTIONS : HTTP_ANY;
  headers_.clear();
  size_t pos = eol == std::string::npos ? head.size() : eol + 2;
  while (pos < head.size()) {
    size_t e = head.find("\r\n", pos);
    if (e == std::string::npos) e = head.size();
    std::string h = head.substr(pos, e - pos);
    size_t c = h.find(':');
    if (c != std::string::npos) {
      std::string v = h.substr(c + 1);
      while (!v.empty() && v.front() == ' ') v.erase(0, 1);
      headers_.push_back({h.substr(0, c), v});
    }
    pos = e + 2;
  }
  args_.clear();
  size_t q = target.find('?');
  uri_ = urlDecode(String(target.substr(0, q))).c_str();
  if (q != std::string::npos) parseQuery(target.substr(q + 1));
  return true;
}

void WebServer::parseQuery(const std::string& q) {
  size_t pos = 0;
  while (pos <= q.size()) {
    size_t amp = q.find('&', pos);
    if (amp == std::string::npos) amp = q.size();
    std::string kv = q.substr(pos, amp - pos);
    if (!kv.empty()) {
      size_t eq = kv.find('=');
      std::string k = kv.substr(0, eq), v = eq == std::string::npos ? "" : kv.substr(eq + 1);
      args_.push_back({urlDecode(String(k)).c_str(), urlDecode(String(v)).c_str()});
    }
    pos = amp + 1;
  }
}

// Text fields become args; file fields are fed to the route's upload handler
// in HTTP_UPLOAD_BUFLEN chunks, exactly like the ESP32 WebServer does.
void WebServer::parseMultipart(const std::string& body, const std::string& boundary, Route* route) {
  std::string delim = "--" + boundary;
  size_t pos = body.find(delim);
  while (pos != std::string::npos) {
    pos += delim.size();
    if (body.compare(pos, 2, "--") == 0) break;
    pos += 2;  // CRLF
    size_t hend = body.find("\r\n\r\n", pos);
    if (hend == std::string::npos) break;
    std::string ph = body.substr(pos, hend - pos);
    size_t dataStart = hend + 4;
    size_t next = body.find("\r\n" + delim, dataStart);
    if (next == std::string::npos) break;
    std::string name, filename, ctype;
    std::string lph = lower(ph);
    auto field = [&](const char* key) {
      size_t i = lph.find(key);
      if (i == std::string::npos) return std::string();
      i += std::strlen(key);
      size_t e = ph.find('"', i);
      return ph.substr(i, e - i);
    };
    name = field("name=\"");
    bool isFile = lph.find("filename=\"") != std::string::npos;
    if (isFile) filename = field("filename=\"");
    size_t ct = lph.find("content-type:");
    if (ct != std::string::npos) {
      size_t e = ph.find("\r\n", ct);
      ctype = ph.substr(ct + 13, e == std::string::npos ? std::string::npos : e - ct - 13);
      while (!ctype.empty() && ctype.front() == ' ') ctype.erase(0, 1);
    }
    if (isFile) {
      THandlerFunction up = route && route->upload ? route->upload : fileUpload_;
      upload_ = HTTPUpload{};
      upload_.filename = filename.c_str();
      upload_.name = name.c_str();
      upload_.type = ctype.c_str();
      upload_.status = UPLOAD_FILE_START;
      if (up) up();
      size_t total = next - dataStart;
      for (size_t off = 0; off < total; off += HTTP_UPLOAD_BUFLEN) {
        size_t n = std::min<size_t>(HTTP_UPLOAD_BUFLEN, total - off);
        std::memcpy(upload_.buf, body.data() + dataStart + off, n);
        upload_.currentSize = n;
        upload_.totalSize += n;
        upload_.status = UPLOAD_FILE_WRITE;
        if (up) up();
      }
      upload_.status = UPLOAD_FILE_END;
      upload_.currentSize = 0;
      if (up) up();
    } else {
      args_.push_back({name, body.substr(dataStart, next - dataStart)});
    }
    pos = body.find(delim, next);
  }
}

void WebServer::handleClient() {
  if (listenFd_ < 0) return;
  sockaddr_in peer{};
  socklen_t len = sizeof peer;
  int fd = ::accept(listenFd_, (sockaddr*)&peer, &len);
  if (fd < 0) return;
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
  ++dassim::g_webClientsSeen;
  fd_ = fd;
  client_ = WiFiClient(fd);
  client_.shared_ = std::make_shared<int>(fd);
  if (readRequest(fd)) dispatch();
  client_ = WiFiClient();
  ::close(fd);
  fd_ = -1;
}

void WebServer::dispatch() {
  respHeaders_.clear();
  headSent_ = chunked_ = false;
  contentLength_ = CONTENT_LENGTH_NOT_SET;
  Route* route = nullptr;
  for (auto& r : routes_) {
    if (r.uri == uri_ && (r.method == HTTP_ANY || r.method == method_)) { route = &r; break; }
  }
  std::string ctype = lower(header("Content-Type").c_str());
  if (ctype.rfind("multipart/form-data", 0) == 0) {
    size_t b = ctype.find("boundary=");
    std::string orig = header("Content-Type").c_str();
    if (b != std::string::npos) {
      std::string boundary = orig.substr(b + 9);
      if (!boundary.empty() && boundary.front() == '"') boundary = boundary.substr(1, boundary.size() - 2);
      parseMultipart(body_, boundary, route);
    }
  } else if (ctype.rfind("application/x-www-form-urlencoded", 0) == 0) {
    parseQuery(body_);
  } else if (!body_.empty()) {
    args_.push_back({"plain", body_});  // like the ESP32 WebServer
  }
  if (route && route->fn) route->fn();
  else if (notFound_) notFound_();
  else send(404, "text/plain", "Not found: " + String(uri_));
  if (chunked_) sendAll(fd_, "0\r\n\r\n", 5);
}

String WebServer::arg(const String& name) {
  for (auto& a : args_) if (a.first == name.c_str()) return String(a.second);
  return String();
}
String WebServer::arg(int i) { return i >= 0 && i < (int)args_.size() ? String(args_[i].second) : String(); }
String WebServer::argName(int i) { return i >= 0 && i < (int)args_.size() ? String(args_[i].first) : String(); }
bool WebServer::hasArg(const String& name) {
  for (auto& a : args_) if (a.first == name.c_str()) return true;
  return false;
}
String WebServer::header(const String& name) {
  std::string n = lower(name.c_str());
  for (auto& h : headers_) if (lower(h.first) == n) return String(h.second);
  return String();
}
String WebServer::header(int i) { return i >= 0 && i < (int)headers_.size() ? String(headers_[i].second) : String(); }
String WebServer::headerName(int i) { return i >= 0 && i < (int)headers_.size() ? String(headers_[i].first) : String(); }
bool WebServer::hasHeader(const String& name) { return header(name).length() > 0; }

void WebServer::sendHeader(const String& name, const String& value, bool first) {
  // Captive portals redirect to the hotspot's address (http://192.168.4.1/),
  // which the Mac can't reach: send the browser to this server instead.
  std::string ap = "http://" + std::string(WiFi.softAPIP().toString().c_str());
  std::string v = value.c_str();
  if (lower(name.c_str()) == "location" && v.rfind(ap, 0) == 0 && (v.size() == ap.size() || v[ap.size()] == '/')) {
    int mac = dassim::webMacPort(port_);
    std::string to = "http://localhost" + (mac == 80 || mac <= 0 ? std::string() : ":" + std::to_string(mac));
    String moved((to + v.substr(ap.size())).c_str());
    if (first) respHeaders_.insert(respHeaders_.begin(), {name.c_str(), moved.c_str()});
    else respHeaders_.push_back({name.c_str(), moved.c_str()});
    return;
  }
  if (first) respHeaders_.insert(respHeaders_.begin(), {name.c_str(), value.c_str()});
  else respHeaders_.push_back({name.c_str(), value.c_str()});
}

void WebServer::writeHead(int code, const char* type, size_t len) {
  std::string h = "HTTP/1.1 " + std::to_string(code) + " " + reason(code) + "\r\n";
  if (type && *type) h += std::string("Content-Type: ") + type + "\r\n";
  if (len == CONTENT_LENGTH_UNKNOWN) { h += "Transfer-Encoding: chunked\r\n"; chunked_ = true; }
  else h += "Content-Length: " + std::to_string(len) + "\r\n";
  if (cors_) h += "Access-Control-Allow-Origin: *\r\n";
  for (auto& r : respHeaders_) h += r.first + ": " + r.second + "\r\n";
  h += "Connection: close\r\n\r\n";
  sendAll(fd_, h.data(), h.size());
  headSent_ = true;
  respHeaders_.clear();
}

void WebServer::sendRaw(int code, const char* type, const char* data, size_t len) {
  if (fd_ < 0) return;
  size_t l = contentLength_ == CONTENT_LENGTH_NOT_SET ? len : contentLength_;
  writeHead(code, type, l);
  if (method_ != HTTP_HEAD && len) sendContent(data, len);
}
void WebServer::send(int code, const char* type, const String& content) { sendRaw(code, type, content.c_str(), content.length()); }

void WebServer::sendContent(const char* s, size_t len) {
  if (fd_ < 0 || !len) return;
  if (chunked_) {
    char hdr[16];
    int n = std::snprintf(hdr, sizeof hdr, "%zx\r\n", len);
    sendAll(fd_, hdr, (size_t)n);
    sendAll(fd_, s, len);
    sendAll(fd_, "\r\n", 2);
  } else {
    sendAll(fd_, s, len);
  }
}

size_t WebServer::streamFile(fs::File& file, const String& type, int code) {
  size_t size = file.size();
  writeHead(code, type.c_str(), size);
  uint8_t buf[4096];
  size_t sent = 0;
  while (sent < size) {
    size_t n = file.read(buf, sizeof buf);
    if (!n) break;
    sendAll(fd_, (const char*)buf, n);
    sent += n;
  }
  return sent;
}
