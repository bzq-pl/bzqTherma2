#define VERSION "v.01"
#define DEVICE_NAME "bzqTherma2"
#define DEVICE DEVICE_NAME "-" VERSION

const char* MQTTtopicPrefix= "bzqTherma2";
unsigned long long xLastScreenActivated = 0;

/*
pio run -t uploadfs  
*/

#if defined(ARDUINO_M5Stick_C_Plus2) || defined(ARDUINO_M5Stick_C_Plus) || defined(ARDUINO_M5Stick_C) || defined(ARDUINO_M5Stack_Tough) || defined(ARDUINO_M5Stack_Core_Basic_v2_7)
  #include <M5Unified.h>
#else
  #include <Arduino.h>
#endif

#include <ArduinoJson.h>
#include <WiFi.h>
#include <HardwareSerial.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>
#include <ESPping.h>

#if defined(ARDUINO_M5Stack_Core_Basic_v2_7) || defined(ESP32_With_SD_card)
  #include <M5Unified.h>
  #include <SD.h>
  #include <SPI.h>
  #if defined(ARDUINO_M5Stack_Core_Basic_v2_7)
    #define SD_SPI_CS_PIN   4
    #define SD_SPI_SCK_PIN  18
    #define SD_SPI_MISO_PIN 19
    #define SD_SPI_MOSI_PIN 23

    //#define BTN_A 39
    //#define BTN_A 38
    //#define BTN_A 37
  #endif
#endif


#include <LittleFS.h>

IPAddress apIP;

unsigned long last_ntp_update = 0;

// put function declarations here:
String jsonEscape(const String& s);
bool connectWiFi();
bool mqttConnect();
boolean mqttReconnect(int force_disconnect = 0);
void startConfigPortal();
void registerCommonRoutes();
void ntp_sync();
String readLocalTime();
void sendFile(const char* path, const char* type = "text/html");

#include "bzq_OTA.h"
#include "config.h"
#include "web_server.h"
#include "bzq_mqtt.h"

const unsigned long WIFI_CONNECT_TIMEOUT_MS = 10000;

String xDeviceName = DEVICE;

const byte DNS_PORT = 53;

void setup() {
  Serial.begin(115200);
  delay(200);

  auto M5cfg = M5.config();
  M5.begin(M5cfg);
  M5.Display.setTextSize(2);
  M5.Display.println("M5 booting ....");

  //listFullNVS();
  loadConfig();
  
  M5.Display.println("Config loaded.");
  M5.Display.println("Connecting WiFi...");
  bool connected = connectWiFi();
  if (!connected) {
    M5.Display.println("No WiFi connection - starting AP.");
    startConfigPortal();
    M5.Display.printf("Please connect to\n  AP:%s\n  ip:%s\n", xDeviceName.c_str(), apIP.toString().c_str());
  } else {
    ntp_sync();
    setupOTA(xDeviceName.c_str());
    M5.Display.printf("Connected!\nMain page: http://%s\n", WiFi.localIP().toString().c_str());
    M5.Display.println("Connecting to MQTT...");
    mqttConnect();
    if (MQTTclient.connected())
      M5.Display.println("MQTT connected.");
    else
      M5.Display.println("MQTT not connected!");
    // registerCommonRoutes();
    // server.begin();

    // ---- Your normal application code/setup goes here ----
    xLastScreenActivated = (unsigned long long)esp_timer_get_time();
  }
  
  if (!LittleFS.begin(true))
    Serial.println("[setup]: LittleFS mount failed");
  
  /*
  File root = LittleFS.open("/");
  File f = root.openNextFile();
  while (f) {
    Serial.printf("FS: %s (%u bytes)\n", f.name(), (unsigned)f.size());
    f = root.openNextFile();
  }
  */

  registerCommonRoutes();
  server.begin();
}


void loop() {
  unsigned long long xMicrosAtLoop = esp_timer_get_time();
  M5.update();
  if ((xMicrosAtLoop) > (xLastScreenActivated + (cfg.device_screen_timeout*1000000))){
    // turn of the screen
    M5.Display.sleep();
  }
  if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed()) {
    xLastScreenActivated = xMicrosAtLoop;
    M5.Display.wakeup();
  }
  if (M5.BtnA.pressedFor(2000) && M5.BtnC.pressedFor(2000)){
    // clening WiFi Config and rebooting device
    Preferences prefs;
    prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), false); // read-write
    prefs.remove("wifi_ssid"); // true if the key was removed
    prefs.remove("wifi_password"); // true if the key was removed
    prefs.remove("wifi_dhcp"); // true if the key was removed
    prefs.remove("wifi_ip"); // true if the key was removed
    prefs.remove("wifi_gw"); // true if the key was removed
    prefs.remove("wifi_sn"); // true if the key was removed
    prefs.remove("wifi_dns1"); // true if the key was removed
    prefs.remove("wifi_dns2"); // true if the key was removed
    prefs.end();
    esp_restart();
  }
  server.handleClient();
  MQTTclient.loop();
  if (captivePortalActive)
    dnsServer.processNextRequest();
  ArduinoOTA.handle();
}

