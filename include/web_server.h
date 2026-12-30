#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>

#include "web_pages.h"

WebServer server(80);
DNSServer dnsServer;

bool captivePortalActive = false; // true while the AP config portal is running

void handleRoot();
void handleConfigDevicePage();
void handleConfigWiFiPage();
void handleConfigMQTTPage();
void handleConfigHP();
void handleConfigErase();
void handleSDCardPage();
void handleSaveDevice();
void handleSaveHP();
void handleSaveWiFi();
void handleSaveMQTT();
void handleApiDeviceConfig();
void handleApiWifiConfig();
void handleApiMQTTConfig();
void handleApiHPConfig();
void handleApiSDList();
void handleTestMQTT();
void handleReset();
void handleNotFound();

void registerCommonRoutes() {
  server.on("/", handleRoot);
  server.on("/config-device", handleConfigDevicePage);
  server.on("/config-hp", handleConfigHP); // should send /hp-config.html
  server.on("/config-wifi", handleConfigWiFiPage);
  server.on("/config-mqtt", handleConfigMQTTPage);
  server.on("/config-erase", handleConfigErase);
  server.on("/sd-card", handleSDCardPage);
  server.on("/save-device", HTTP_POST, handleSaveDevice);
  server.on("/save-hp", HTTP_POST, handleSaveHP);
  server.on("/save-wifi", HTTP_POST, handleSaveWiFi);
  server.on("/save-mqtt", HTTP_POST, handleSaveMQTT);
  server.on("/api/device-config", handleApiDeviceConfig);
  server.on("/api/wifi-config", handleApiWifiConfig);
  server.on("/api/mqtt-config", handleApiMQTTConfig);
  server.on("/api/hp-config", handleApiHPConfig);
  server.on("/api/sd-list", handleApiSDList);
  server.on("/test-mqtt", HTTP_POST, handleTestMQTT);
  server.on("/reset", handleReset);
  server.serveStatic("/style.css", LittleFS, "/style.css");
  server.serveStatic("/hp", LittleFS, "/hp");
  server.onNotFound(handleNotFound);
}

void handleRoot() {
  // server.send(200, "text/html", mainPage());
  sendFile("/index.html");
}

void handleConfigDevicePage() {
  // server.send(200, "text/html", configDevicePage());
  sendFile("/device-config.html");
}

void handleConfigWiFiPage() {
  // server.send(200, "text/html", configWiFiPage());
  sendFile("/wifi-config.html");
}

void handleConfigMQTTPage() {
  // server.send(200, "text/html", configMQTTPage());
  sendFile("/mqtt-config.html");
}

void handleConfigHP() {
  sendFile("/hp-config.html");
}

void handleSDCardPage() {
  sendFile("/sd-card.html");
}

void handleConfigErase(){
  clearConfig();
  ESP.restart();
}

void handleApiDeviceConfig() {
  auto charging = M5.Power.isCharging();

  const char* state =
      charging == m5::Power_Class::is_charging    ? "charging" :
      charging == m5::Power_Class::is_discharging ? "discharging" : "unknown";

  String xSDcardFreeSpace;    
  #if defined(ARDUINO_M5Stack_Core_Basic_v2_7) || defined(ESP32_With_SD_card)
 
    if (!sdLock()) {
      xSDcardFreeSpace = "[sd] busy";
    } else if (ensureSD()) {
      xSDcardFreeSpace = String((float)((SD.totalBytes() - SD.usedBytes())/1024/1024),1) + "MB out of total " + String((float)(SD.totalBytes()/1024/1024),1) + "MB";
      bzqPrintf(LOG_INFO,"[handleApiDeviceConfig] total:%lld\tused:%lld\n", SD.totalBytes(), SD.usedBytes());
      sdUnlock();
    } else {
      xSDcardFreeSpace = "[sd] no card";
      sdUnlock();
    }
  #else

  #endif

  String json = "{";
  json += "\"mac\":\"" + WiFi.macAddress() + "\",";
  json += "\"device_name\":\"" + jsonEscape(cfg.device_name) + "\",";
  //json += "\"device_id\":" + String(cfg.device_id) + ",";
  json += "\"software_version\":\"" + jsonEscape(VERSION) + "\",";
  json += "\"bat_level\":" + String(M5.Power.getBatteryLevel()) + ",";
  json += "\"bat_state\":\"" + jsonEscape(state) + "\",";
  json += "\"bat_voltage\":" + String(M5.Power.getBatteryVoltage()) + ",";
  json += "\"bat_current\":" + String(M5.Power.getBatteryCurrent()) + ",";
  json += "\"device_uptime\":" + String((int64_t)esp_timer_get_time()/1000000) + ",";
  json += "\"device_freemem\":" + String((float)(ESP.getFreeHeap()/1024),1) + ",";
  json += "\"sdcard_freespace\":\"" + xSDcardFreeSpace + "\",";
  json += "\"screen_timeout\":" + String(cfg.device_screen_timeout);
  json += "}";
  bzqPrintf(LOG_INFO,"[handleApiDeviceConfig] json: %s\n", json.c_str());
  server.send(200, "application/json", json);
}

