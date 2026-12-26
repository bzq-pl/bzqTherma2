#include <Preferences.h>
#include <vector>

#define CONFIG_NVS_NAMESPACE DEVICE ".cfg"
struct structRegister {
  uint8_t     registerID;
  uint8_t     offset;
  uint16_t    convid;
  uint8_t     size;
  std::string label;
};
std::vector<structRegister> hp_registers;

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
  uint16_t mqtt_frequency;        // ms between redings transmission to MQTT 
  String mqtt_topic_lastwill;
  String mqtt_topic_publ_reading;
  String mqtt_topic_publ_log;
  String mqtt_topic_publ_conf;
  String mqtt_topic_subs_power;
  String mqtt_topic_subs_config;

  // Heat Pump
  String hp_device_id; // identifier of heat-pump
  uint32_t hp_frequency; // ms between two queries of all registries
  int8_t hp_query_rerty;  // how many times bzqTherma tries to query register
  int8_t hp_rxPin;       // Pin connected to the TX pin of X10A
  int8_t hp_txPin;       // Pin connected to the RX pin of X10A
  String hp_model;       // Heat pump model
  uint8_t hp_model_id;
  char hp_protocol = 'I';      // Heat pump protocol
  std::vector<uint32_t> hp_keys;
};
ESP32Config cfg;
ESP32Config cfg_LKG;    // Last Knwon Good configuraiton - stable configuraiton
                        // used for recovery if new config cuase craching and
                        // ESP32 cant start and stable work

// ---------- List full content of NVS ----------
#include "nvs_flash.h"
#include "nvs.h"

// Key layout (must match makeKey() in data/hp-config.html):
//   bits 31..24 register ID | 23..16 offset | 15..4 conversion ID (10 bits used) | 3..0 size
inline uint32_t regKey(uint8_t reg, uint8_t off, uint16_t conv, uint8_t size) {
  return ((uint32_t)reg << 24) | ((uint32_t)off << 16) | ((uint32_t)(conv & 0x3FF) << 4) | (uint32_t)(size & 0xF);
}

inline uint32_t regKey(const structRegister &r) {
  return regKey(r.registerID, r.offset, r.convid, r.size);
}

inline structRegister regFromKey(uint32_t key) {       // label is left empty
  structRegister r{};
  r.registerID = (uint8_t)(key >> 24);
  r.offset     = (uint8_t)((key >> 16) & 0xFF);
  r.convid     = (uint16_t)((key >> 4) & 0x3FF);
  r.size       = (uint8_t)(key & 0xF);
  return r;
}

// Decodes a key into its four parts (layout described above regKey()).
inline void regFromKey(uint32_t key, uint8_t &reg, uint8_t &off, uint16_t &conv, uint8_t &size) {
  reg  = (uint8_t)(key >> 24);
  off  = (uint8_t)((key >> 16) & 0xFF);
  conv = (uint16_t)((key >> 4) & 0x3FF);
  size = (uint8_t)(key & 0xF);
}

