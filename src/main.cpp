#define VERSION "v.01"
#define DEVICE_NAME "bzqTherma2"
#define DEVICE DEVICE_NAME "-" VERSION

const char *MQTTtopicPrefix = "bzqTherma2";
unsigned long long xLastScreenActivated = 0;
unsigned long long xLastRegRead = 0;

//const unsigned long MIN_FREE_MEM = 32*1024; //32kB minimal memory level
const unsigned long MIN_FREE_MEM = 128*1024; //32kB minimal memory level

// variables needed for controling if ESP32 is running with stable config or it shoudl revert to Last Known Good
const int BOOT_LIMIT = 3;
const unsigned long STABLE_MS = 5UL * 60 * 1000;
bool stableHandled = false;

/*
pio run -t uploadfs
pio run -t uploadfs --upload-port 10.1.0.141
*/

/*
Before you start working: git pull
When you finish: git add ., git commit -m "...", git push
*/

#if defined(ARDUINO_M5Stick_C_Plus2) || defined(ARDUINO_M5Stick_C_Plus) || defined(ARDUINO_M5Stick_C) || defined(ARDUINO_M5Stack_Tough) || defined(ARDUINO_M5Stack_Core_Basic_v2_7)
#include <M5Unified.h>
#else
#include <Arduino.h>
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <HardwareSerial.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>
#include <ESPping.h>
#include <LittleFS.h>
#include <cstdint>
#include <ctime>

#if defined(ARDUINO_M5Stack_Core_Basic_v2_7) || defined(ESP32_With_SD_card)
#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#if defined(ARDUINO_M5Stack_Core_Basic_v2_7)
#define SD_SPI_CS_PIN 4
#define SD_SPI_SCK_PIN 18
#define SD_SPI_MISO_PIN 19
#define SD_SPI_MOSI_PIN 23
static const size_t MAX_SESSIONS_PER_FILE = 50;
static const size_t RD_HEADER_SIZE = 4 + 1 + 4; // "RDNG" + version + sessionCount

// #define BTN_A 39
// #define BTN_A 38
// #define BTN_A 37
#endif
#endif

enum LogLevel
{
  LOG_DEBUG,
  LOG_INFO,
  LOG_WARN,
  LOG_ERROR
};
std::vector<uint8_t> registryIDs;

IPAddress apIP;

unsigned long last_ntp_update = 0;
static TaskHandle_t xTask_readingsLoop = NULL;
SemaphoreHandle_t xMutex = xSemaphoreCreateMutex();              // semaphore to control entering and consuming redaing from deque
SemaphoreHandle_t xMqttMutex = xSemaphoreCreateRecursiveMutex(); // semaphore to control prallel oprtation on MQTT client.
                                                                 // only one PubSubClient operation can be execute in muulit-thread software
SemaphoreHandle_t xCfgMutex = xSemaphoreCreateRecursiveMutex();   // protects cfg, hp_registers, registryIDs
SemaphoreHandle_t xSdMutex = xSemaphoreCreateMutex();                   // one task at a time on the SD card

bool cfgLock(TickType_t wait = pdMS_TO_TICKS(1000)) { return xSemaphoreTakeRecursive(xCfgMutex, wait) == pdTRUE; }
void cfgUnlock() { xSemaphoreGiveRecursive(xCfgMutex); }     
bool sdLock(TickType_t wait = pdMS_TO_TICKS(5000)) { return xSemaphoreTake(xSdMutex, wait) == pdTRUE; }
void sdUnlock() { xSemaphoreGive(xSdMutex); }                                                            

// put function declarations here:
String jsonEscape(const String &s);
bool connectWiFi();
bool mqttConnect();
boolean mqttReconnect(int force_disconnect = 0);
void startConfigPortal();
void registerCommonRoutes();
void ntp_sync();
String readLocalTime();
void sendFile(const char *path, const char *type = "text/html");
void bzqPrintf(LogLevel level, const char *format, ...);
bool loadConfig_LKG();
void bootGuard();
void bootGuardLoop();
void addDeviceStatus(JsonObject dst);
void addDeviceStatus(JsonDocument &doc);
void hpLoop(void *);
void readingsLoop(void *);

