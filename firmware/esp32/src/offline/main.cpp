#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <mutex>

#include "drawing_bundle.h"
#include "gamepad_web.h"
#include "runner.h"
#include "script.h"
#include "web_page.h"

namespace {
constexpr int kBootPin = 0;
constexpr uint32_t kLongPressMs = 3000;
constexpr uint32_t kWifiTimeoutMs = 15000;
constexpr char kJobDirectory[] = "/jobs";
constexpr char kIncomingFile[] = "/incoming.txt";
constexpr char kKeyHeader[] = "X-FriendMaker-Key";

WebServer server(80);
Preferences preferences;
String accessKey;
String selected;
std::mutex jobMutex;
bool bootTaskReady = false;
bool storageReady = false;
bool preferencesReady = false;
bool hotspot = false;
bool hotspotKeyChanged = false;
uint32_t hotspotKeyChangedAt = 0;
bool connected = false;
bool connecting = false;
uint32_t wifiChangedAt;
String hotspotName;

File incoming;
String incomingName;
String uploadError;
bool uploadComplete = false;

String jsonString(const String &value) {
  String escaped = "\"";
  for (unsigned i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (c == '"' || c == '\\') escaped += '\\';
    if (static_cast<unsigned char>(c) >= 0x20) escaped += c;
  }
  return escaped + "\"";
}

void json(int code, const String &body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

void error(int code, const String &message) {
  json(code, String("{\"error\":") + jsonString(message) + "}");
}

bool validAccessKey(const String &key) {
  if (key.length() < 8 || key.length() > 32) return false;
  for (unsigned i = 0; i < key.length(); ++i) {
    const char c = key[i];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
          (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return false;
  }
  return true;
}

bool authorized() {
  return !accessKey.isEmpty() && server.header(kKeyHeader) == accessKey;
}

bool checkAccess() {
  if (authorized()) return true;
  error(401, "Incorrect device key.");
  return false;
}

bool validName(const String &name) {
  if (name.length() <= 4 || name.length() > 48 || !name.endsWith(".txt") || name.startsWith(".")) {
    return false;
  }
  for (unsigned i = 0; i < name.length(); ++i) {
    const char c = name[i];
    if (static_cast<unsigned char>(c) < 0x20 || c == '/' || c == '\\' || c == '"') return false;
  }
  return true;
}

String jobPath(const String &name) {
  return String(kJobDirectory) + "/" + name;
}

bool choose(const String &name) {
  if (selected == name) return true;
  if (!name.isEmpty() && preferences.putString("job", name) != name.length()) return false;
  if (name.isEmpty() && preferences.isKey("job") && !preferences.remove("job")) return false;
  selected = name;
  return true;
}

bool startJob() {
  const std::lock_guard<std::mutex> lock(jobMutex);
  return storageReady && validName(selected) && LittleFS.exists(jobPath(selected)) &&
      Runner::start(jobPath(selected));
}

void status() {
  if (!checkAccess()) return;
  const auto state = Runner::status();
  String body = String("{\"state\":") + jsonString(Runner::stateName(state.state)) +
      ",\"message\":" + jsonString(state.message) +
      ",\"completed\":" + state.completed + ",\"total\":" + state.total +
      ",\"usb\":" + (Runner::online() ? "true" : "false") +
      ",\"storage\":" + (storageReady ? "true" : "false") +
      ",\"selected\":" + jsonString(selected) +
      ",\"ip\":" + jsonString(connected ? WiFi.localIP().toString() : "") + "}";
  json(200, body);
}

void listJobs() {
  if (!checkAccess()) return;
  File directory = storageReady ? LittleFS.open(kJobDirectory) : File();
  String body = "[";
  if (directory) {
    for (File file = directory.openNextFile(); file; file = directory.openNextFile()) {
      String name = file.name();
      name = name.substring(name.lastIndexOf('/') + 1);
      if (!file.isDirectory() && validName(name)) {
        if (body.length() > 1) body += ',';
        body += jsonString(name);
      }
    }
  }
  json(200, body + "]");
}

void handleJob() {
  if (!checkAccess()) return;
  const std::lock_guard<std::mutex> lock(jobMutex);
  if (Runner::busy()) return error(409, "Stop the current drawing first.");
  const String name = server.arg("name");
  if (!storageReady || !validName(name) || !LittleFS.exists(jobPath(name))) {
    return error(404, "Drawing not found.");
  }
  if (server.uri() == "/api/select") {
    if (!choose(name)) return error(500, "Could not save the selected drawing.");
  } else {
    if (selected == name && !choose("")) return error(500, "Could not clear the selected drawing.");
    if (!LittleFS.remove(jobPath(name))) return error(500, "Could not delete the drawing.");
  }
  json(200, "{\"ok\":true}");
}

void receiveUpload() {
  HTTPUpload &upload = server.upload();
  switch (upload.status) {
    case UPLOAD_FILE_START: {
      if (incoming) incoming.close();
      uploadError = "";
      uploadComplete = false;
      incomingName = "";
      if (!authorized()) return;
      if (!storageReady) {
        uploadError = "Flash storage is unavailable.";
        return;
      }
      if (Runner::busy()) {
        uploadError = "Stop the current drawing first.";
        return;
      }
      incomingName = upload.filename;
      if (upload.name != "script" || !validName(incomingName)) {
        uploadError = "Use a .txt filename of up to 48 UTF-8 bytes.";
        return;
      }
      // Limit the number of jobs so file lists also fit in RAM.
      if (!LittleFS.exists(jobPath(incomingName))) {
        File directory = LittleFS.open(kJobDirectory);
        unsigned count = 0;
        for (File file = directory.openNextFile(); file; file = directory.openNextFile()) ++count;
        if (count >= 32) {
          uploadError = "The device holds up to 32 drawings. Delete one first.";
          return;
        }
      }
      incoming = LittleFS.open(kIncomingFile, FILE_WRITE);
      if (!incoming) uploadError = "Could not write the upload to Flash.";
      break;
    }
    case UPLOAD_FILE_WRITE:
      if (incoming && uploadError.isEmpty()) {
        if (upload.totalSize + upload.currentSize > kMaxScriptBytes) {
          uploadError = "Drawing exceeds 2 MiB.";
        } else if (incoming.write(upload.buf, upload.currentSize) != upload.currentSize) {
          uploadError = "Flash write failed.";
        }
      }
      break;
    case UPLOAD_FILE_END:
      uploadComplete = bool(incoming);
      if (incoming) incoming.close();
      break;
    case UPLOAD_FILE_ABORTED:
      if (incoming) incoming.close();
      uploadComplete = false;
      if (authorized() && storageReady) LittleFS.remove(kIncomingFile);
      break;
  }
}

void finishUpload() {
  if (!checkAccess()) return;
  if (uploadError.isEmpty() && !uploadComplete) uploadError = "No script received.";
  if (uploadError.isEmpty()) {
    File file = LittleFS.open(kIncomingFile);
    unsigned count = 0;
    uploadError = inspectScript(file, count);
    if (file) file.close();
  }
  if (!uploadError.isEmpty()) {
    if (storageReady) LittleFS.remove(kIncomingFile);
    return error(400, uploadError);
  }
  uploadComplete = false;
  const std::lock_guard<std::mutex> lock(jobMutex);
  if (Runner::busy()) {
    LittleFS.remove(kIncomingFile);
    return error(409, "Stop the current drawing first.");
  }
  if (!LittleFS.rename(kIncomingFile, jobPath(incomingName))) {
    LittleFS.remove(kIncomingFile);
    return error(500, "Could not save the drawing.");
  }
  if (!choose(incomingName)) return error(500, "Drawing saved, but selection could not be saved.");
  json(200, String("{\"name\":") + jsonString(incomingName) + "}");
}

void handleControl() {
  if (!checkAccess()) return;
  const String route = server.uri();
  bool ok = false;
  if (route == "/api/start") ok = startJob();
  if (route == "/api/pause") ok = Runner::pause();
  if (route == "/api/resume") ok = Runner::resume();
  if (route == "/api/stop") ok = Runner::stop();
  if (route == "/api/test") ok = Runner::test(server.arg("button"));
  if (!ok) return error(409, "Action unavailable. Check the drawing selection, USB, and current status.");
  json(200, "{\"ok\":true}");
}

void startHotspot() {
  if (hotspot || accessKey.isEmpty()) return;
  WiFi.mode(WIFI_AP_STA);
  hotspot = WiFi.softAP(hotspotName.c_str(), accessKey.c_str());
  if (hotspot) Serial.printf("Setup hotspot: %s  Address: http://%s\n",
                            hotspotName.c_str(), WiFi.softAPIP().toString().c_str());
}

void connectWifi(const String &ssid, const String &password) {
  WiFi.begin(ssid.c_str(), password.c_str());
  connecting = true;
  connected = false;
  wifiChangedAt = millis();
}

void handleWifi() {
  if (!checkAccess()) return;
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  if (ssid.isEmpty() || ssid.length() > 32 || (password.length() && password.length() < 8) ||
      password.length() > 63) return error(400, "Check the Wi-Fi network name and password.");
  if (!preferencesReady ||
      preferences.putString("pass", password) != password.length() ||
      preferences.putString("ssid", ssid) != ssid.length()) {
    return error(500, "Could not save Wi-Fi settings.");
  }
  json(200, "{\"ok\":true}");
  connectWifi(ssid, password);
}

void handleDeviceKey() {
  if (!checkAccess()) return;
  const String key = server.arg("key");
  if (!validAccessKey(key)) {
    return error(400, "Use 8 to 32 letters, numbers, underscores, or hyphens.");
  }
  if (key == accessKey) return json(200, "{\"ok\":true,\"reconnect\":false}");
  if (!preferencesReady || preferences.putString("key", key) != key.length()) {
    return error(500, "Could not save the device key.");
  }

  const bool reconnect = hotspot && server.client().localIP() == WiFi.softAPIP();
  accessKey = key;
  GamepadWeb::updateKey(key);
  json(200, reconnect ? "{\"ok\":true,\"reconnect\":true}" : "{\"ok\":true,\"reconnect\":false}");
  if (hotspot) {
    hotspotKeyChangedAt = millis();
    hotspotKeyChanged = true;
  }
}

void serviceWifi() {
  const bool hasAddress = WiFi.status() == WL_CONNECTED;
  if (hasAddress != connected) {
    connected = hasAddress;
    connecting = !connected;
    wifiChangedAt = millis();
    if (connected) {
      Serial.printf("Friend Maker: http://%s\n", WiFi.localIP().toString().c_str());
    }
  }
  if (hotspotKeyChanged && millis() - hotspotKeyChangedAt > 500) {
    hotspotKeyChanged = false;
    WiFi.softAPdisconnect(true);
    hotspot = false;
    if (!connected) startHotspot();
  }
  if (!connected && (!connecting || millis() - wifiChangedAt > kWifiTimeoutMs)) startHotspot();
  if (connected && hotspot && millis() - wifiChangedAt > 15000) {
    WiFi.softAPdisconnect(true);
    hotspot = false;
  }
}

void serviceBootKey() {
  static bool sampled = false;
  static bool pressed = false;
  static bool longPress = false;
  static uint32_t changeAt = 0;
  static uint32_t pressedAt = 0;
  const uint32_t now = millis();
  const bool down = digitalRead(kBootPin) == LOW;
  if (down != sampled) {
    sampled = down;
    changeAt = now;
  }
  if (pressed != sampled && now - changeAt >= 30) {
    pressed = sampled;
    if (pressed) {
      pressedAt = now;
      longPress = false;
    } else if (!longPress) {
      if (now - pressedAt >= kLongPressMs) Runner::stop();
      else if (!Runner::pause() && !Runner::resume() && !Runner::busy()) startJob();
    }
  }
  if (pressed && down && !longPress && now - pressedAt >= kLongPressMs) {
    longPress = true;
    Runner::stop();
  }
}

void bootTask(void *) {
  for (;;) {
    serviceBootKey();
    delay(5);
  }
}
}

void setup() {
  pinMode(kBootPin, INPUT_PULLUP);
  Serial.begin(115200);
  preferencesReady = preferences.begin("fm-offline", false);
  Runner::begin(preferencesReady && preferences.getBool("usb-pro", false));
  storageReady = preferencesReady && LittleFS.begin(!preferences.getBool("fs"));
  if (storageReady) {
    if (!preferences.getBool("fs")) preferences.putBool("fs", true);
    LittleFS.remove(kIncomingFile);
    storageReady = LittleFS.exists(kJobDirectory) || LittleFS.mkdir(kJobDirectory);
    const String saved = preferences.getString("job");
    if (validName(saved) && LittleFS.exists(jobPath(saved))) selected = saved;
  }
  accessKey = preferences.getString("key");
  if (!validAccessKey(accessKey)) {
    char key[13];
    snprintf(key, sizeof(key), "%08lx%04x", static_cast<unsigned long>(esp_random()),
             static_cast<unsigned>(esp_random() & 0xffff));
    accessKey = key;
    if (preferencesReady) preferences.putString("key", accessKey);
  }
  String hotspotId = preferences.getString("ap-id");
  if (hotspotId.length() != 4) {
    hotspotId = accessKey.substring(accessKey.length() - 4);
    if (preferencesReady) preferences.putString("ap-id", hotspotId);
  }
  hotspotName = String("FriendMaker-") + hotspotId;
  Serial.printf("Friend Maker S3 offline. Device key and hotspot password: %s\n", accessKey.c_str());

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  const String ssid = preferences.getString("ssid");
  if (!ssid.isEmpty()) connectWifi(ssid, preferences.getString("pass"));
  else startHotspot();

  const char *headers[] = {kKeyHeader};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", kWebPage);
  });
  server.on("/drawing.js", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/javascript; charset=utf-8", kS3DrawingScript, sizeof(kS3DrawingScript) - 1);
  });
  server.on("/api/status", HTTP_GET, status);
  server.on("/api/jobs", HTTP_GET, listJobs);
  server.on("/api/upload", HTTP_POST, finishUpload, receiveUpload);
  server.on("/api/select", HTTP_POST, handleJob);
  server.on("/api/delete", HTTP_POST, handleJob);
  server.on("/api/start", HTTP_POST, handleControl);
  server.on("/api/pause", HTTP_POST, handleControl);
  server.on("/api/resume", HTTP_POST, handleControl);
  server.on("/api/stop", HTTP_POST, handleControl);
  server.on("/api/test", HTTP_POST, handleControl);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/key", HTTP_POST, handleDeviceKey);
  server.begin();
  GamepadWeb::begin(accessKey);
  bootTaskReady = xTaskCreate(bootTask, "boot_button", 3072, nullptr, 2, nullptr) == pdPASS;
}

void loop() {
  if (!bootTaskReady) serviceBootKey();
  serviceWifi();
  server.handleClient();
  if (storageReady && !Runner::busy() && !Runner::manualActive() && (connected || hotspot)) {
    GamepadWeb::serviceTls(connected ? WiFi.localIP() : WiFi.softAPIP());
  }
  const int mode = GamepadWeb::takeModeRequest();
  if (mode >= 0 && preferencesReady && !Runner::busy() && preferences.putBool("usb-pro", mode) == 1) {
    delay(250);
    ESP.restart();
  }
  delay(2);
}
