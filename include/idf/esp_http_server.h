// esp_http_server for DasSim. Not served yet: httpd_start() fails, so
// firmware takes its "could not start web server" path.
#pragma once
#include <stddef.h>
#include <sys/types.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef void* httpd_handle_t;
typedef enum { HTTP_DELETE = 0, HTTP_GET = 1, HTTP_HEAD = 2, HTTP_POST = 3, HTTP_PUT = 4, HTTP_OPTIONS = 6,
               HTTP_ANY = -1 } httpd_method_t;
typedef enum { HTTPD_500_INTERNAL_SERVER_ERROR = 0, HTTPD_501_METHOD_NOT_IMPLEMENTED, HTTPD_505_VERSION_NOT_SUPPORTED,
               HTTPD_400_BAD_REQUEST, HTTPD_401_UNAUTHORIZED, HTTPD_403_FORBIDDEN, HTTPD_404_NOT_FOUND,
               HTTPD_405_METHOD_NOT_ALLOWED, HTTPD_408_REQ_TIMEOUT, HTTPD_411_LENGTH_REQUIRED,
               HTTPD_413_CONTENT_TOO_LARGE } httpd_err_code_t;
typedef struct httpd_req { httpd_handle_t handle; int method; const char uri[513]; size_t content_len; void* aux; void* user_ctx; void* sess_ctx; void (*free_ctx)(void*); bool ignore_sess_ctx_changes; } httpd_req_t;
typedef bool (*httpd_uri_match_func_t)(const char* reference_uri, const char* uri_to_match, size_t match_upto);
typedef struct { const char* uri; httpd_method_t method; esp_err_t (*handler)(httpd_req_t* r); void* user_ctx; } httpd_uri_t;
typedef struct {
  unsigned task_priority; size_t stack_size; int core_id; uint16_t server_port; uint16_t ctrl_port;
  uint16_t max_open_sockets; uint16_t max_uri_handlers; uint16_t max_resp_headers; uint16_t backlog_conn;
  bool lru_purge_enable; uint16_t recv_wait_timeout; uint16_t send_wait_timeout; void* global_user_ctx;
  void (*global_user_ctx_free_fn)(void*); void* global_transport_ctx; void (*global_transport_ctx_free_fn)(void*);
  bool enable_so_linger; int linger_timeout; bool keep_alive_enable; int keep_alive_idle; int keep_alive_interval;
  int keep_alive_count; void* open_fn; void* close_fn; httpd_uri_match_func_t uri_match_fn;
} httpd_config_t;
#define HTTPD_DEFAULT_CONFIG() { 5, 4096, 0x7fffffff, 80, 32768, 7, 8, 8, 5, false, 5, 5 }
#define HTTPD_RESP_USE_STRLEN -1
#define HTTPD_SOCK_ERR_TIMEOUT -3
esp_err_t httpd_start(httpd_handle_t* handle, const httpd_config_t* config);
esp_err_t httpd_stop(httpd_handle_t handle);
esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t* uri);
bool httpd_uri_match_wildcard(const char* reference_uri, const char* uri_to_match, size_t match_upto);
esp_err_t httpd_resp_send(httpd_req_t* r, const char* buf, ssize_t len);
esp_err_t httpd_resp_sendstr(httpd_req_t* r, const char* str);
esp_err_t httpd_resp_send_chunk(httpd_req_t* r, const char* buf, ssize_t len);
esp_err_t httpd_resp_send_err(httpd_req_t* r, httpd_err_code_t error, const char* msg);
esp_err_t httpd_resp_set_type(httpd_req_t* r, const char* type);
esp_err_t httpd_resp_set_status(httpd_req_t* r, const char* status);
esp_err_t httpd_resp_set_hdr(httpd_req_t* r, const char* field, const char* value);
int httpd_req_recv(httpd_req_t* r, char* buf, size_t len);
size_t httpd_req_get_url_query_len(httpd_req_t* r);
esp_err_t httpd_req_get_url_query_str(httpd_req_t* r, char* buf, size_t len);
esp_err_t httpd_query_key_value(const char* qry, const char* key, char* val, size_t len);
#ifdef __cplusplus
}
#endif