#include "readings.h"
#include "bzq_OTA.h"
#include "config.h"
#include "config_LKG.h"
bool publishSession(const ReadingSession &s);
#include "bzq_mqtt.h"
#include "sd_card.h"
#include "web_server.h"
#include "comm.h"
#include "converters.h"



xConverter converter;
const unsigned long WIFI_CONNECT_TIMEOUT_MS = 10000;

String xDeviceName = DEVICE;

const byte DNS_PORT = 53;

void setup()
{
  Serial.begin(115200);
  delay(200);

  bootGuard();

  auto M5cfg = M5.config();
  M5.begin(M5cfg);
  M5.Display.setTextSize(2);
  M5.Display.println("M5 booting ....");

  // sdReady = mountSD();

  //listFullNVS();
  loadConfig();

  hpSerial.begin(9600, SERIAL_CONFIG, cfg.hp_rxPin, cfg.hp_txPin);
  bzqPrintf(LOG_INFO,"[setup] hpSerial rx=%d tx=%d\n", cfg.hp_rxPin, cfg.hp_txPin);

  M5.Display.println("Config loaded.");
  M5.Display.println("Connecting WiFi...");
  bool connected = connectWiFi();
  if (!connected)
  {
    M5.Display.println("No WiFi connection - starting AP.");
    startConfigPortal();
    M5.Display.printf("Please connect to\n  AP:%s\n  ip:%s\n", xDeviceName.c_str(), apIP.toString().c_str());
  }
  else
  {
    ntp_sync();
    setupOTA(xDeviceName.c_str());
    M5.Display.printf("Connected!\nMain page: http://%s\n", WiFi.localIP().toString().c_str());
    M5.Display.println("Connecting to MQTT...");
    mqttConnect();
    if (mqttIsConnected())
      M5.Display.println("MQTT connected.");
    else
      M5.Display.println("MQTT not connected!");
    // registerCommonRoutes();
    // server.begin();

    // ---- Your normal application code/setup goes here ----
    xLastScreenActivated = (int64_t)esp_timer_get_time();
  }

  if (!LittleFS.begin(true))
    bzqPrintf(LOG_DEBUG, "[setup] LittleFS mount failed\n");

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
  xTaskCreate(hpLoop, "heatpump", 8192, nullptr, 1, nullptr);
  xTaskCreate(readingsLoop, "readings", 8192, nullptr, 1, &xTask_readingsLoop);
  bzqPrintf(LOG_INFO, "[setup] Setup complete. Memory available: %dB\n", ESP.getFreeHeap());
}

void loop()
{
  int64_t xMicrosAtLoop = esp_timer_get_time();
  bootGuardLoop();

  M5.update();
  if ((xMicrosAtLoop) > (xLastScreenActivated + (cfg.device_screen_timeout * 1000000)))
  {
    // turn of the screen
    M5.Display.sleep();
  }
  if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed())
  {
    xLastScreenActivated = xMicrosAtLoop;
    M5.Display.wakeup();
  }
  if (M5.BtnA.pressedFor(2000) && M5.BtnC.pressedFor(2000))
  {
    // clening WiFi Config and rebooting device
    M5.Display.printf("reseting WiFi configuration. Device will reboot in 5 seconds and switch to AP mode!\n");
    delay(5000);
    Preferences prefs;
    prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0, 12).c_str(), false); // read-write
    prefs.remove("wifi_ssid");                                                 // true if the key was removed
    prefs.remove("wifi_password");                                             // true if the key was removed
    prefs.remove("wifi_dhcp");                                                 // true if the key was removed
    prefs.remove("wifi_ip");                                                   // true if the key was removed
    prefs.remove("wifi_gw");                                                   // true if the key was removed
    prefs.remove("wifi_sn");                                                   // true if the key was removed
    prefs.remove("wifi_dns1");                                                 // true if the key was removed
    prefs.remove("wifi_dns2");                                                 // true if the key was removed
    prefs.end();
    esp_restart();
  }
  server.handleClient();
  if (xSemaphoreTakeRecursive(xMqttMutex, 0) == pdTRUE) {   // 0 = don't wait: never block the web server or OTA on MQTT
    MQTTclient.loop();                                      // may call mqttCallback, in this task
    xSemaphoreGiveRecursive(xMqttMutex);
  }
  if (captivePortalActive)
    dnsServer.processNextRequest();
  ArduinoOTA.handle();
}