// put function definitions here:
// ---------- Small helper: escape a value before embedding it in a JSON string ----------
String jsonEscape(const String& s) {
  String out = s;
  out.replace("\\", "\\\\");
  out.replace("\"", "\\\"");
  return out;
}


// ---------- WiFi connect ----------
bool connectWiFi() {
  Serial.println("[connectWiFi]: start");
  if (cfg.wifi_ssid.length() == 0) return false;

  Serial.println("[connectWiFi]: setup WiFi mode to WIFI_STA");
  WiFi.mode(WIFI_STA);

  if (!cfg.wifi_useDHCP) {
    Serial.println("[connectWiFi]: configuring custom IP");
    IPAddress ip, gw, sn, dns1, dns2;
    bool ok = ip.fromString(cfg.wifi_staticIP) &&
              gw.fromString(cfg.wifi_gateway) &&
              sn.fromString(cfg.wifi_subnet) && 
              dns1.fromString(cfg.wifi_dns1)&&
              dns2.fromString(cfg.wifi_dns2);
    if (ok) {
      WiFi.config(ip, gw, sn, dns1, dns2);
    } else {
      Serial.println("[connectWiFi]: Invalid static IP settings stored - falling back to DHCP.");
    }
  }

  Serial.printf("[connectWiFi]: Connecting to SSID: %s\n", cfg.wifi_ssid.c_str());
  WiFi.begin(cfg.wifi_ssid.c_str(), cfg.wifi_password.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[connectWiFi]: Connected.\n");
    Serial.printf("[connectWiFi]: IP address: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("[connectWiFi]: Signal: %ddBm\n", WiFi.RSSI());
    return true;
  }

  Serial.println("[connectWiFi]: Failed to connect to WiFi.");
  Serial.println("[connectWiFi]: Switchinch ESP32 to AP mode.");
  //startConfigPortal();
  return false;
}

void startConfigPortal() {
  Serial.println("[startConfigPortal]: setup WiFi mode to WIFI_AP");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(xDeviceName, xDeviceName);

  apIP = WiFi.softAPIP();
  Serial.printf("[startConfigPortal]: Access Point ready. SSID: %s Portal address: http://%s\n", xDeviceName.c_str(), apIP.toString().c_str());

  // Answer every DNS query with our own IP, regardless of the domain
  // requested. This is what triggers the OS's "sign in to network"
  // captive-portal popup once combined with the redirect in handleNotFound().
  dnsServer.start(DNS_PORT, "*", apIP);
  captivePortalActive = true;

  // Serial.println("Started WiFi config portal.");
  // Serial.print("Connect to AP: "); Serial.println(AP_SSID);
  // Serial.print("Portal address: http://"); Serial.println(apIP);

  //registerCommonRoutes();
  //server.begin();
}

// ---------- NTP ----------
void ntp_sync(){
  struct tm x_time_info;
  char x_time_char[30];
  TelnetStream.println("[ntp_sync]");
  //configTime(0, 0, "", ntpServer1, ntpServer2);
  configTzTime(cfg.ntp_tz.c_str(), cfg.ntp_server1.c_str(), cfg.ntp_server2.c_str());
  if (WiFi.status() != WL_CONNECTED) return;
  last_ntp_update = millis();
  if(getLocalTime(&x_time_info)){
    strftime(x_time_char, 30, "%Y-%m-%d %H:%M:%S", &x_time_info);
    Serial.printf("Local time synchronized! %s\n", x_time_char);
    TelnetStream.printf("Local time synchronized! %s\n\r", x_time_char);
  }
}

String readLocalTime() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
    return String("");

  char xDateTime_char[27];
  // formating to 2018-05-28T16:00:13Z
  strftime(xDateTime_char, sizeof(xDateTime_char), "%Y-%m-%dT%H:%M:%S%Z", &timeinfo);
  return String(xDateTime_char);
}

void sendFile(const char* path, const char* type) {
  File f = LittleFS.open(path, "r");
  if (!f) {
    server.send(404, "text/plain", String("File not found: ") + path);
    return;
  }
  server.streamFile(f, type);
  Serial.printf("[sendFile]: %s\n", path);
  f.close();
}