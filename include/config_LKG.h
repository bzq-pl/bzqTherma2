boolean loadConfig_LKG() {
  Preferences prefs;
  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
 
  if (!prefs.begin((String(CONFIG_NVS_NAMESPACE).substring(0,10) + "LG").c_str(), true)){
    return false;
  } // read-only
  
  cfg_LKG.device_name     = prefs.getString("device_name", DEVICE_NAME);
  cfg_LKG.ntp_server1     = prefs.getString("ntp_server1", "pool.ntp.org");
  cfg_LKG.ntp_server2     = prefs.getString("ntp_server2", "tempus1.gum.gov.pl");
  cfg_LKG.ntp_tz          = prefs.getString("ntp_tz", "CET-1CEST,M3.5.0,M10.5.0/3");
  cfg_LKG.device_screen_timeout = prefs.getInt("screen_timeout", 10);

  /*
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
  */
  cfg_LKG.mqtt_buf_size   = prefs.getUInt("mqtt_buf_size", 32768);
  cfg_LKG.mqtt_number_attempts = prefs.getInt("mqtt_attempts",3);
  cfg_LKG.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devMAC + "/lastwill";
  cfg_LKG.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devMAC + "/readings";
  cfg_LKG.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devMAC + "/log";
  cfg_LKG.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devMAC + "/config/show";
  cfg_LKG.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devMAC + "/power";
  cfg_LKG.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devMAC + "/config/load";

  cfg_LKG.hp_device_id = prefs.getString("hp_device_id", "New heat pump");
  cfg_LKG.hp_frequency = prefs.getInt("hp_frequency", 60);
  cfg_LKG.hp_query_rerty = prefs.getInt("hp_qry_rerty", 1);
  cfg_LKG.hp_model = prefs.getString("hp_model", "");
  cfg_LKG.hp_rxPin = prefs.getInt("hp_rxPin");
  cfg_LKG.hp_txPin = prefs.getInt("hp_txPin");
  size_t hp_keys_len = prefs.getBytesLength("hp_keys");
  Serial.printf("[loadConfig_LKG]: hp_keys_len = %d\t #items = %d\n", hp_keys_len, hp_keys_len / sizeof(uint32_t));
  //delete[] cfg.hp_keys; // Free previously allocated memory if any
  //cfg.hp_keys = new uint32_t[(hp_keys_len / sizeof(uint32_t))]; // Allocate memory for the keys
  //prefs.getBytes("hp_keys", cfg.hp_keys, hp_keys_len);
  if (hp_keys_len != 0) {
    cfg_LKG.hp_keys.resize(hp_keys_len / sizeof(uint32_t));
    prefs.getBytes("hp_keys", cfg_LKG.hp_keys.data(), hp_keys_len);
  }
  else {
    Serial.println("Klucz nie istnieje w NVS lub jest pusty!");
    prefs.end();
    return false;
  }
  //strRegister* reg = new strRegister[hp_keys_len / sizeof(uint32_t)]; // Allocate memory for the strRegister array
  
  fillAdditionalInfo(cfg_LKG);
  
  /*
  File jsonFile;
  JsonDocument doc;
  JsonArray array;
  DeserializationError error;
  // load JSON file with models of pumps to get pump ID and pump protocol
  if (!LittleFS.begin(true)){
    Serial.println("[loadConfig_LKG]: LittleFS mount failed");
    return false;
  }

  jsonFile = LittleFS.open("/hp/models.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig_LKG]: can't open JSON file with pumps models\n");
    return false; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig_LKG]: file with pumps models is not correct JSON file. error: %s\n", error.c_str());
    return false; 
  }
  array = doc["models"];
  boolean foundPump = false;
  for (JsonObject pump : array) {
    if (pump["name"] == cfg_LKG.hp_model){
      cfg_LKG.hp_model_id = pump["id"];  
      cfg_LKG.hp_protocol = pump["protocol"];
      foundPump = true;
      break;
    }
  }
  if (!foundPump){
    Serial.printf("[loadConfig_LKG]: can't find in file /hp/models.json pump definition for name: %s\n", cfg_LKG.hp_model.c_str());
    return false;
  }
  Serial.printf("[loadConfig_LKG]: Pump ID: %d\tProtocol: %d\n", cfg_LKG.hp_model_id, cfg_LKG.hp_protocol);

  // load JSON file with configuration to get labels for registers
  jsonFile = LittleFS.open("/hp/catalog.json", "r");
  if (!jsonFile){
    Serial.printf("[loadConfig_LKG]: can't open JSON file with registers catalog\n");
    return false; 
  }
  error = deserializeJson(doc, jsonFile);
  jsonFile.close();
  if (error){
    Serial.printf("[loadConfig_LKG]: file with registers catalog is not correct JSON file. error: %s\n", error.c_str());
    return false ; 
  }
  array = doc["entries"];

  hp_registers.clear();
  hp_registers.reserve(hp_keys_len / sizeof(uint32_t));

  for (int i = 0; i < hp_keys_len / sizeof(uint32_t); i++) {
    uint32_t key = cfg_LKG.hp_keys[i];
    Serial.printf("[loadConfig_LKG]: handling key number %d with value %d\n", i, cfg_LKG.hp_keys[i]);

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
          if (model == cfg_LKG.hp_model_id){
            r.label = reg_def["label"] | "";
            hp_registers.push_back(r);
            foundModel = true;
            break;          
          }
        }
        if (foundModel){ 
          Serial.printf("[loadConfig_LKG]: for RegID: %d Offset: %d Conv: %d Size: %d Label is: %s\n", r.registerID, r.offset, r.convid, r.size, r.label.c_str());
          break;
        }
      }
      // if(!foundModel)
        // Serial.printf("[loadConfig]: can't find pump model ID %d in file /hp/config.json registers definition for RegID: %d Offset: %d Conv: %d Size: %d\n", cfg.hp_model_id, r.registerID, r.offset, r.convid, r.size);
    }
    if (!foundRegister){
      Serial.printf("[loadConfig_LKG]: can't find register in file /hp/config.json for RegID: %d Offset: %d Conv: %d Size: %d\n", r.registerID, r.offset, r.convid, r.size);
      return false;
    }
    
    // reg[i].label = strdup("Default Label"); // Placeholder, should be replaced with actual label if available
    // Store the strRegister in a list or array as needed. This is just an example and will depend on how you want to manage the strRegister structures.
    hp_registers.push_back(r);
  } 
  // File catalogJsonFile = LittleFS.open("/hp/catalog.json", "r");
  */
  prefs.end();
  return true;
}