int generateJsonReadings(JsonArray xArray, ReadingSession session)
{
  
  // JsonArray xReturn;
  uint8_t x_registerID;
  uint8_t x_offset;
  uint16_t x_convid;
  uint8_t x_size;
  String x_label;

  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[generateJsonReadings] xCfgMutex ERROR: lock timeout\n");
    return 0;
  }
  // Serial.printf("[generateJsonReadings] session.registers.size():%d\n", session.registers.size());
  for (int i = 0; i < session.registers.size(); i++) {
    // session.registers[i].registryID;
    // session.registers[i].buffer_data;
    bool already_processed = false;
    for (int j = 0; j < i; j++) {
      if (session.registers[i].registryID == session.registers[j].registryID) {
        already_processed = true;
        break;
      }
    }
    if (already_processed) // this session.registers[i].registryID was already processed - no need to decode it. it's already decoded.
      continue;
    else {
      // this is 1st time to process session.registers[i].registryID
      // Serial.printf("[generateJsonReadings] start conversion of register: 0x%02x\n", session.registers[i].registryID);
      converter.n_readRegistryValues(xArray, session.registers[i].buffer_data.data(), cfg.hp_protocol);
    }
  }
  cfgUnlock();
  return 1;
}

bool publishSession(const ReadingSession &s){
  std::time_t raw_time = static_cast<std::time_t>(s.ts);
  std::tm tmUtc;
  char strTimeStamp[23];
  gmtime_r(&raw_time, &tmUtc);
  strftime(strTimeStamp, sizeof(strTimeStamp), "%Y-%m-%dT%H:%M:%SZ", &tmUtc);

  JsonDocument doc;
  JsonArray regs = doc["registers"].to<JsonArray>();
  if (!generateJsonReadings(regs, s))
    return false;
  doc["timestamp"] = strTimeStamp;
  addDeviceStatus(doc);

  String json;
  serializeJsonPretty(doc, json);

  if (!cfgLock())
    return false;
  String topic = cfg.mqtt_topic_publ_reading;
  cfgUnlock();

  return mqttPublish(topic, json);
}