void handleApiWifiConfig() {
  String json = "{";
  json += "\"ssid\":\"" + jsonEscape(cfg.wifi_ssid) + "\",";
  json += "\"password\":\"" + jsonEscape(cfg.wifi_password) + "\",";
  json += "\"dhcp\":" + String(cfg.wifi_useDHCP ? "true" : "false") + ",";
  json += "\"ip\":\"" + jsonEscape(cfg.wifi_staticIP) + "\",";
  json += "\"gateway\":\"" + jsonEscape(cfg.wifi_gateway) + "\",";
  json += "\"subnet\":\"" + jsonEscape(cfg.wifi_subnet) + "\",";
  json += "\"dns1\":\"" + jsonEscape(cfg.wifi_dns1) + "\",";
  json += "\"dns2\":\"" + jsonEscape(cfg.wifi_dns2) + "\"";
  json += "}";
  bzqPrintf(LOG_INFO,"[handleApiWifiConfig] json: %s\n", json.c_str());
  server.send(200, "application/json", json);
}

void handleApiMQTTConfig() {
  String json = "{";
  json += "\"server\":\"" + jsonEscape(cfg.mqtt_server) + "\",";
  json += "\"port\":" + String(cfg.mqtt_port) + ",";
  json += "\"user\":\"" + jsonEscape(cfg.mqtt_user) + "\",";
  json += "\"pwd\":\"" + jsonEscape(cfg.mqtt_password) + "\",";
  json += "\"topic_sub_reboot\":\"" + jsonEscape(cfg.mqtt_topic_subs_power) + "\",";
  json += "\"topic_sub_config\":\"" + jsonEscape(cfg.mqtt_topic_subs_config) + "\",";
  json += "\"topic_pub_lastwill\":\"" + jsonEscape(cfg.mqtt_topic_lastwill) + "\",";
  json += "\"topic_pub_readings\":\"" + jsonEscape(cfg.mqtt_topic_publ_reading) + "\",";
  json += "\"topic_pub_config\":\"" + jsonEscape(cfg.mqtt_topic_publ_conf) + "\",";
  json += "\"frequency\":" + String(cfg.mqtt_frequency) + "";
  json += "}";
  bzqPrintf(LOG_INFO,"[handleApiMQTTConfig] json: %s\n", json.c_str());
  server.send(200, "application/json", json);
}

void handleApiHPConfig() {
  String json = "{";
  json += "\"hp_device_id\":\"" + jsonEscape(cfg.hp_device_id) + "\",";
  json += "\"rxPin\":" + String(cfg.hp_rxPin) + ",";
  json += "\"txPin\":" + String(cfg.hp_txPin) + ",";
  json += "\"frequency\":" + String(cfg.hp_frequency) + ",";
  json += "\"qry_retry\":" + String(cfg.hp_query_rerty) + ",";
  json += "\"model\":\"" + jsonEscape(cfg.hp_model) + "\",";
  json += "\"keys\":[";
  if (!cfg.hp_keys.empty())
    for (size_t i = 0; i < cfg.hp_keys.size(); i++) {
    json += cfg.hp_keys[i];
    if (i < cfg.hp_keys.size() - 1) 
      json += ",";
  }
  json += "]";
  json += "}";
  bzqPrintf(LOG_INFO,"[handleApiHPConfig] json: %s\n", json.c_str());
  server.send(200, "application/json", json);
}

