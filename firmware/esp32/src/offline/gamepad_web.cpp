#include "gamepad_web.h"

#include <atomic>
#include <esp_http_server.h>
#include <esp_https_server.h>
#include <mutex>
#include <mbedtls/pem.h>

#include "gamepad_page.h"
#include "gamepad_script.h"
#include "gamepad_tls.h"
#include "runner.h"

extern const char kS3LocaleScript[];
extern const size_t kS3LocaleScriptLength;

namespace {
constexpr char kKeyHeader[] = "X-FriendMaker-Key";
std::mutex keyLock;
String accessKey;
std::atomic<uint32_t> keyGeneration{0};
std::atomic<uint32_t> nextSession{1};
std::atomic<int> modeRequest{-1};
httpd_handle_t http = nullptr;
httpd_handle_t https = nullptr;
IPAddress tlsAddress;
uint32_t tlsRetryAt = 0;
uint8_t trustedCa[1024];
size_t trustedCaBytes = 0;

struct Session {
  uint32_t id;
  uint32_t generation = 0;
  const char *last = nullptr;
};

bool validKey(const char *bytes, size_t size) {
  const std::lock_guard<std::mutex> lock(keyLock);
  if (!size || size != accessKey.length()) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < size; ++i) difference |= bytes[i] ^ accessKey[i];
  return difference == 0;
}

void freeSession(void *userdata) {
  auto *session = static_cast<Session *>(userdata);
  Runner::releaseManualInput(session->id);
  delete session;
}

esp_err_t sendPadStatus(httpd_req_t *request, const char *status) {
  char body[68];
  const int size = snprintf(body, sizeof(body), "{\"status\":\"%s\",\"native\":%s}",
                            status, Runner::nativeGamepad() ? "true" : "false");
  httpd_ws_frame_t response = {};
  response.type = HTTPD_WS_TYPE_TEXT;
  response.payload = reinterpret_cast<uint8_t *>(body);
  response.len = size;
  return httpd_ws_send_frame(request, &response);
}

esp_err_t input(httpd_req_t *request) {
  if (request->method == HTTP_GET) {
    if (request->sess_ctx) return ESP_FAIL;
    auto *session = new (std::nothrow) Session;
    if (!session) return ESP_FAIL;
    session->id = nextSession.fetch_add(1);
    request->sess_ctx = session;
    request->free_ctx = freeSession;
    return ESP_OK;
  }

  auto *session = static_cast<Session *>(request->sess_ctx);
  if (!session) return ESP_FAIL;
  httpd_ws_frame_t message = {};
  if (httpd_ws_recv_frame(request, &message, 0) != ESP_OK || message.len > 32 || !message.len) return ESP_FAIL;
  uint8_t buffer[32];
  message.payload = buffer;
  if (httpd_ws_recv_frame(request, &message, sizeof(buffer)) != ESP_OK || message.fragmented) return ESP_FAIL;

  const uint32_t generation = keyGeneration.load();
  GamepadInput pad;
  if (!session->generation) {
    if (message.type != HTTPD_WS_TYPE_TEXT || !validKey(reinterpret_cast<char *>(buffer), message.len)) {
      sendPadStatus(request, "denied");
      return ESP_FAIL;
    }
    session->generation = generation;
  } else {
    if (session->generation != generation) {
      sendPadStatus(request, "denied");
      return ESP_FAIL;
    }
    if (message.type != HTTPD_WS_TYPE_BINARY || !readGamepadFrame(buffer, message.len, pad)) return ESP_FAIL;
  }
  const char *status = !Runner::online() ? "usb" :
      Runner::setManualInput(session->id, pad) ? "ready" : "busy";
  if (session->last && strcmp(status, session->last) == 0) return ESP_OK;
  session->last = status;
  return sendPadStatus(request, status);
}

esp_err_t html(httpd_req_t *request) {
  httpd_resp_set_type(request, "text/html; charset=utf-8");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, kGamepadPage, sizeof(kGamepadPage) - 1);
}

esp_err_t javascript(httpd_req_t *request) {
  httpd_resp_set_type(request, "text/javascript; charset=utf-8");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, kGamepadScript, sizeof(kGamepadScript) - 1);
}

esp_err_t certificate(httpd_req_t *request) {
  const std::lock_guard<std::mutex> lock(keyLock);
  if (!trustedCaBytes) return httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "Certificate is pending");
  httpd_resp_set_type(request, "application/x-x509-ca-cert");
  httpd_resp_set_hdr(request, "Content-Disposition", "attachment; filename=Friend-Maker-S3-CA.cer");
  return httpd_resp_send(request, reinterpret_cast<const char *>(trustedCa), trustedCaBytes);
}