void hpLoop(void *)
{
  // local variables to store copies of configuration and reduce time when mutex locks operations on cfg
  char x_protocol;
  int x_retries, x_frequency;
  std::vector<uint8_t> x_registryIDs;

  for (;;)
  {
    unsigned long long xStartLoop = esp_timer_get_time();

    // if (xStartLoop > (xLastRegRead + cfg.hp_frequency*1000000)){
    xLastRegRead = xStartLoop;
    ReadingSession s;
    s.ts = time(NULL);

    if (!cfgLock()) {
      bzqPrintf(LOG_DEBUG, "[hpLoop] xCfgMutex ERROR: lock timeout\n");
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    x_frequency   = cfg.hp_frequency;
    x_protocol    = cfg.hp_protocol;
    x_retries     = cfg.hp_query_rerty;
    x_registryIDs = registryIDs;
    cfgUnlock();  

    for (size_t i = 0; i < x_registryIDs.size(); i++)
    {
      unsigned char buff[64] = {0};
      int tries = 0;
      // Serial.printf("[hpLoop] Querying register 0x%02x...\n", x_registryIDs[i]);
      int n;
      do
      {
        n = queryRegistry(x_registryIDs[i], buff, x_protocol); // returns the length, or -1
        if (n <= 0 && tries++ < x_retries)
        {
          bzqPrintf(LOG_INFO,"[hpLoop] Retrying read register 0x%02x...\n", x_registryIDs[i]);
          delay(200);
        }
        else
          break; // we have good reading (n>0) or we cross limit of retry
      } while (1);
      if (n > 0)
        s.registers.push_back({x_registryIDs[i], std::vector<uint8_t>(buff, buff + n)});
    }

    if (!s.registers.empty()) {
      // s must contain any readings
      // below function was called only from one place then I moved this code here
      // addSession(std::move(s)); // it makes xReadings.push_back(std::move(s));
      if (ESP.getFreeHeap() > MIN_FREE_MEM) {
        // this section must be protected by mutex
        if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) {  // mutex block section
          xReadings.push_back(std::move(s)); // producer
          xSemaphoreGive(xMutex);            // mutex release section
          bzqPrintf(LOG_INFO, "[hpLoop] avialable memory: %lu. xReadings holds %d read-sessions\n", ESP.getFreeHeap(), xReadings.size());
          // Serial.printf("[hpLoop] avialable memory: %lu. xReadings holds %d read-sessions\n", ESP.getFreeHeap(), xReadings.size());
          // TelnetStream.printf("[hpLoop] avialable memory: %lu. xReadings holds %d read-sessions\n\r", ESP.getFreeHeap(), xReadings.size());
        }
        else {
          bzqPrintf(LOG_INFO,"[hoLoop] xMutex ERROR: Reading session lost due to not locked xMutex!\n");
          // TelnetStream.printf("[hoLoop] Reading session lost due to not locked xMutex!\n\r");
        }
      }
      else {
        bzqPrintf(LOG_INFO,"[hpLoop] avialable memory below limit (%lu). New reaging not stored in RAM!\n", MIN_FREE_MEM);
        // TelnetStream.printf("[hpLoop] avialable memory below limit (%lu). New reaging not stored in RAM!\n\r", MIN_FREE_MEM);
        std::deque<ReadingSession> batch;
        if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
          batch.swap(xReadings);                 // queue is now empty
          xSemaphoreGive(xMutex);
        }

        if (!batch.empty()) {
          if (sdLock()) {
            if (ensureSD())
              saveInChunks(batch);              // removes what it saved
            sdUnlock();
          }
          if (xSemaphoreTake(xMutex, portMAX_DELAY) == pdTRUE) {
            if (batch.empty()) xReadings.push_back(std::move(s));
            else               xReadings.swap(batch);   // keep the unsaved sessions
            xSemaphoreGive(xMutex);
          }
        }
/*         
        if (!batch.empty()) {
          size_t xNumReadings = batch.size();
          char path[32];
          time_t t = batch.front().ts;          // gmtime_r needs a time_t*, ts is uint32_t
          struct tm tmUtc;
          gmtime_r(&t, &tmUtc);
          strftime(path, sizeof(path), "/rd_%Y%m%d%H%M%S.txt", &tmUtc);
          // bool saved = ensureSD() && saveReadings(batch, path);
          bool saved = false;
          if (sdLock()) {
            saved = ensureSD() && saveReadings(batch, path);
            sdUnlock();
          }

          if (xSemaphoreTake(xMutex, portMAX_DELAY) == pdTRUE) {
            if (saved) {
              xReadings.push_back(std::move(s));
              bzqPrintf(LOG_DEBUG, "[hpLoop] %d readings saved in file: %s\n", xNumReadings, path);
            }
            else {
              xReadings.swap(batch);    // keep the data, drop only the new reading
              bzqPrintf(LOG_DEBUG, "[hpLoop] save ERROR: unsuccessful write to SD Card of %d readings into file %s\n",  xNumReadings, path); 
            }
            xSemaphoreGive(xMutex);
          }
        }
 */        
      }
    }
 
    /*
       xReadings.push_back({
         1763322120,   // ts (placeholder, use your epoch or uptime)
         1,            // cfgRev (placeholder)
         {             // registers
           {0x10, {0x40, 0x10, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xE6, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x35} },
           {0x20, {0x40, 0x20, 0x13, 0x46, 0x00, 0x98, 0x00, 0xF4, 0x00, 0xEF, 0x00, 0xC2, 0x00, 0x9F, 0x00, 0x70, 0x00, 0x75, 0x00, 0x01, 0x84} },
           {0x21, {0x40, 0x21, 0x12, 0x00, 0x00, 0x00, 0x00, 0xE6, 0x00, 0x00, 0xC2, 0x00, 0x9F, 0x00, 0x98, 0x00, 0xEF, 0x00, 0x00, 0xBE} },
           {0x30, {0x40, 0x30, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x81} },
           {0x60, {0x40, 0x60, 0x13, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0xC2, 0x01, 0x22, 0x01, 0x00, 0x00, 0x33, 0xC1, 0x01, 0x00, 0xC9} },
           {0x61, {0x40, 0x61, 0x12, 0x80, 0x00, 0xF8, 0x00, 0x09, 0x01, 0xCA, 0x00, 0xDF, 0x00, 0xC6, 0x01, 0xC3, 0x00, 0x00, 0x00, 0x97} },
           {0x62, {0x40, 0x62, 0x13, 0x80, 0x00, 0x80, 0x3B, 0x01, 0x2C, 0x01, 0x00, 0x00, 0x00, 0x00, 0x0E, 0x64, 0x00, 0x00, 0x73, 0x00, 0xFC} },
           {0x63, {0x40, 0x63, 0x13, 0x80, 0x00, 0x01, 0x70, 0x91, 0x14, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9F} }
         }
       });
     */
    
    // below code should be moved to readingsLoop() - now it's only for debuging
    /*
    if (xReadings.size() > 0)
    {
      xReadings[xReadings.size() - 1].ts = time(NULL);

      // s = xReadings.back();

      JsonDocument doc;
      JsonArray xReadRegisters = doc["registers"].to<JsonArray>();
      ;
      generateJsonReadings(xReadRegisters,  xReadings.back());
      std::time_t raw_time = static_cast<std::time_t>(xReadings.back().ts);
      std::tm *xTimeStamp = localtime(&raw_time);
      char strTimeStamp[20];
      strftime(strTimeStamp, sizeof(strTimeStamp), "%Y-%m-%d %H:%M:%S", xTimeStamp);
      doc["timestamp"] = strTimeStamp;
      addDeviceStatus(doc);
      serializeJsonPretty(doc, Serial);
      Serial.println();
    }
    */

    // to wake-up readingLoop function before it runs according to its schedule use below code
    //  if (xTask_readingsLoop != NULL)
    //  xTaskNotifyGive(xTask_readingsLoop);
    //
    int64_t x_elapsed_ms = (esp_timer_get_time() - (int64_t)xStartLoop) / 1000;
    int64_t x_wait_ms    = (int64_t)x_frequency * 1000 - x_elapsed_ms;
    if (x_wait_ms < 1000)
      x_wait_ms = 1000;   // never spin, always at least 1 s

    bzqPrintf(LOG_INFO,"[hpLoop] Done. %d registers read in %lld ms. Waiting %lld ms...\n", x_registryIDs.size(), (long long)x_elapsed_ms, (long long)x_wait_ms);
    // TelnetStream.printf("[hpLoop] Done. %d registers read in %lld ms. Waiting %lld ms...\n\r", x_registryIDs.size(), (long long)x_elapsed_ms, (long long)x_wait_ms);
    vTaskDelay(pdMS_TO_TICKS(x_wait_ms));    // while (esp_timer_get_time() - xStartLoop < cfg.hp_frequency*1000000){
    //   delay(500);
    // }
  }
  // uxTaskGetStackHighWaterMark()
}