void listFullNVS(){
  // Serial.println("\n===== ROZPOCZĘCIE SKANOWANIA PAMIĘCI NVS =====");
  
  // Inicjalizacja iteratora - szukamy na domyślnej partycji "nvs" 
  // dla dowolnego typu danych (NVS_TYPE_ANY)
  // W tej wersji funkcja nvs_entry_find przyjmuje 3 argumenty i ZWRACA iterator
  nvs_iterator_t it = nvs_entry_find("nvs", NULL, NVS_TYPE_ANY);
    
  if (it == NULL) {
    bzqPrintf(LOG_DEBUG, "[listFullNVS] NVS memory is empty or it can't be searched.\n");
    return;
  }

  int count = 0;
  while (it != NULL) {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info); // Pobranie szczegółów o aktualnym wpisie
    
    
    bzqPrintf(LOG_INFO,"[%d] Grupa (Namespace): %-15s | Klucz (Key): %-15s | Typ danych: ", ++count, info.namespace_name, info.key);
    
    // Rozpoznawanie typu danych zapisanego pod kluczem
    switch (info.type) {
      case NVS_TYPE_U8:   bzqPrintf(LOG_DEBUG, "uint8_t\n"); break;
      case NVS_TYPE_I8:   bzqPrintf(LOG_DEBUG, "int8_t\n"); break;
      case NVS_TYPE_U16:  bzqPrintf(LOG_DEBUG, "uint16_t\n"); break;
      case NVS_TYPE_I16:  bzqPrintf(LOG_DEBUG, "int16_t\n"); break;
      case NVS_TYPE_U32:  bzqPrintf(LOG_DEBUG, "uint32_t\n"); break;
      case NVS_TYPE_I32:  bzqPrintf(LOG_DEBUG, "int32_t\n"); break;
      case NVS_TYPE_U64:  bzqPrintf(LOG_DEBUG, "uint64_t\n"); break;
      case NVS_TYPE_I64:  bzqPrintf(LOG_DEBUG, "int64_t\n"); break;
      case NVS_TYPE_STR:  bzqPrintf(LOG_DEBUG, "String / Text\n"); break;
      case NVS_TYPE_BLOB: bzqPrintf(LOG_DEBUG, "Blob / Binary\n"); break;
      default:            bzqPrintf(LOG_DEBUG, "Unknown\n"); break;
    }
  

    // Przejście do kolejnego elementu w pamięci NVS
    it = nvs_entry_next(it);
  }
  
  // Zwolnienie pamięci zajętej przez iterator
  nvs_release_iterator(it);
  // Serial.printf("===== ZAKOŃCZONO SKANOWANIE. Znaleziono wpisów: %d =====\n\n", count);
}

bool containsReg(std::vector<uint8_t> regVector, uint8_t value){
  for (int i = 0; i < regVector.size(); i++) {
    if (regVector[i] == value)
      return true;
  }
  return false;
}

