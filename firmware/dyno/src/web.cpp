#include "web.h"

#include <ArduinoJson.h>
#include <ctype.h>

#include "device.h"
#include "esp_http_server.h"
#include "network.h"
#include "page.h"
#include "update.h"

static const char *running;

static esp_err_t sendJson(httpd_req_t *request, const JsonDocument &message) {
  String text;
  serializeJson(message, text);
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, text.c_str(), text.length());
}

// A name that is rebound to this address must not open the page to a foreign website.
static bool addressedByNumber(httpd_req_t *request) {
  char host[32] = "";
  if (httpd_req_get_hdr_value_str(request, "Host", host, sizeof host) != ESP_OK) return false;
  for (const char *c = host; *c; c++) {
    if (!isdigit((unsigned char)*c) && *c != '.' && *c != ':') return false;
  }
  return true;
}

static esp_err_t sendToAddress(httpd_req_t *request) {
  DeviceSnapshot snapshot;
  deviceRead(snapshot);
  char address[32];
  snprintf(address, sizeof address, "http://%s/", snapshot.wifi ? snapshot.ip : SETUP_ADDRESS);
  httpd_resp_set_status(request, "302 Found");
  httpd_resp_set_hdr(request, "Location", address);
  // iOS takes an answer without content for a broken WLAN instead of one to sign in to.
  return httpd_resp_sendstr(request, address);
}

// In the setup WLAN every name leads here, so that a phone opens the page by itself.
static esp_err_t getOther(httpd_req_t *request, httpd_err_code_t) { return sendToAddress(request); }

static esp_err_t getPage(httpd_req_t *request) {
  if (!addressedByNumber(request)) return sendToAddress(request);
  httpd_resp_set_type(request, "text/html; charset=utf-8");
  return httpd_resp_send(request, PAGE, sizeof PAGE - 1);
}

static esp_err_t getStatus(httpd_req_t *request) {
  if (!addressedByNumber(request)) return httpd_resp_send_err(request, HTTPD_403_FORBIDDEN, "use the address");
  DeviceSnapshot snapshot;
  deviceRead(snapshot);
  JsonDocument message;
  message["version"] = running;
  message["ssid"] = snapshot.ssid;
  message["wifi"] = snapshot.wifi;
  message["turned"] = snapshot.turned;
  message["panel"] = (int)snapshot.choice;
  message["found"] = snapshot.panel;
  message["mirrored"] = snapshot.mirrored;
  message["inverted"] = snapshot.inverted;
  message["brightness"] = snapshot.brightness;
  message["style"] = snapshot.style == Style::Dial ? "dial" : "curve";
  message["roller"] = serialized(String(snapshot.gauge.roller, 2));
  message["slits"] = snapshot.gauge.slits;
  updateDescribe(message.as<JsonObject>());
  return sendJson(request, message);
}

// Only a request a foreign website cannot send without a preflight.
static bool posted(httpd_req_t *request, JsonDocument &message) {
  char type[32] = "";
  httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof type);
  char body[640];
  bool parsed = false;
  if (addressedByNumber(request) && strcmp(type, "application/json") == 0 && request->content_len < sizeof body) {
    size_t length = 0;
    while (length < request->content_len) {
      int received = httpd_req_recv(request, body + length, request->content_len - length);
      if (received <= 0) break;
      length += received;
    }
    parsed = length == request->content_len && !deserializeJson(message, body, length);
  }
  if (!parsed) httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "bad request");
  return parsed;
}

static esp_err_t refuse(httpd_req_t *request) {
  return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "not possible");
}

static esp_err_t postConfig(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Config;
  strlcpy(action.ssid, message["ssid"] | "", sizeof action.ssid);
  strlcpy(action.password, message["password"] | "", sizeof action.password);
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

static float within(float value, float least, float most) { return value >= least && value <= most ? value : -1; }
static int8_t given(JsonVariantConst value) { return value.is<bool>() ? value.as<bool>() : -1; }

static esp_err_t postSettings(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Settings;
  action.turned = given(message["turned"]);
  action.mirrored = given(message["mirrored"]);
  action.inverted = given(message["inverted"]);
  action.panel = within(message["panel"] | -1, 0, 2);
  action.brightness = within(message["brightness"] | -1, BRIGHTNESS_MIN, BRIGHTNESS_MAX);
  const char *style = message["style"] | "";
  action.style = strcmp(style, "curve") == 0 ? 0 : strcmp(style, "dial") == 0 ? 1 : -1;
  action.roller = within(message["roller"] | -1.0f, ROLLER_MIN, ROLLER_MAX);
  action.slits = within(message["slits"] | -1, SLITS_MIN, SLITS_MAX);
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

static esp_err_t postScan(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  String networks = deviceScan();
  if (networks.isEmpty()) {
    httpd_resp_set_status(request, "409 Conflict");
    return httpd_resp_sendstr(request, "busy");
  }
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, networks.c_str(), networks.length());
}

static esp_err_t postUpdate(httpd_req_t *request) {
  JsonDocument message;
  if (!posted(request, message)) return ESP_FAIL;
  DeviceAction action = {};
  action.kind = ActionKind::Update;
  if (!devicePost(action)) return refuse(request);
  return httpd_resp_sendstr(request, "ok");
}

void webBegin(const char *version) {
  running = version;
  httpd_config_t options = HTTPD_DEFAULT_CONFIG();
  options.max_open_sockets = 5;
  options.lru_purge_enable = true;
  options.stack_size = 6144;
  // The other core counts the pulses.
  options.core_id = 0;
  httpd_handle_t server;
  if (httpd_start(&server, &options) != ESP_OK) return;
  const httpd_uri_t routes[] = {
      {"/", HTTP_GET, getPage, NULL},
      {"/status", HTTP_GET, getStatus, NULL},
      {"/config", HTTP_POST, postConfig, NULL},
      {"/settings", HTTP_POST, postSettings, NULL},
      {"/scan", HTTP_POST, postScan, NULL},
      {"/update", HTTP_POST, postUpdate, NULL},
  };
  for (const httpd_uri_t &route : routes) httpd_register_uri_handler(server, &route);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, getOther);
}