// this loop converts registers' readings into human-readable forma and send via MQTT or
// stores in SD card
void readingsLoop(void *)
{
  uint32_t x_mqtt_freq = 60;                    // default if the lock fails

  for (;;)
  {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    
    if (cfgLock(pdMS_TO_TICKS(100))) {
      x_mqtt_freq = cfg.mqtt_frequency;
      cfgUnlock();
    }
    if (x_mqtt_freq < 1)
      x_mqtt_freq = 60;        // guard against 0 or garbage
  
    const TickType_t xFrequency = pdMS_TO_TICKS(x_mqtt_freq * 1000UL);
  
    int recordsSent = 0;
    size_t xDequeSize;
    if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) { 
      xDequeSize = xReadings.size();
      xSemaphoreGive(xMutex); // mutex release section
    }
    else 
      xDequeSize = 0;

    bzqPrintf(LOG_INFO,"[readingsLoop] Strating. Number of redings to process: %u\n", xDequeSize);
    
    for (;;)
    {
      ReadingSession s;
      bool got = false;
      if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (!xReadings.empty()) {
          s = xReadings.front();
          got = true;
        }
        xSemaphoreGive(xMutex);
      }
      if (!got) {
        bzqPrintf(LOG_DEBUG, "[readingLoop] nothing to send - xReadings is empty.\n");
        break;
      }                              // try again in the next cycle
      if (!(mqttIsConnected() || mqttConnect())) {
        bzqPrintf(LOG_DEBUG, "[readingLoop] Queue is not empty but no MQTT connection.\n");
        break;
      }                              // try again in the next cycle
      if (!publishSession(s)) {
        bzqPrintf(LOG_INFO,"[readingsLoop] MQTT publish failed! ts: %lu\n", (unsigned long)s.ts);
        break;
      }                              // try again in the next cycle
      recordsSent++;
      bzqPrintf(LOG_DEBUG, "[readingsLoop] JSON sent to MQTT\n");

      if (xSemaphoreTake(xMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (!xReadings.empty() && xReadings.front().ts == s.ts)
          xReadings.pop_front();
        xSemaphoreGive(xMutex);
      } else
        ; // I don't care here in the code if s record is removed from xReadings
          // if it's not removed and record will be re-sent to MQTT then
          // such doubled record will be identified in db

    }
    recordsSent += sendStoredFile();        // one file per cycle
  
    // how many fullseconds left to next readingsLoop cycle 60 sekund
    TickType_t xElapsed = xTaskGetTickCount() - xLastWakeTime;
    TickType_t xTimeToSleep = (xElapsed < xFrequency) ? (xFrequency - xElapsed) : pdMS_TO_TICKS(1000);
    bzqPrintf(LOG_INFO, "[readingsLoop] Records sent: %d in %lu sec. Next session in %lu sec.\n",
              recordsSent,
              (unsigned long)(xElapsed / configTICK_RATE_HZ),
              (unsigned long)(xTimeToSleep / configTICK_RATE_HZ));

    if (ulTaskNotifyTake(pdTRUE, xTimeToSleep) > 0)
      bzqPrintf(LOG_INFO, "[readingsLoop] Woken by a notification.\n");
  }
  // xTaskDelayUntil(&xLastWakeTime, xFrequency);    // wait for next iteration of task
}