void fillAdditionalInfo(ESP32Config &x_cfg){
  JsonDocument doc;
  DeserializationError error;
  // load JSON file with models of pumps to get pump ID and pump protocol
  if (!LittleFS.begin(true)){
    bzqPrintf(LOG_DEBUG, "[fillAdditionalInfo] LittleFS mount failed\n");
    return;
  }

  File jsonFile = LittleFS.open("/hp/models.json", "r");
  if (!jsonFile){
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] can't open JSON file with pumps models\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] file with pumps models is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }
  JsonArray array = doc["models"];
  boolean foundPump = false;
  for (JsonObject pump : array) {
    if (pump["name"] == x_cfg.hp_model){
      x_cfg.hp_model_id = pump["id"];  
      x_cfg.hp_protocol = (pump["protocol"] | "I")[0]; // this takes 1st character
      foundPump = true;
      break;
    }
  }
  if (!foundPump){
    x_cfg.hp_model_id = -1;  
    x_cfg.hp_protocol = 'I';
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] can't find in file /hp/models.json pump definition for name: %s\n", x_cfg.hp_model.c_str());
    return;
  }
  bzqPrintf(LOG_INFO,"[fillAdditionalInfo] Pump ID: %d\tProtocol: %c\n", x_cfg.hp_model_id, x_cfg.hp_protocol);

  // load JSON file with configuration to get labels for registers
  jsonFile = LittleFS.open("/hp/catalog.json", "r");
  if (!jsonFile){
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] can't open JSON file with registers catalog\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] file with registers catalog is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }
  array = doc["entries"];

  hp_registers.clear();
  hp_registers.reserve(x_cfg.hp_keys.size());
  registryIDs.clear();
  registryIDs.reserve(x_cfg.hp_keys.size());
  //hp_registers.reserve(hp_keys_len / sizeof(uint32_t));
  
  boolean foundRegister;
  boolean foundModel;
  for (int i = 0; i < x_cfg.hp_keys.size(); i++) {
    uint32_t key = x_cfg.hp_keys[i];
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] handling key number %d with value %d\n", i, x_cfg.hp_keys[i]);

    structRegister r{};
    r = regFromKey(key);
    // r.registerID = (key >> 24);
    // r.offset = (key >> 16) & 0xFF;
    // r.convid = (key >> 4) & 0x3FF;
    // r.size = (key & 0xF);
    if (!containsReg(registryIDs, r.registerID))
      registryIDs.push_back(r.registerID);

    // find respective register definition 
    foundRegister = false;
    for (JsonObject reg_def : array) {
      foundModel = false;
      if (strtol(reg_def["reg"], NULL, 16) == r.registerID &&
         reg_def["off"] == r.offset &&
         reg_def["conv"] == r.convid &&
         reg_def["size"] == r.size){
        JsonArray models_array = reg_def["m"];
        foundRegister = true;
        foundModel = false;
        for (const int model : models_array) {
          if (model == x_cfg.hp_model_id){
            r.label = reg_def["label"] | "";
            hp_registers.push_back(r);
            foundModel = true;
            break;          
          }
        }
        if (foundModel){ 
          bzqPrintf(LOG_INFO,"[fillAdditionalInfo] for RegID: %d Offset: %d Conv: %d Size: %d Label is: %s\n", r.registerID, r.offset, r.convid, r.size, r.label.c_str());
          break;
        }
      }
      // if(!foundModel)
        // Serial.printf("[loadConfig] can't find pump model ID %d in file /hp/config.json registers definition for RegID: %d Offset: %d Conv: %d Size: %d\n", cfg.hp_model_id, r.registerID, r.offset, r.convid, r.size);
    }
    if (!foundRegister){
      bzqPrintf(LOG_INFO,"[fillAdditionalInfo] can't find register in file /hp/config.json for RegID: %d Offset: %d Conv: %d Size: %d\n", r.registerID, r.offset, r.convid, r.size);
      return;
    }
    
    // reg[i].label = strdup("Default Label"); // Placeholder, should be replaced with actual label if available
    // Store the structRegister in a list or array as needed. This is just an example and will depend on how you want to manage the structRegister structures.
    // hp_registers.push_back(r);
  } 
  bzqPrintf(LOG_INFO,"[fillAdditionalInfo] hp registers definition: hp_registers.size() = %d\n", hp_registers.size());
  for (int i = 0; i < hp_registers.size(); i++){
    bzqPrintf(LOG_INFO,"[fillAdditionalInfo] %d >> registerID: 0x%02x, offset: %d, convid: %d, size: %d\n", i, hp_registers[i].registerID, hp_registers[i].offset, hp_registers[i].convid, hp_registers[i].size);
  }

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
  cfg.mqtt_frequency  = prefs.getInt("mqtt_frequency", 300);
  cfg.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devMAC + "/lastwill";
  cfg.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devMAC + "/readings";
  cfg.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devMAC + "/log";
  cfg.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devMAC + "/config/show";
  cfg.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devMAC + "/power";
  cfg.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devMAC + "/config/load";

  cfg.hp_device_id = prefs.getString("hp_device_id", "New heat pump");
  cfg.hp_frequency = prefs.getInt("hp_frequency", 60);
  cfg.hp_query_rerty = prefs.getInt("hp_qry_rerty", 1);
  cfg.hp_model = prefs.getString("hp_model", "");
  cfg.hp_rxPin = prefs.getInt("hp_rxPin", 36);
  cfg.hp_txPin = prefs.getInt("hp_txPin", 26);
  size_t hp_keys_len = prefs.getBytesLength("hp_keys");
  bzqPrintf(LOG_INFO,"[loadConfig] hp_keys_len = %d\t #items = %d\n", hp_keys_len, hp_keys_len / sizeof(uint32_t));
  //delete[] cfg.hp_keys; // Free previously allocated memory if any
  //cfg.hp_keys = new uint32_t[(hp_keys_len / sizeof(uint32_t))]; // Allocate memory for the keys
  //prefs.getBytes("hp_keys", cfg.hp_keys, hp_keys_len);
  if (hp_keys_len != 0) {
    cfg.hp_keys.resize(hp_keys_len / sizeof(uint32_t));
    prefs.getBytes("hp_keys", cfg.hp_keys.data(), hp_keys_len);
  }
  else {
    bzqPrintf(LOG_DEBUG, "[loadConfig] Key not found in NVS or is empty.\n");
    prefs.end();
    return;
  }
  //structRegister* reg = new structRegister[hp_keys_len / sizeof(uint32_t)]; // Allocate memory for the structRegister array
  
  fillAdditionalInfo(cfg);
  
  /*
  JsonDocument doc;
  DeserializationError error;
  // load JSON file with models of pumps to get pump ID and pump protocol
  if (!LittleFS.begin(true)){
    Serial.println("[loadConfig] LittleFS mount failed");
    return;
  }
  
  File jsonFile = LittleFS.open("/hp/models.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig] can't open JSON file with pumps models\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig] file with pumps models is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }

  JsonArray array = doc["models"];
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
    cfg.hp_model_id = -1;  
    cfg.hp_protocol = -1;
    Serial.printf("[loadConfig] can't find in file /hp/models.json pump definition for name: %s\n", cfg.hp_model.c_str());
    return;
  }
  Serial.printf("[loadConfig] Pump ID: %d\tProtocol: %d\n", cfg.hp_model_id, cfg.hp_protocol);

  // load JSON file with configuration to get labels for registers
  jsonFile = LittleFS.open("/hp/catalog.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig] can't open JSON file with registers catalog\n");
    return; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig] file with registers catalog is not correct JSON file. error: %s\n", error.c_str());
    return; 
  }
  array = doc["entries"];

  hp_registers.clear();
  hp_registers.reserve(hp_keys_len / sizeof(uint32_t));
  
  boolean foundRegister;
  boolean foundModel;
  for (int i = 0; i < hp_keys_len / sizeof(uint32_t); i++) {
    uint32_t key = cfg.hp_keys[i];
    Serial.printf("[loadConfig] handling key number %d with value %d\n", i, cfg.hp_keys[i]);

    structRegister r{};
    r.registerID = (key >> 24);
    r.offset = (key >> 16) & 0xFF;
    r.convid = (key >> 4) & 0x3FF;
    r.size = (key & 0xF);

    // find respective register definition 
    foundRegister = false;
    for (JsonObject reg_def : array) {
      foundModel = false;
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
          Serial.printf("[loadConfig] for RegID: %d Offset: %d Conv: %d Size: %d Label is: %s\n", r.registerID, r.offset, r.convid, r.size, r.label.c_str());
          break;
        }
      }
      // if(!foundModel)
        // Serial.printf("[loadConfig] can't find pump model ID %d in file /hp/config.json registers definition for RegID: %d Offset: %d Conv: %d Size: %d\n", cfg.hp_model_id, r.registerID, r.offset, r.convid, r.size);
    }
    if (!foundRegister){
      Serial.printf("[loadConfig] can't find register in file /hp/config.json for RegID: %d Offset: %d Conv: %d Size: %d\n", r.registerID, r.offset, r.convid, r.size);
      return;
    }
    
    // reg[i].label = strdup("Default Label"); // Placeholder, should be replaced with actual label if available
    // Store the structRegister in a list or array as needed. This is just an example and will depend on how you want to manage the structRegister structures.
    // hp_registers.push_back(r);
  } 
  // File catalogJsonFile = LittleFS.open("/hp/catalog.json", "r");
  */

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
  prefs.putInt("mqtt_frequency", cfg.mqtt_frequency);
  // prefs.putString("mqtt_lastwill", cfg.mqtt_topic_lastwill);
  // prefs.putString("mqtt_pub_read", cfg.mqtt_topic_publ_reading);
  // prefs.putString("mqtt_pub_log", cfg.mqtt_topic_publ_log);
  // prefs.putString("mqtt_pub_conf", cfg.mqtt_topic_publ_conf);
  // prefs.putString("mqtt_sub_power", cfg.mqtt_topic_subs_power);
  // prefs.putString("mqtt_sub_config", cfg.mqtt_topic_subs_config);
  
  prefs.putString("hp_device_id", cfg.hp_device_id);
  prefs.putInt("hp_frequency", cfg.hp_frequency);
  prefs.putInt("hp_qry_rerty", cfg.hp_query_rerty);
  prefs.putInt("hp_rxPin", cfg.hp_rxPin);
  prefs.putInt("hp_txPin", cfg.hp_txPin);
  prefs.putString("hp_model", cfg.hp_model);

  if (!cfg.hp_keys.empty()){
    size_t keys_size = cfg.hp_keys.size() * sizeof(uint32_t);
    size_t saved_size = prefs.putBytes("hp_keys", cfg.hp_keys.data(), keys_size);
    if (saved_size != keys_size)
      bzqPrintf(LOG_INFO,"[saveConfig] Error: Writen data size (%d) is different than size of keys (%d) to be written!\n", saved_size, keys_size);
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

void restoreLKGconfig() {
  Preferences prefs;
  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
 
  bzqPrintf(LOG_INFO,"[restoreLKGconfig] beginning of Last Known Good configuration restore!\n");

  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), true); // read-only
  
  if (!loadConfig_LKG()){ // just to be secure - let's load recent version Last Known Good config from NVS
    bzqPrintf(LOG_INFO,"[restoreLKGconfig] ERROR: load Last Known Good config from NVS failed! can't restore\n");
    return; 
  } 
      
  bzqPrintf(LOG_INFO,"[restoreLKGconfig] recent version of Last Known Good config read from NVS!\n");

  prefs.putString("device_name", cfg_LKG.device_name);
  prefs.putString("ntp_server1", cfg_LKG.ntp_server1);
  prefs.putString("ntp_server2", cfg_LKG.ntp_server2);
  prefs.putString("ntp_tz", cfg_LKG.ntp_tz);
  prefs.putInt("screen_timeout", cfg_LKG.device_screen_timeout);

  /*
  prefs.putString("wifi_ssid", cfg.wifi_ssid);
  prefs.putString("wifi_pass", cfg.wifi_password);
  prefs.putBool("wifi_dhcp", cfg.wifi_useDHCP);
  prefs.putString("wifi_ip", cfg.wifi_staticIP);
  prefs.putString("wifi_gw", cfg.wifi_gateway);
  prefs.putString("wifi_sn", cfg.wifi_subnet);
  prefs.putString("wifi_dns1", cfg.wifi_dns1);
  prefs.putString("wifi_dns2", cfg.wifi_dns2);

  prefs.putString("mqtt_server", cfg.mqtt_server);
  prefs.putInt("mqtt_port", cfg.mqtt_port);
  prefs.putString("mqtt_user", cfg.mqtt_user);
  prefs.putString("mqtt_password", cfg.mqtt_password);
  */
  /*
  prefs.putString("mqtt_lastwill", String(MQTTtopicPrefix) + "/" + devIDhex + "/lastwill");
  prefs.putString("mqtt_pub_read", String(MQTTtopicPrefix) + "/" + devIDhex + "/readings");
  prefs.putString("mqtt_pub_log", String(MQTTtopicPrefix) + "/" + devIDhex + "/log");
  prefs.putString("mqtt_pub_conf", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/show");
  prefs.putString("mqtt_sub_power", String(MQTTtopicPrefix) + "/" + devIDhex + "/power");
  prefs.putString("mqtt_sub_config", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/load");
  */

  // need to update below cfg values because they are derived from other config variables.
  cfg_LKG.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devMAC + "/lastwill";
  cfg_LKG.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devMAC + "/readings";
  cfg_LKG.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devMAC + "/log";
  cfg_LKG.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devMAC + "/config/show";
  cfg_LKG.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devMAC + "/power";
  cfg_LKG.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devMAC + "/config/load";
  
  prefs.putString("hp_device_id", cfg_LKG.hp_device_id);
  prefs.putInt("hp_frequency", cfg_LKG.hp_frequency);
  prefs.putInt("hp_qry_rerty", cfg_LKG.hp_query_rerty);
  prefs.putInt("hp_rxPin", cfg_LKG.hp_rxPin);
  prefs.putInt("hp_txPin", cfg_LKG.hp_txPin);
  prefs.putString("hp_model", cfg_LKG.hp_model);

  if (!cfg_LKG.hp_keys.empty()){
    size_t keys_size = cfg_LKG.hp_keys.size() * sizeof(uint32_t);
    size_t saved_size = prefs.putBytes("hp_keys", cfg_LKG.hp_keys.data(), keys_size);
    if (saved_size != keys_size)
      bzqPrintf(LOG_INFO,"[restoreLKGconfig] Error: Writen data size (%d) is different than size of keys (%d) to be written!\n", saved_size, keys_size);
  }
  //prefs.putBytes("hp_keys", cfg.hp_keys, sizeof(cfg.hp_keys)); 
  
  prefs.end();

  bzqPrintf(LOG_INFO,"[restoreLKGconfig] data restored and ESP32 will reboot now in 5 seconds!\n");
  delay(5000);
  esp_restart();
}

