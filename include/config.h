#include <Preferences.h>
#include <vector>

#define CONFIG_NVS_NAMESPACE DEVICE ".cfg"
struct strRegister {
  uint8_t     registerID;
  uint8_t     offset;
  uint16_t    convid;
  uint8_t     size;
  std::string label;
};
std::vector<strRegister> hp_registers;

// ---------- Config model ----------
struct ESP32Config {
  // Generic host and device configuration
  String device_name;
  String ntp_tz;
  String ntp_server1;
  String ntp_server2;
  uint16_t device_screen_timeout;

  // WiFi and IP configuration
  String wifi_ssid;
  String wifi_password;
  bool wifi_useDHCP;
  String wifi_staticIP;
  String wifi_gateway;
  String wifi_subnet;
  String wifi_dns1;
  String wifi_dns2;
  
  // MQTT
  String mqtt_server;
  uint16_t mqtt_port;
  String mqtt_user;
  String mqtt_password;
  uint16_t mqtt_buf_size;
  String mqtt_topic_lastwill;
  String mqtt_topic_publ_reading;
  String mqtt_topic_publ_log;
  String mqtt_topic_publ_conf;
  String mqtt_topic_subs_power;
  String mqtt_topic_subs_config;
  int mqtt_number_attempts;

  // Heat Pump
  String hp_device_id; // identifier of heat-pump
  uint32_t hp_frequency; // ms between two queries of all registries
  int8_t hp_rxPin;       // Pin connected to the TX pin of X10A
  int8_t hp_txPin;       // Pin connected to the RX pin of X10A
  String hp_model;       // Heat pump model
  int8_t hp_model_id;
  int8_t hp_protocol;      // Heat pump protocol
  //uint32_t* hp_keys  = nullptr;
  std::vector<uint32_t> hp_keys;
};
ESP32Config cfg;

// ---------- List full content of NVS ----------
#include "nvs_flash.h"
#include "nvs.h"

void listFullNVS(){
  Serial.println("\n===== ROZPOCZĘCIE SKANOWANIA PAMIĘCI NVS =====");
  
  // Inicjalizacja iteratora - szukamy na domyślnej partycji "nvs" 
  // dla dowolnego typu danych (NVS_TYPE_ANY)
  // W tej wersji funkcja nvs_entry_find przyjmuje 3 argumenty i ZWRACA iterator
  nvs_iterator_t it = nvs_entry_find("nvs", NULL, NVS_TYPE_ANY);
    
  if (it == NULL) {
    Serial.println("Pamięć NVS jest pusta lub nie można jej przeszukać.");
    return;
  }

  int count = 0;
  while (it != NULL) {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info); // Pobranie szczegółów o aktualnym wpisie
    
    Serial.printf("[%d] Grupa (Namespace): %-15s | Klucz (Key): %-15s | Typ danych: ", ++count, info.namespace_name, info.key);
    
    // Rozpoznawanie typu danych zapisanego pod kluczem
    switch (info.type) {
      case NVS_TYPE_U8:   Serial.println("uint8_t"); break;
      case NVS_TYPE_I8:   Serial.println("int8_t"); break;
      case NVS_TYPE_U16:  Serial.println("uint16_t"); break;
      case NVS_TYPE_I16:  Serial.println("int16_t"); break;
      case NVS_TYPE_U32:  Serial.println("uint32_t"); break;
      case NVS_TYPE_I32:  Serial.println("int32_t"); break;
      case NVS_TYPE_U64:  Serial.println("uint64_t"); break;
      case NVS_TYPE_I64:  Serial.println("int64_t"); break;
      case NVS_TYPE_STR:  Serial.println("String / Tekst"); break;
      case NVS_TYPE_BLOB: Serial.println("Blob / Dane binarne"); break;
      default:            Serial.println("Nieznany"); break;
    }
    
    // Przejście do kolejnego elementu w pamięci NVS
    it = nvs_entry_next(it);
  }
  
  // Zwolnienie pamięci zajętej przez iterator
  nvs_release_iterator(it);
  Serial.printf("===== ZAKOŃCZONO SKANOWANIE. Znaleziono wpisów: %d =====\n\n", count);
}