// put function definitions here:
// ---------- Small helper: escape a value before embedding it in a JSON string ----------
String jsonEscape(const String &s)
{
  String out = s;
  out.replace("\\", "\\\\");
  out.replace("\"", "\\\"");
  return out;
}

// ---------- WiFi connect ----------
bool connectWiFi()
{
  Serial.println("[connectWiFi] start");
  if (cfg.wifi_ssid.length() == 0)
    return false;

  Serial.println("[connectWiFi] setup WiFi mode to WIFI_STA");
  WiFi.mode(WIFI_STA);

  if (!cfg.wifi_useDHCP)
  {
    Serial.println("[connectWiFi] configuring custom IP");
    IPAddress ip, gw, sn, dns1, dns2;
    bool ok = ip.fromString(cfg.wifi_staticIP) &&
              gw.fromString(cfg.wifi_gateway) &&
              sn.fromString(cfg.wifi_subnet) &&
              dns1.fromString(cfg.wifi_dns1) &&
              dns2.fromString(cfg.wifi_dns2);
    if (ok)
    {
      WiFi.config(ip, gw, sn, dns1, dns2);
    }
    else
    {
      Serial.println("[connectWiFi] Invalid static IP settings stored - falling back to DHCP.");
    }
  }

  Serial.printf("[connectWiFi] Connecting to SSID: %s\n", cfg.wifi_ssid.c_str());
  WiFi.begin(cfg.wifi_ssid.c_str(), cfg.wifi_password.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS)
  {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.print("[connectWiFi] Connected.\n");
    Serial.printf("[connectWiFi] IP address: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("[connectWiFi] Signal: %ddBm\n", WiFi.RSSI());
    return true;
  }

  Serial.println("[connectWiFi] Failed to connect to WiFi.");
  Serial.println("[connectWiFi] Switchinch ESP32 to AP mode.");
  // startConfigPortal();
  return false;
}

void startConfigPortal()
{
  Serial.println("[startConfigPortal] setup WiFi mode to WIFI_AP");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(xDeviceName, xDeviceName);

  apIP = WiFi.softAPIP();
  bzqPrintf(LOG_INFO,"[startConfigPortal] Access Point ready. SSID: %s Portal address: http://%s\n", xDeviceName.c_str(), apIP.toString().c_str());

  // Answer every DNS query with our own IP, regardless of the domain
  // requested. This is what triggers the OS's "sign in to network"
  // captive-portal popup once combined with the redirect in handleNotFound().
  dnsServer.start(DNS_PORT, "*", apIP);
  captivePortalActive = true;

  // Serial.println("Started WiFi config portal.");
  // Serial.print("Connect to AP: "); Serial.println(AP_SSID);
  // Serial.print("Portal address: http://"); Serial.println(apIP);

  // registerCommonRoutes();
  // server.begin();
}

// ---------- NTP ----------
void ntp_sync()
{
  struct tm x_time_info;
  char x_time_char[30];
  TelnetStream.println("[ntp_sync]");
  // configTime(0, 0, "", ntpServer1, ntpServer2);
  configTzTime(cfg.ntp_tz.c_str(), cfg.ntp_server1.c_str(), cfg.ntp_server2.c_str());
  if (WiFi.status() != WL_CONNECTED)
    return;
  last_ntp_update = millis();
  if (getLocalTime(&x_time_info))
  {
    // YYYY-MM-DD HH:MM:SS
    // 1234567890123456789
    strftime(x_time_char, 30, "%Y-%m-%d %H:%M:%S", &x_time_info);
    bzqPrintf(LOG_INFO,"Local time synchronized! %s\n", x_time_char);
    // TelnetStream.printf("Local time synchronized! %s\n\r", x_time_char);
  }
}

String readLocalTime()
{
  // struct tm timeinfo;
  // if (!getLocalTime(&timeinfo))
  //   return String("");

  // char xDateTime_char[31];
  // // formating to 2018-05-28T16:00:13Z
  // //              12345678901234567890
  // strftime(xDateTime_char, sizeof(xDateTime_char), "%Y-%m-%dT%H:%M:%S%Z", &timeinfo);
  // return String(xDateTime_char);

  time_t now = time(nullptr);
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);

  if (timeinfo.tm_year <= (2016 - 1900))
    return String("Local Time not set");              // zegar nieustawiony, bez czekania

  char buf[23];                     // 20 znaków + '\0'
  // // formating to 2018-05-28T16:00:13CET
  // //              1234567890123456789012
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buf);

}