JsonDocument configToJson(const ESP32Config& c, const char* type = "current", bool includeSecrets = false){
  
  JsonDocument xJsonConfig;

  xJsonConfig["schema"]      = 1;
  xJsonConfig["config_type"] = type;                       // "current", "lkg" or "pending"
  xJsonConfig["mac"]         = WiFi.macAddress();

  JsonObject o = xJsonConfig["config"].to<JsonObject>();
  o["device_name"]           = c.device_name;
  o["device_screen_timeout"] = c.device_screen_timeout;

  JsonObject ntp = o["ntp"].to<JsonObject>();
  ntp["tz"]      = c.ntp_tz;
  ntp["server1"] = c.ntp_server1;
  ntp["server2"] = c.ntp_server2;

  JsonObject mqtt = o["mqtt"].to<JsonObject>();
  mqtt["server"] = c.mqtt_server;
  mqtt["port"]   = c.mqtt_port;
  mqtt["user"]   = c.mqtt_user;
  if (includeSecrets)
    mqtt["password"] = c.mqtt_password;
  mqtt["buf_size"]  = c.mqtt_buf_size;
  mqtt["frequency"] = c.mqtt_frequency;

  JsonObject hp = o["hp"].to<JsonObject>();
  hp["device_id"] = c.hp_device_id;
  hp["frequency"] = c.hp_frequency;
  hp["qry_rerty"] = c.hp_query_rerty;
  hp["rx_pin"]    = c.hp_rxPin;
  hp["tx_pin"]    = c.hp_txPin;
  hp["model"]     = c.hp_model;
  JsonArray keys = hp["keys"].to<JsonArray>();
  for (uint32_t k : c.hp_keys)
    keys.add(k);

  JsonArray regs = hp["registers"].to<JsonArray>();
  for (uint32_t k : c.hp_keys) {
    JsonObject r = regs.add<JsonObject>();
    char reg[8];
    structRegister x_reg = regFromKey(k);
    snprintf(reg, sizeof(reg), "0x%02X", (unsigned)(x_reg.registerID));
    r["reg"]    = String(reg);                              // "0x10", same notation as the definition files
    r["offset"] = x_reg.offset;
    r["conv"]   = x_reg.convid;
    r["size"]   = x_reg.size;
  }

  addDeviceStatus(xJsonConfig);
  return xJsonConfig;
}