// GET /api/sd-list?path=/some/folder
// {"ok":true,"total":n,"used":n,"entries":[{"name":"..","dir":false,"size":n,"time":n}]}
// Sent in chunks, so a folder with many files does not need one big String in RAM.
void handleApiSDList() {
#if defined(ARDUINO_M5Stack_Core_Basic_v2_7) || defined(ESP32_With_SD_card)
  String path = server.hasArg("path") ? server.arg("path") : String("/");
  if (!path.startsWith("/") || path.indexOf("..") >= 0) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"bad path\"}");
    return;
  }
  if (!sdLock()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"SD card busy\"}");
    return;
  }
  if (!ensureSD()) {
    sdUnlock();
    server.send(200, "application/json", "{\"ok\":false,\"error\":\"no card\"}");
    return;
  }
  File dir = SD.open(path.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    sdUnlock();
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"folder not found\"}");
    return;
  }

  char head[96];
  snprintf(head, sizeof(head), "{\"ok\":true,\"total\":%llu,\"used\":%llu,\"entries\":[",
           (unsigned long long)SD.totalBytes(), (unsigned long long)SD.usedBytes());
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", head);

  String chunk;
  chunk.reserve(1200);
  bool first = true;
  // mountSD() allows only 1 open file: close each entry before opening the next one
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    if (!first) chunk += ",";
    first = false;
    chunk += "{\"name\":\"" + jsonEscape(f.name()) + "\",";
    chunk += "\"dir\":" + String(f.isDirectory() ? "true" : "false") + ",";
    chunk += "\"size\":" + String((unsigned long)f.size()) + ",";
    chunk += "\"time\":" + String((unsigned long)f.getLastWrite()) + "}";
    f.close();
    if (chunk.length() >= 1024) {
      server.sendContent(chunk);
      chunk = "";
    }
  }
  dir.close();
  sdUnlock();

  chunk += "]}";
  server.sendContent(chunk);
  server.sendContent("");          // empty chunk ends the response
#else
  server.send(200, "application/json", "{\"ok\":false,\"error\":\"this board has no SD card support\"}");
#endif
}

void handleSaveDevice() {
  String x_name = server.arg("device_name");
  int x_timeout = server.arg("screen_timeout").toInt();
  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[handleSaveDevice] xCfgMutex ERROR: lock timeout\n");
    server.send(503, "text/plain", "busy");
    return;
  }
  cfg.device_name = x_name;
  cfg.device_screen_timeout = x_timeout;

  cfgUnlock();

  saveConfig();
  sendFile("/device-saved.html");
  return;
}

void handleSaveHP() {
    if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Missing JSON body\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON\"}");
    return;
  }
  bzqPrintf(LOG_INFO,"[handleSaveHP] json: %s\n", server.arg("plain").c_str());
  
  // ---------- 1. read and validate everything; cfg is not touched, no lock held ----------
  if (!doc["hp_device_id"].is<const char*>() || !doc["model"].is<const char*>() ||
      !doc["rxPin"].is<int>() || !doc["txPin"].is<int>() ||
      !doc["frequency"].is<int>() || !doc["qry_retry"].is<int>() ||
      !doc["items"].is<JsonArray>()) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Missing field or wrong type\"}");
    return;
  }

  String x_device_id, x_model;
  int x_rxPin, x_txPin, x_frequency, x_query_retry;
  x_device_id   = doc["hp_device_id"].as<String>();
  x_model       = doc["model"].as<String>();
  x_rxPin       = doc["rxPin"];
  x_txPin       = doc["txPin"];
  x_query_retry = doc["qry_retry"];
  x_frequency   = doc["frequency"];

  std::vector<uint32_t>    x_keys;
  std::vector<structRegister> x_registers;
  std::vector<uint8_t>     x_registryIDs;
  JsonArray keys = doc["items"];
  //JsonVariant keys = doc["items"];
  // x_keys.reserve(items.size());
  // x_registers.reserve(items.size());
  x_keys.reserve(keys.size());
  x_registers.reserve(keys.size());
  for (JsonObject it : keys) {
    long reg  = it["reg"]  | -1;
    long off  = it["off"]  | -1;
    long conv = it["conv"] | -1;
    long size = it["size"] | -1;
    if (reg < 0 || reg > 255 || off < 0 || off > 255 || conv < 0 || conv > 1023 || size < 1 || size > 15) {
      bzqPrintf(LOG_INFO,"[handleSaveHP] bad register definition: reg=%ld off=%ld conv=%ld size=%ld\n", reg, off, conv, size);
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"Bad register definition\"}");
      return;                                   // nothing has been changed
    }
    structRegister r{};
    r.registerID = (uint8_t)reg;
    r.offset     = (uint8_t)off;
    r.convid     = (uint16_t)conv;
    r.size       = (uint8_t)size;
    r.label      = it["label"] | "";
    x_registers.push_back(r);
    x_keys.push_back(regKey(reg, off, conv, size));
    if (std::find(x_registryIDs.begin(), x_registryIDs.end(), r.registerID) == x_registryIDs.end())
      x_registryIDs.push_back(r.registerID);
  }
  
  // ---------- 2. one short locked block: swap everything in ----------
  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[handleSaveHP] xCfgMutex ERROR: lock timeout\n");
    server.send(503, "text/plain", "busy");
    return;
  }

  cfg.hp_device_id   = std::move(x_device_id); // this is better version of cfg.hp_device_id = x_device_id;
  cfg.hp_model       = std::move(x_model);     // this is better version of cfg.hp_model = x_model;
  cfg.hp_rxPin       = x_rxPin;
  cfg.hp_txPin       = x_txPin;
  cfg.hp_frequency   = x_frequency;
  cfg.hp_query_rerty = x_query_retry;
  cfg.hp_keys        = std::move(x_keys);
  hp_registers       = std::move(x_registers);
  registryIDs        = std::move(x_registryIDs);

  cfgUnlock();

  saveConfig();
  sendFile("/hp-saved.html");
  return; 
  
}