void sendFile(const char *path, const char *type)
{
  File f = LittleFS.open(path, "r");
  if (!f)
  {
    server.send(404, "text/plain", String("File not found: ") + path);
    return;
  }
  server.streamFile(f, type);
  bzqPrintf(LOG_INFO,"[sendFile] %s\n", path);
  f.close();
}

void bzqPrintf(LogLevel level, const char *format, ...)
{
  // bzqPrintf(LOG_DEBUG, "Inicjalizacja czujnika, odczyt: %d\n", 123);
  // bzqPrintf(LOG_INFO, "Połączono z Wi-Fi. IP: %s\n", "11.22.33.44");
  // bzqPrintf(LOG_ERROR, "Krytyczny błąd: utracono połączenie z czujnikiem %s!\n", "I2C_1");

  // Odrzucamy komunikaty poniżej globalnego progu (np. ignoruj DEBUG, jeśli próg to INFO)
  // if (level < globalLogLevel) return;

  va_list args;

  va_start(args, format);
  int len = vsnprintf(NULL, 0, format, args);
  va_end(args);

  if (len < 0)
    return;
  
  char *buffer = (char *)malloc(len + 1);
  char *buffer_time_stmp = (char *)malloc(len + 1 + 35);
  if ((buffer == NULL) || (buffer_time_stmp == NULL))
    return;

  //char *time_buffer = String("[" + readLocalTime() + "] " + buffer).c_str();

  va_start(args, format);
  vsnprintf(buffer, len + 1, format, args);
  va_end(args);
  snprintf(buffer_time_stmp, len + 1 + 35, "%s: %s", readLocalTime().c_str(), buffer);
  
  // A. Wszystko wysyłamy na Serial (idealne do deweloperki)
  Serial.print(buffer_time_stmp);

  // B. Na Telnet wysyłamy tylko INFO i wyższe (aby nie zapychać Wi-Fi masą debugu)
  if (level >= LOG_INFO)
    for (int i = 0; buffer_time_stmp[i] != '\0'; i++)
      if (buffer_time_stmp[i] == '\n')
        TelnetStream.print("\r\n");
      else if (buffer_time_stmp[i] != '\r')
        TelnetStream.print(buffer_time_stmp[i]);

  // C. Na ekran M5 wysyłamy tylko błędy i ostrzeżenia (żeby ekran był czytelny)
  if (level == LOG_ERROR)
  {
    M5.Display.setTextColor(RED); // Wykryto błąd – zmiana koloru na czerwony
    M5.Display.print("[ERROR] ");
    M5.Display.print(buffer);
    M5.Display.setTextColor(WHITE); // Powrót do domyślnego koloru
  }
  else if (level == LOG_WARN)
  {
    M5.Display.setTextColor(YELLOW);
    M5.Display.print("[WARN] ");
    M5.Display.print(buffer);
    M5.Display.setTextColor(WHITE);
  }

  free(buffer);
  free(buffer_time_stmp);
}

