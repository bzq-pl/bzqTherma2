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
void handleConfigErase();
void handleSaveDevice();
void handleSaveWiFi();
void handleSaveMQTT();
void handleApiDeviceConfig();
void handleApiWifiConfig();
void handleApiMQTTConfig();
void handleTestMQTT();
void handleReset();
void handleNotFound();

void registerCommonRoutes() {
  server.on("/", handleRoot);
  server.on("/config-device", handleConfigDevicePage);
  server.on("/config-wifi", handleConfigWiFiPage);
  server.on("/config-mqtt", handleConfigMQTTPage);
  server.on("/config-erase", handleConfigErase);
  server.on("/save-device", HTTP_POST, handleSaveDevice);
  server.on("/save-wifi", HTTP_POST, handleSaveWiFi);
  server.on("/save-mqtt", HTTP_POST, handleSaveMQTT);
  server.on("/api/device-config", handleApiDeviceConfig);
  server.on("/api/wifi-config", handleApiWifiConfig);
  server.on("/api/mqtt-config", handleApiMQTTConfig);
  server.on("/test-mqtt", HTTP_POST, handleTestMQTT);
  server.on("/reset", handleReset);
  server.serveStatic("/style.css", LittleFS, "/style.css");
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
 
    SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
    if (!SD.begin(SD_SPI_CS_PIN, SPI, 25000000))
      xSDcardFreeSpace = "[sd] no card";
    else{
      xSDcardFreeSpace = String((float)((SD.totalBytes() - SD.usedBytes())/1024/1024),1) + "MB out of total " + String((float)(SD.totalBytes()/1024/1024),1) + "MB";
      Serial.printf("[handleApiDeviceConfig]: total:%lld\nused:%lld\n", SD.totalBytes(), SD.usedBytes());
    }
  #else

  #endif

  String json = "{";
  json += "\"mac\":\"" + WiFi.macAddress() + "\",";
  json += "\"device_name\":\"" + jsonEscape(cfg.device_name) + "\",";
  json += "\"device_id\":" + String(cfg.device_id) + ",";
  json += "\"software_version\":\"" + jsonEscape(VERSION) + "\",";
  json += "\"bat_level\":" + String(M5.Power.getBatteryLevel()) + ",";
  json += "\"bat_state\":\"" + jsonEscape(state) + "\",";
  json += "\"bat_voltage\":" + String(M5.Power.getBatteryVoltage()) + ",";
  json += "\"bat_current\":" + String(M5.Power.getBatteryCurrent()) + ",";
  json += "\"device_uptime\":" + String((unsigned long long)esp_timer_get_time()/1000000) + ",";
  json += "\"device_freemem\":" + String((float)(ESP.getFreeHeap()/1024),1) + ",";
  json += "\"sdcard_freespace\":\"" + xSDcardFreeSpace + "\",";
  json += "\"screen_timeout\":" + String(cfg.device_screen_timeout);
  json += "}";
  Serial.printf("[handleApiDeviceConfig] json: %s\n", json.c_str());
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
  json += "\"number_attempts\":" + String(cfg.mqtt_number_attempts);
  json += "}";
  Serial.printf("mqtt json: %s\n", json.c_str());
  server.send(200, "application/json", json);
}

void handleSaveDevice() {
  cfg.device_name = server.arg("device_name");
  cfg.device_id = server.arg("device_id").toInt();  // device_id is hidden filed on html page where is storred decimal value of device_id_hex
  cfg.device_screen_timeout = server.arg("screen_timeout").toInt();
  saveConfig();
  sendFile("/device-saved.html");
  return;
}

void handleSaveWiFi() {
  if (!server.hasArg("ssid") || server.arg("ssid").length() == 0) {
    server.send(400, "text/plain", "Missing SSID");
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

  cfg.mqtt_server = server.arg("server");
  cfg.mqtt_port = server.arg("port").toInt();
  cfg.mqtt_user = server.arg("user");
  cfg.mqtt_password = server.arg("pwd");
  cfg.mqtt_number_attempts = server.arg("number_attempts").toInt();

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