void handleSaveWiFi() {
  if (!server.hasArg("ssid") || server.arg("ssid").length() == 0) {
    server.send(400, "text/plain", "Missing SSID");
    return;
  }
  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[handleSaveWiFi] xCfgMutex ERROR: lock timeout\n");
    server.send(503, "text/plain", "busy");
    return;
  }

  cfg.wifi_ssid = server.arg("ssid");
  cfg.wifi_password = server.arg("password");
  cfg.wifi_useDHCP = (server.arg("mode") != "static");

  if (!cfg.wifi_useDHCP) {
    cfg.wifi_staticIP = server.arg("ip");
    cfg.wifi_gateway  = server.arg("gateway");
    cfg.wifi_subnet   = server.arg("subnet");
    cfg.wifi_dns1     = server.arg("dns1");
    cfg.wifi_dns2     = server.arg("dns2");
  } else {
    cfg.wifi_staticIP = "";
    cfg.wifi_gateway  = "";
    cfg.wifi_subnet   = "";
    cfg.wifi_dns1     = "";
    cfg.wifi_dns2     = "";
  }
  cfgUnlock();

  saveConfig();
  sendFile("/wifi-saved.html");
  connectWiFi();
}

void handleSaveMQTT() {
  if (!server.hasArg("server") || server.arg("server").length() == 0) {
    server.send(400, "text/plain", "Missing Server address");
    return;
  }

  if (!server.hasArg("port") || server.arg("port").length() == 0) {
    server.send(400, "text/plain", "Missing Server port number");
    return;
  }

  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[handleSaveMQTT] xCfgMutex lock timeout\n");
    server.send(503, "text/plain", "busy");
    return;
  }

  cfg.mqtt_server = server.arg("server");
  cfg.mqtt_port = server.arg("port").toInt();
  cfg.mqtt_user = server.arg("user");
  cfg.mqtt_password = server.arg("pwd");
  cfg.mqtt_frequency = server.arg("frequency").toInt();

  cfgUnlock();

  saveConfig();
  sendFile("/mqtt-saved.html");
  mqttReconnect(1);
  
}

void handleTestMQTT() {
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Missing JSON body\"}");
    return;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON\"}");
    return;
  }

  String host = doc["server"] | "";
  int port    = doc["port"] | 1883;
  String user = doc["user"] | "";
  String pwd  = doc["pwd"] | "";

  JsonDocument out;  

  if (host.length() == 0 || port < 1 || port > 65535) {
    out["ok"] = false;
    out["error"] = "Missing server address or invalid port";
  } else {
    WiFiClient plain;
    PubSubClient test(plain);
    test.setServer(host.c_str(), (uint16_t)port);
    test.setSocketTimeout(10);                       // seconds
    bool ok = user.length()
                ? test.connect("MQTT-test", user.c_str(), pwd.c_str())
                : test.connect("MQTT-test");

    out["ok"] = ok;
    if (ok) {
      test.disconnect();
    } else {
      // PubSubClient state codes: -4 timeout, -2 connect failed, 4 bad credentials, 5 unauthorized
      int st = test.state();
      out["error"] = (st == MQTT_CONNECT_FAILED || st == MQTT_CONNECTION_TIMEOUT) ? "broker unreachable"
                   : (st == MQTT_CONNECT_BAD_CREDENTIALS || st == MQTT_CONNECT_UNAUTHORIZED)   ? "wrong user or password"
                                            : "connection refused";
    }
  }

  String json;
  serializeJson(out, json);
  server.send(200, "application/json", json);
}

void handleReset() {
  clearConfig();
  server.send(200, "text/html", "<html><body><h3>Settings cleared. Rebooting...</h3></body></html>");
  delay(1500);
  ESP.restart();
}

void handleNotFound() {
  if (captivePortalActive) {
    // Any unknown URL (including the OS's captive-portal probe URLs)
    // gets redirected to the WiFi setup page. Combined with the DNS
    // server answering every lookup with our IP, this is what makes
    // phones/laptops automatically pop the setup page.
    server.sendHeader("Location", "http://" + apIP.toString() + "/config-wifi", true);
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Not found");
}