void bootGuard()
{ // call first in setup()
  Preferences p;
  p.begin("bootguard", false);
  uint8_t boots = p.getUChar("boots", 0) + 1;
  p.putUChar("boots", boots); // saved before anything risky runs
  bzqPrintf(LOG_INFO,"[bootGuard] risky boot: %d out of limit: %d\n", boots, BOOT_LIMIT);
  bool pending = p.getBool("pending", false);
  bzqPrintf(LOG_INFO,"[bootGuard] pending: %d\n", pending);
  p.end();

  if (boots > BOOT_LIMIT)
  {
    bzqPrintf(LOG_INFO,"[bootGuard] number of boots crossed limit: %d and config will be restored from Last Known Good.\n", BOOT_LIMIT);
    if (pending)
      restoreLKGconfig(); // your function: copy "good" -> active, clear pending
    p.begin("bootguard", false);
    p.putUChar("boots", 0);
    p.putBool("pending", false);
    p.end();
  }
}

void bootGuardLoop()
{ // call from loop()
  if (!stableHandled && millis() > STABLE_MS && mqttIsConnected(0))
  {
    bzqPrintf(LOG_INFO,"[bootGuardLoop] timeout for config stabilization passed. Reseting boot count and clearing 'pending' flag.\n");
    stableHandled = true;
    Preferences p;
    p.begin("bootguard", false);
    p.putUChar("boots", 0);
    p.putBool("pending", false); // the active config is now proven
    p.end();
  }
}

void addDeviceStatus(JsonObject dst)
{
  if (cfgLock(pdMS_TO_TICKS(100))) {                 // lock take
    dst["device"] = cfg.device_name;
    cfgUnlock();                    // <-- released here
  }
  else
    dst["device"] = "cfg_access_locked";      // lock NOT taken, so there is nothing to release
  dst["MAC"] = WiFi.macAddress();
  dst["version"] = VERSION;                                  // fine if VERSION is a string literal
  dst["UpTime"] = (int64_t)(esp_timer_get_time() / 1000000); // seconds since boot
  dst["IP"] = WiFi.localIP().toString();                     // String: copied into the document
  dst["Signal"] = WiFi.RSSI();
  dst["FreeMem"] = ESP.getFreeHeap();
  dst["connection time stamp"] = readLocalTime(); // see note below
}

// convenience overload for a JsonDocument
void addDeviceStatus(JsonDocument &doc)
{
  if (doc.isNull())
    doc.to<JsonObject>();                // an empty document becomes an object
  addDeviceStatus(doc.as<JsonObject>()); // an existing object keeps its other fields
}