void saveConfig_LKG() {
  Preferences prefs;
  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
 
  prefs.begin((String(CONFIG_NVS_NAMESPACE).substring(0,10) + "LG").c_str(), true); // read-only
  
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
  prefs.putInt("mqtt_attempts",cfg_LKG.mqtt_number_attempts);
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
      Serial.printf("[saveConfig_lkg]: Error: Writen data size (%d) is different than size of keys (%d) to be written!\n", saved_size, keys_size);
  }
  //prefs.putBytes("hp_keys", cfg.hp_keys, sizeof(cfg.hp_keys)); 
  
  prefs.end();
}

void copy2LKGconfig(){
  
  cfg_LKG.device_name = cfg.device_name;
  cfg_LKG.ntp_server1 = cfg.ntp_server1;
  cfg_LKG.ntp_server2 = cfg.ntp_server2;
  cfg_LKG.ntp_tz = cfg.ntp_tz;
  cfg_LKG.device_screen_timeout = cfg.device_screen_timeout;

  cfg_LKG.mqtt_number_attempts = cfg.mqtt_number_attempts;

  cfg_LKG.hp_device_id = cfg.hp_device_id;
  cfg_LKG.hp_frequency = cfg.hp_frequency;
  cfg_LKG.hp_query_rerty = cfg.hp_query_rerty;
  cfg_LKG.hp_rxPin = cfg.hp_rxPin;
  cfg_LKG.hp_txPin = cfg.hp_txPin;
  cfg_LKG.hp_model = cfg.hp_model;

  if (!cfg.hp_keys.empty()){
    cfg_LKG.hp_keys = cfg.hp_keys;
  }
  Serial.printf("[copy2LKGconfig]: copy configuration to Last Knowo Good area done.\n");

}