void loadConfig() {
  Preferences prefs;
  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
 
  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), true); // read-only
  
  cfg.device_name     = prefs.getString("device_name", DEVICE_NAME);
  //cfg.device_id       = prefs.getUInt("device_id", 0xFF);
  //sprintf(devIDhex, "0x%04x", cfg.device_id);
  //Serial.printf("device_id = %d/tdevIDhex = %s\n", cfg.device_id, devIDhex);
  cfg.ntp_server1     = prefs.getString("ntp_server1", "pool.ntp.org");
  cfg.ntp_server2     = prefs.getString("ntp_server2", "tempus1.gum.gov.pl");
  cfg.ntp_tz          = prefs.getString("ntp_tz", "CET-1CEST,M3.5.0,M10.5.0/3");
  cfg.device_screen_timeout = prefs.getInt("screen_timeout", 10);

  cfg.wifi_ssid       = prefs.getString("wifi_ssid", "");
  cfg.wifi_password   = prefs.getString("wifi_pass", "");
  cfg.wifi_useDHCP    = prefs.getBool("wifi_dhcp", true);
  cfg.wifi_staticIP   = prefs.getString("wifi_ip", "");
  cfg.wifi_gateway    = prefs.getString("wifi_gw", "");
  cfg.wifi_subnet     = prefs.getString("wifi_sn", "");
  cfg.wifi_dns1       = prefs.getString("wifi_dns1", "");
  cfg.wifi_dns2       = prefs.getString("wifi_dns2", "");

  cfg.mqtt_server     = prefs.getString("mqtt_server", "");
  cfg.mqtt_port       = prefs.getInt("mqtt_port", 1883);
  cfg.mqtt_user       = prefs.getString("mqtt_user", "");
  cfg.mqtt_password   = prefs.getString("mqtt_password", "");
  cfg.mqtt_buf_size   = prefs.getUInt("mqtt_buf_size", 32768);
  cfg.mqtt_number_attempts = prefs.getInt("mqtt_attempts",3);
  cfg.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devMAC + "/lastwill";
  cfg.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devMAC + "/readings";
  cfg.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devMAC + "/log";
  cfg.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devMAC + "/config/show";
  cfg.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devMAC + "/power";
  cfg.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devMAC + "/config/load";

  cfg.hp_device_id = prefs.getString("hp_device_id", "New heat pump");
  cfg.hp_frequency = prefs.getInt("hp_frequency", 60);
  cfg.hp_model = prefs.getString("hp_model", "");
  cfg.hp_rxPin = prefs.getInt("hp_rxPin");
  cfg.hp_txPin = prefs.getInt("hp_txPin");
  size_t hp_keys_len = prefs.getBytesLength("hp_keys");
  Serial.printf("[loadConfig]: hp_keys_len = %d\t #items = %d\n", hp_keys_len, hp_keys_len / sizeof(uint32_t));
  //delete[] cfg.hp_keys; // Free previously allocated memory if any
  //cfg.hp_keys = new uint32_t[(hp_keys_len / sizeof(uint32_t))]; // Allocate memory for the keys
  //prefs.getBytes("hp_keys", cfg.hp_keys, hp_keys_len);
  if (hp_keys_len != 0) {
    cfg.hp_keys.resize(hp_keys_len / sizeof(uint32_t));
    prefs.getBytes("hp_keys", cfg.hp_keys.data(), hp_keys_len);
  }
  else {
    Serial.println("Klucz nie istnieje w NVS lub jest pusty!");
    prefs.end();
    return;
  }
  //strRegister* reg = new strRegister[hp_keys_len / sizeof(uint32_t)]; // Allocate memory for the strRegister array
  
  File jsonFile;
  JsonDocument doc;
  JsonArray array;
  DeserializationError error;
  // load JSON file with models of pumps to get pump ID and pump protocol
  if (!LittleFS.begin(true)){
    Serial.println("[loadConfig]: LittleFS mount failed");
    return;
  }

  jsonFile = LittleFS.open("/hp/models.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig]: can't open JSON file with pumps models\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig]: file with pumps models is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }
  array = doc["models"];
  boolean foundPump = false;
  for (JsonObject pump : array) {
    if (pump["name"] == cfg.hp_model){
      cfg.hp_model_id = pump["id"];  
      cfg.hp_protocol = pump["protocol"];
      foundPump = true;
      break;
    }
  }
  if (!foundPump){
    Serial.printf("[loadConfig]: can't find in file /hp/models.json pump definition for name: %s\n", cfg.hp_model.c_str());
    return;
  }
  Serial.printf("[loadConfig]: Pump ID: %d\tProtocol: %d\n", cfg.hp_model_id, cfg.hp_protocol);

  // load JSON file with configuration to get labels for registers
  jsonFile = LittleFS.open("/hp/catalog.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig]: can't open JSON file with registers catalog\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig]: file with registers catalog is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }
  array = doc["entries"];

  hp_registers.reserve(hp_keys_len / sizeof(uint32_t));

  for (int i = 0; i < hp_keys_len / sizeof(uint32_t); i++) {
    uint32_t key = cfg.hp_keys[i];
    Serial.printf("[loadConfig]: handling key number %d with value %d\n", i, cfg.hp_keys[i]);

    strRegister r{};
    r.registerID = (key >> 24);
    r.offset = (key >> 16) & 0xFF;
    r.convid = (key >> 4) & 0x3FF;
    r.size = (key & 0xF);

    // find respective register definition 
    boolean foundRegister = false;
    for (JsonObject reg_def : array) {
      boolean foundModel = false;
      if (strtol(reg_def["reg"], NULL, 16) == r.registerID &&
         reg_def["off"] == r.offset &&
         reg_def["conv"] == r.convid &&
         reg_def["size"] == r.size){
        JsonArray models_array = reg_def["m"];
        foundRegister = true;
        foundModel = false;
        for (const int model : models_array) {
          if (model == cfg.hp_model_id){
            r.label = reg_def["label"] | "";
            hp_registers.push_back(r);
            foundModel = true;
            break;          
          }
        }
        if (foundModel){ 
          Serial.printf("[loadConfig]: for RegID: %d Offset: %d Conv: %d Size: %d Label is: %s\n", r.registerID, r.offset, r.convid, r.size, r.label.c_str());
          break;
        }
      }
      // if(!foundModel)
        // Serial.printf("[loadConfig]: can't find pump model ID %d in file /hp/config.json registers definition for RegID: %d Offset: %d Conv: %d Size: %d\n", cfg.hp_model_id, r.registerID, r.offset, r.convid, r.size);
    }
    if (!foundRegister){
      Serial.printf("[loadConfig]: can't register in file /hp/config.json for RegID: %d Offset: %d Conv: %d Size: %d\n", r.registerID, r.offset, r.convid, r.size);
      return;
    }
    
    // reg[i].label = strdup("Default Label"); // Placeholder, should be replaced with actual label if available
    // Store the strRegister in a list or array as needed. This is just an example and will depend on how you want to manage the strRegister structures.
    hp_registers.push_back(r);
  } 
  // File catalogJsonFile = LittleFS.open("/hp/catalog.json", "r");


  prefs.end();
}

void saveConfig() {
  Preferences prefs;

  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), false); // read-write

  prefs.putString("device_name", cfg.device_name);
  //prefs.putUInt("device_id", cfg.device_id);
  prefs.putString("ntp_server1", cfg.ntp_server1);
  prefs.putString("ntp_server2", cfg.ntp_server2);
  prefs.putString("ntp_tz", cfg.ntp_tz);
  prefs.putInt("screen_timeout", cfg.device_screen_timeout);

  prefs.putString("wifi_ssid", cfg.wifi_ssid);
  prefs.putString("wifi_pass", cfg.wifi_password);
  prefs.putBool("wifi_dhcp", cfg.wifi_useDHCP);
  prefs.putString("wifi_ip", cfg.wifi_staticIP);
  prefs.putString("wifi_gw", cfg.wifi_gateway);
  prefs.putString("wifi_sn", cfg.wifi_subnet);
  prefs.putString("wifi_dns1", cfg.wifi_dns1);
  prefs.putString("wifi_dns2", cfg.wifi_dns2);

  // need to update below cfg values because they are derived from other config variables.
  cfg.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devMAC + "/lastwill";
  cfg.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devMAC + "/readings";
  cfg.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devMAC + "/log";
  cfg.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devMAC + "/config/show";
  cfg.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devMAC + "/power";
  cfg.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devMAC + "/config/load";
  prefs.putString("mqtt_server", cfg.mqtt_server);
  prefs.putInt("mqtt_port", cfg.mqtt_port);
  prefs.putString("mqtt_user", cfg.mqtt_user);
  prefs.putString("mqtt_password", cfg.mqtt_password);
  prefs.putInt("mqtt_attempts",cfg.mqtt_number_attempts);
  // prefs.putString("mqtt_lastwill", cfg.mqtt_topic_lastwill);
  // prefs.putString("mqtt_pub_read", cfg.mqtt_topic_publ_reading);
  // prefs.putString("mqtt_pub_log", cfg.mqtt_topic_publ_log);
  // prefs.putString("mqtt_pub_conf", cfg.mqtt_topic_publ_conf);
  // prefs.putString("mqtt_sub_power", cfg.mqtt_topic_subs_power);
  // prefs.putString("mqtt_sub_config", cfg.mqtt_topic_subs_config);
  
  prefs.putString("hp_device_id", cfg.hp_device_id);
  prefs.putInt("hp_frequency", cfg.hp_frequency);
  prefs.putInt("hp_rxPin", cfg.hp_rxPin);
  prefs.putInt("hp_txPin", cfg.hp_txPin);
  prefs.putString("hp_model", cfg.hp_model);

  if (!cfg.hp_keys.empty()){
    size_t keys_size = cfg.hp_keys.size() * sizeof(uint32_t);
    size_t saved_size = prefs.putBytes("hp_keys", cfg.hp_keys.data(), keys_size);
    if (saved_size != keys_size)
      Serial.printf("[saveConfig]: Error: Writen data size (%d) is different than size of keys (%d) to be written!\n", saved_size, keys_size);
  }
  //prefs.putBytes("hp_keys", cfg.hp_keys, sizeof(cfg.hp_keys)); 
  
  prefs.end();
}

void clearConfig() {
  Preferences prefs;
  //prefs.begin("bzqTherma-v2", false); // read-write
  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), false); // read-write
  prefs.clear();
  prefs.end();
}