void configPrint(ESP32Config x_cfg){
  bzqPrintf(LOG_INFO,"configPrint:\n------------------------------\n");
  bzqPrintf(LOG_INFO,"device_name:\t%s\n", x_cfg.device_name.c_str());
  bzqPrintf(LOG_INFO,"ntp_tz:\t%s\n", x_cfg.ntp_tz.c_str());
  bzqPrintf(LOG_INFO,"ntp_server1:\t%s\n", x_cfg.ntp_server1.c_str());
  bzqPrintf(LOG_INFO,"ntp_server2:\t%s\n", x_cfg.ntp_server2.c_str());
  bzqPrintf(LOG_INFO,"device_screen_timeout:\t%d\n", x_cfg.device_screen_timeout);

  // WiFi and IP configuration
  bzqPrintf(LOG_INFO,"wifi_ssid:\t%s\n", x_cfg.wifi_ssid.c_str());
  bzqPrintf(LOG_INFO,"wifi_password:\t%s\n", x_cfg.wifi_password.c_str());
  bzqPrintf(LOG_INFO,"wifi_useDHCP:\t%d\n", x_cfg.wifi_useDHCP);
  bzqPrintf(LOG_INFO,"wifi_staticIP:\t%s\n", x_cfg.wifi_staticIP.c_str());
  bzqPrintf(LOG_INFO,"wifi_gateway:\t%s\n", x_cfg.wifi_gateway.c_str());
  bzqPrintf(LOG_INFO,"wifi_subnet:\t%s\n", x_cfg.wifi_subnet.c_str());
  bzqPrintf(LOG_INFO,"wifi_dns1:\t%s\n", x_cfg.wifi_dns1.c_str());
  bzqPrintf(LOG_INFO,"wifi_dns2:\t%s\n", x_cfg.wifi_dns2.c_str());
  
  // MQTT
  bzqPrintf(LOG_INFO,"mqtt_server:\t%s\n", x_cfg.mqtt_server.c_str());
  bzqPrintf(LOG_INFO,"mqtt_port:\t%d\n", x_cfg.mqtt_port);
  bzqPrintf(LOG_INFO,"mqtt_user:\t%s\n", x_cfg.mqtt_user.c_str());
  bzqPrintf(LOG_INFO,"mqtt_password:\t%s\n", x_cfg.mqtt_password.c_str());
  bzqPrintf(LOG_INFO,"mqtt_buf_size:\t%d\n", x_cfg.mqtt_buf_size);
  bzqPrintf(LOG_INFO,"mqtt_frequency:\t%d\n", x_cfg.mqtt_frequency);
  bzqPrintf(LOG_INFO,"mqtt_topic_lastwill:\t%s\n", x_cfg.mqtt_topic_lastwill.c_str());
  bzqPrintf(LOG_INFO,"mqtt_topic_publ_reading:\t%s\n", x_cfg.mqtt_topic_publ_reading.c_str());
  bzqPrintf(LOG_INFO,"mqtt_topic_publ_log:\t%s\n", x_cfg.mqtt_topic_publ_log.c_str());
  bzqPrintf(LOG_INFO,"mqtt_topic_publ_conf:\t%s\n", x_cfg.mqtt_topic_publ_conf.c_str());
  bzqPrintf(LOG_INFO,"mqtt_topic_subs_power:\t%s\n", x_cfg.mqtt_topic_subs_power.c_str());
  bzqPrintf(LOG_INFO,"mqtt_topic_subs_config:\t%s\n", x_cfg.mqtt_topic_subs_config.c_str());

  // Heat Pump
  bzqPrintf(LOG_INFO,"hp_device_id:\t%s\n", x_cfg.hp_device_id.c_str()); // identifier of heat-pump
  bzqPrintf(LOG_INFO,"hp_frequency:\t%d\n", x_cfg.hp_frequency); // ms between two queries of all registries
  bzqPrintf(LOG_INFO,"hp_qry_rerty:\t%d\n", x_cfg.hp_query_rerty);
  bzqPrintf(LOG_INFO,"hp_rxPin:\t%d\n", x_cfg.hp_rxPin);       // Pin connected to the TX pin of X10A
  bzqPrintf(LOG_INFO,"hp_txPin:\t%d\n", x_cfg.hp_txPin);       // Pin connected to the RX pin of X10A
  bzqPrintf(LOG_INFO,"hp_model:\t%s\n", x_cfg.hp_model.c_str());       // Heat pump model
  bzqPrintf(LOG_INFO,"hp_model_id:\t%d\n", x_cfg.hp_model_id);
  bzqPrintf(LOG_INFO,"hp_protocol:\t%c\n", x_cfg.hp_protocol);      // Heat pump protocol
  // std::vector<uint32_t> hp_keys;
  for (uint32_t k : x_cfg.hp_keys)
    bzqPrintf(LOG_INFO,"\thp_key:%lu\n", k);

}