esp_err_t changeMode(httpd_req_t *request) {
  char key[33] = {};
  const size_t size = httpd_req_get_hdr_value_len(request, kKeyHeader);
  if (!size || size >= sizeof(key) ||
      httpd_req_get_hdr_value_str(request, kKeyHeader, key, sizeof(key)) != ESP_OK ||
      !validKey(key, size)) {
    httpd_resp_set_status(request, "401 Unauthorized");
    return httpd_resp_sendstr(request, "Incorrect device key");
  }
  char name[8] = {};
  if (request->content_len >= sizeof(name)) return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid mode");
  size_t read = 0;
  while (read < request->content_len) {
    const int n = httpd_req_recv(request, name + read, request->content_len - read);
    if (n <= 0) return ESP_FAIL;
    read += n;
  }
  if (strcmp(name, "pro") != 0 && strcmp(name, "compat") != 0) {
    return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid mode");
  }
  if (Runner::busy()) {
    httpd_resp_set_status(request, "409 Conflict");
    return httpd_resp_sendstr(request, "Stop the drawing first");
  }
  const esp_err_t result = httpd_resp_sendstr(request, "Restarting");
  if (result == ESP_OK) modeRequest.store(strcmp(name, "pro") == 0);
  return result;
}

void setupRoute(httpd_handle_t server, const char *route, httpd_method_t method,
                esp_err_t (*handler)(httpd_req_t *), bool websocket = false) {
  httpd_uri_t uri = {};
  uri.uri = route;
  uri.method = method;
  uri.handler = handler;
  uri.is_websocket = websocket;
  httpd_register_uri_handler(server, &uri);
}

void registerRoutes(httpd_handle_t server) {
  setupRoute(server, "/", HTTP_GET, html);
  setupRoute(server, "/gamepad", HTTP_GET, html);
  setupRoute(server, "/gamepad.js", HTTP_GET, javascript);
  setupRoute(server, "/locale.js", HTTP_GET, [](httpd_req_t *request) {
    httpd_resp_set_type(request, "text/javascript; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, kS3LocaleScript, kS3LocaleScriptLength);
  });
  setupRoute(server, "/trust.cer", HTTP_GET, certificate);
  setupRoute(server, "/mode", HTTP_POST, changeMode);
  setupRoute(server, "/input", HTTP_GET, input, true);
}
}

void GamepadWeb::begin(const String &key) {
  updateKey(key);
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port = 32767;
  config.max_open_sockets = 4;
  config.recv_wait_timeout = 2;
  config.send_wait_timeout = 2;
  config.lru_purge_enable = true;
  if (httpd_start(&http, &config) == ESP_OK) registerRoutes(http);
}

void GamepadWeb::serviceTls(IPAddress address) {
  if ((https && tlsAddress == address) || (tlsRetryAt && millis() - tlsRetryAt < 30000)) return;
  tlsRetryAt = millis();
  if (https) {
    httpd_ssl_stop(https);
    https = nullptr;
  }
  if (!GamepadTls::prepare(address)) {
    Serial.println("Friend Maker gamepad: could not prepare HTTPS certificate.");
    return;
  }
  mbedtls_pem_context pem;
  mbedtls_pem_init(&pem);
  size_t used = 0;
  if (!mbedtls_pem_read_buffer(&pem, "-----BEGIN CERTIFICATE-----", "-----END CERTIFICATE-----",
                              reinterpret_cast<const uint8_t *>(GamepadTls::ca().c_str()),
                              nullptr, 0, &used) && pem.buflen <= sizeof(trustedCa)) {
    const std::lock_guard<std::mutex> lock(keyLock);
    memcpy(trustedCa, pem.buf, pem.buflen);
    trustedCaBytes = pem.buflen;
  }
  mbedtls_pem_free(&pem);
  const auto &cert = GamepadTls::certificate();
  const auto &key = GamepadTls::privateKey();
  httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
  config.httpd.ctrl_port = 32768;
  config.httpd.max_open_sockets = 3;
  config.httpd.recv_wait_timeout = 3;
  config.httpd.send_wait_timeout = 3;
  config.cacert_pem = reinterpret_cast<const uint8_t *>(cert.c_str());
  config.cacert_len = cert.length() + 1;
  config.prvtkey_pem = reinterpret_cast<const uint8_t *>(key.c_str());
  config.prvtkey_len = key.length() + 1;
  if (httpd_ssl_start(&https, &config) == ESP_OK) {
    tlsAddress = address;
    registerRoutes(https);
  }
}

void GamepadWeb::updateKey(const String &key) {
  const std::lock_guard<std::mutex> lock(keyLock);
  accessKey = key;
  keyGeneration.fetch_add(1);
}

int GamepadWeb::takeModeRequest() { return modeRequest.exchange(-1); }
