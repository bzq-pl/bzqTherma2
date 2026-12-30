#include <PubSubClient.h>

WiFiClient espClient;
PubSubClient MQTTclient(espClient);

void mqttCallback(char *topic, byte *payload, unsigned int length);

bool mqttIsConnected(TickType_t x_wait = pdMS_TO_TICKS(100)) {
  if (xSemaphoreTakeRecursive(xMqttMutex, x_wait) != pdTRUE)   // mutex block section
    return false;                  // lock is busy (someone is connecting or publishing): treat as "not connected now"
  bool x_connected = MQTTclient.connected();
  xSemaphoreGiveRecursive(xMqttMutex);                       // mutex release section
  return x_connected;
}

bool mqttConnect() {

  static String s_server; // it must be static becaue it's used for setServer and
                          // this variable must hold value even when mqttConnect() is finished
  String x_clientId, x_server, x_user, x_pwd, x_lwtTopic, x_topicPower, x_topicConfig;
  uint16_t x_port; int x_bufSize;
  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[mqttConnect] xCfgMutex ERROR: lock timeout\n");
    // xSemaphoreGiveRecursive(xMqttMutex);
    return false;
  }
  x_clientId = cfg.device_name + ":" + cfg.hp_device_id.substring(7);
  x_server = cfg.mqtt_server;
  x_port = cfg.mqtt_port;
  x_user = cfg.mqtt_user;
  x_pwd = cfg.mqtt_password;
  x_lwtTopic = cfg.mqtt_topic_lastwill;
  x_topicPower = cfg.mqtt_topic_subs_power; 
  x_topicConfig = cfg.mqtt_topic_subs_config;
  x_bufSize = cfg.mqtt_buf_size;
  cfgUnlock();
  
  JsonDocument x_LWT_payload;
  
  if (xSemaphoreTakeRecursive(xMqttMutex, pdMS_TO_TICKS(1500)) != pdTRUE) {     // mutex block section
    bzqPrintf(LOG_DEBUG, "[mqttConnect] xMqttMutex ERROR: could not get MQTT mutex\n");
    return false;
  }
  
  // Serial.print("[mqttConnect] Connecting to MQTT server...\n");

  if (!(MQTTclient.connected())) {
    Serial.print("[mqttConnect] Attempting MQTT connection...\n");
    if (WiFi.status() != WL_CONNECTED) {
      Serial.printf("[mqttConnect] WiFi not connected!\n");
      xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
      return false;
    }
    addDeviceStatus(x_LWT_payload);
    x_LWT_payload["status"] = "Offline";
    
    String x_LWT_payload_str;
    serializeJson(x_LWT_payload, x_LWT_payload_str);
    
    if (!MQTTclient.setBufferSize(x_bufSize)) {
      bzqPrintf(LOG_INFO,"[mqttConnect] can't set MQTT buffer size to value %d\n", x_bufSize);
      xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
      return false;
    }
    s_server = x_server;                  // safe: we hold xMqttMutex here
    MQTTclient.setCallback(mqttCallback);
    MQTTclient.setKeepAlive(60);
    MQTTclient.setServer(s_server.c_str(), x_port);

    if (MQTTclient.connect(x_clientId.c_str(), x_user.c_str(), x_pwd.c_str(), x_lwtTopic.c_str(), 0, true, x_LWT_payload_str.c_str())){
      bzqPrintf(LOG_INFO,"[mqttConnect] MQTT connected as client %s\n", x_clientId.c_str());
  
      x_LWT_payload["status"] = "Online";
      x_LWT_payload_str = "";
      serializeJson(x_LWT_payload, x_LWT_payload_str);
      MQTTclient.publish(x_lwtTopic.c_str(), x_LWT_payload_str.c_str(), true);
      
      // Subscribe
      bzqPrintf(LOG_INFO,"[mqttConnect] Subscribe for topic: %s ", x_topicPower.c_str());
      // TelnetStream.printf("[mqttConnect] Subscribe for topic: %s ", x_topicPower.c_str());
      if (!MQTTclient.subscribe(x_topicPower.c_str())) {
        bzqPrintf(LOG_INFO,"failed.\n");
        // TelnetStream.printf("failed.\n\r");
      } else {
        bzqPrintf(LOG_INFO,"successful.\n");
        // TelnetStream.printf("successful.\n\r");
      }
      bzqPrintf(LOG_INFO,"[mqttConnect] Subscribe for topic: %s", x_topicConfig.c_str());
      // TelnetStream.printf("[mqttConnect] Subscribe for topic: %s", x_topicConfig.c_str());
      if (!MQTTclient.subscribe(x_topicConfig.c_str())) {
        bzqPrintf(LOG_INFO,"failed.\n");
        // TelnetStream.printf("failed.\n\r");
      } else {
        bzqPrintf(LOG_INFO,"successful.\n");
        // TelnetStream.printf("successful.\n\r");
      }
      xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
      return true;
    }
    else{
      Serial.printf("[mqttConnect] failed, rc=%d\n", MQTTclient.state());
      // TelnetStream.printf("[mqttConnect] failed, rc=%d\n\r", MQTTclient.state());
      xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
      return false;
    }
  }
  Serial.print("[mqttConnect] MQTT connection to server established.\n");
  xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section 
  return true;
}

boolean mqttReconnect(int force_disconnect) {
  if (xSemaphoreTakeRecursive(xMqttMutex, pdMS_TO_TICKS(5000)) != pdTRUE) {   // mutex block section
    bzqPrintf(LOG_DEBUG, "[mqttReconnect] xMqttMutex ERROR: could not get MQTT mutex\n");
    return false;
  }

  bzqPrintf(LOG_DEBUG, "[mqttReconnect] start\n");
  if (force_disconnect) {
    bzqPrintf(LOG_DEBUG, "[mqttReconnect] Disconnection forced\n");
    MQTTclient.disconnect();
  }

  boolean result = true;
  if (!MQTTclient.connected()) {
    Serial.printf("[mqttReconnect] not connected - reconnecting ...\n");
    result = mqttConnect();            // takes the same mutex again - fine, it's recursive
  }
  else {
    bzqPrintf(LOG_DEBUG, "[mqttReconnect] connected. leaving.\n");
  }

  xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
  return result;
}

boolean mqttPublish(String x_topic, String x_msg) {
   if (xSemaphoreTakeRecursive(xMqttMutex, pdMS_TO_TICKS(1500)) != pdTRUE) {   // mutex block section
    bzqPrintf(LOG_DEBUG, "[mqttPublish] xMqttMutex ERROR: could not get MQTT mutex\n");
    return false;
  }
  boolean result = false;
  if (!MQTTclient.connected())
    mqttConnect();
  if (MQTTclient.connected())
    result = MQTTclient.publish(x_topic.c_str(), x_msg.c_str()); 
  else {
    bzqPrintf(LOG_INFO,"[mqttPublish] failed publish to topic: %s\npayload %s\n", x_topic.c_str(), x_msg.c_str());
    result = false;
  }
  xSemaphoreGiveRecursive(xMqttMutex);  // mutex release section
  return result;
}

bool validateJsonAtribute(JsonObjectConst o, const char *atributeName, const char* atributeType, String& err){
  JsonVariantConst v = o[atributeName];
  //Serial.printf("[validateJsonAtribute] atributeName:%s atributeType:%s\n", atributeName, atributeType);

  if (v.isNull()){
    err = String(atributeName) + " is missing";
    return false;
  }
  if (strcmp(atributeType, "string")==0)
    if (!v.is<const char*>()) {
      err = String(atributeName) + " must be a string";
      return false;
    }
  else
    if (strcmp(atributeType, "number")==0)
      if (!v.is<long>()) {
        err = String(atributeName) + " must be an integer"; 
        return false;
      }
    else{
        err = String(atributeName) + " must be an integer or string but it was checked against type:" + String(atributeType); 
        return false;
    }
  return true;
}

void mqttCallback(char *topic, byte *payload, unsigned int length){
  JsonDocument payload_json;
  String messageTemp;  

  bzqPrintf(LOG_INFO,"[mqttCallback] Message arrived on topic: %s\n", topic);
  // TelnetStream.printf("[mqttCallback] Message arrived on topic: %s\n\r", topic);

  for (int i = 0; i < length; i++)
    messageTemp += (char)payload[i];

  bzqPrintf(LOG_INFO,"[mqttCallback] payload: %s\n", messageTemp.c_str());
  // TelnetStream.printf("[mqttCallback] payload: %s\n\r", messageTemp.c_str());
 
  DeserializationError error = deserializeJson(payload_json, payload, length);
  if (error){
    bzqPrintf(LOG_INFO,"[mqttCallback] Deserialization failed. Error: %s\n", error.c_str());
    // TelnetStream.printf("[mqttCallback] Deserialization failed. Error: %s\n\r", error.c_str());
    return;
  }
  bzqPrintf(LOG_INFO,"[mqttCallback] Deserialization done :-) !\n");
  // TelnetStream.printf("[mqttCallback] Deserialization done :-) !\n\r");

  if (!cfgLock()) {
    bzqPrintf(LOG_DEBUG, "[mqttCallback] xCfgMutex ERROR: lock timeout - topics read\n");
    //xSemaphoreGiveRecursive(xMqttMutex);
    return;
  }

  String x_topic_subs_power = cfg.mqtt_topic_subs_power;
  String x_topic_subs_config = cfg.mqtt_topic_subs_config;

  cfgUnlock();

  //if (strcmp(topic, cfg.mqtt_topic_subs_power.c_str()) == 0) {
  if ( x_topic_subs_power == topic) {
    // Reboot
    if (payload_json["command"] == "Reboot" /*&& payload_json["device_id"] == cfg.device_id*/){
      bzqPrintf(LOG_INFO,"[mqttCallback] Rebooting in 5 seconds !\n");
      // TelnetStream.printf("[mqttCallback] Rebooting in 5 seconds :-) !\n\r");
      delay(5000);
      esp_restart();
    }  
  } else
    if (x_topic_subs_config == topic) {
      // New config arrived
      // check if payload_joson contains all fileds
      
      if (payload_json["command"] == "show" || payload_json.size() == 0){
        // dump current config to JSON: {"currentConfig:" {JSON_with_current_config}, set of standard message footer parameters - like in LWT}
        String strCurCfg;
        if (!cfgLock()) {
          bzqPrintf(LOG_DEBUG, "[mqttCallback] xCfgMutex ERROR: lock timeout - config read\n");
          // xSemaphoreGiveRecursive(xMqttMutex);
          return;
        }

        serializeJsonPretty(configToJson(cfg), strCurCfg);
        String x_topic_publ_conf = cfg.mqtt_topic_publ_conf;

        cfgUnlock();

        // send current config to MQTT topic cfg.mqtt_topic_publ_conf
        mqttPublish(x_topic_publ_conf, strCurCfg);
        //MQTTclient.publish(cfg.mqtt_topic_publ_conf.c_str(), strCurCfg.c_str());
        return;
      }

      String jsonParseError = "OK";
      if (!validateJsonAtribute(payload_json.as<JsonObjectConst>(), "device_name", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json.as<JsonObjectConst>(), "device_screen_timeout", "number", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "tz", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "server1", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
     if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "server2", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["mqtt"].as<JsonObjectConst>(), "buf_size", "number", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "device_id", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "frequency", "number", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "model", "string", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "rx_pin", "number", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "tx_pin", "number", jsonParseError)){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!payload_json["hp"]["registers"].is<JsonArrayConst>()){
        bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. \"registers\" is not array.\n");
        return;
      };
      std::vector<uint32_t>    x_keys;
      std::vector<structRegister> x_registers;
      std::vector<uint8_t>     x_registryIDs;
      JsonArray keys = payload_json["hp"]["registers"];
      x_keys.reserve(keys.size());
      x_registers.reserve(keys.size());
      // x_keys.reserve(payload_json["hp"]["registers"].as<JsonArray>().size());
      //for (JsonObjectConst r : payload_json["hp"]["registers"].as<JsonArray>()) {
      for (JsonObjectConst xItem : keys) {
        long reg;
        if (xItem["reg"].is<const char*>())
          reg = strtol(xItem["reg"].as<const char*>(), nullptr, 0);  // "0x10" or "16"
        else
          reg = xItem["reg"] | -1;
        long off  = xItem["offset"] | -1;
        long conv = xItem["conv"]   | -1;
        long size = xItem["size"]   | -1;

        if (reg < 0 || reg > 255){
          bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad reg.\n");
          return; 
        }
        if (off < 0 || off > 255){
          bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad offset.\n");
          return;
        }
        if (conv < 0 || conv > 1023){
          bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad conv.\n");
          return;
        }
        if (size < 1 || size > 15){
          bzqPrintf(LOG_INFO,"[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad size.\n");
          return;
        }

        //uint32_t key = regKey(reg, off, conv, size);
        //((uint32_t)reg << 24) | ((uint32_t)off << 16) | ((uint32_t)conv << 4) | (uint32_t)size;
        //x_keys.push_back(key);
        
        structRegister s_reg{};
        s_reg.registerID = (uint8_t)reg;
        s_reg.offset     = (uint8_t)off;
        s_reg.convid     = (uint16_t)conv;
        s_reg.size       = (uint8_t)size;
        s_reg.label      = xItem["label"] | "";
        x_registers.push_back(s_reg);
        x_keys.push_back(regKey(reg, off, conv, size));
        if (std::find(x_registryIDs.begin(), x_registryIDs.end(), s_reg.registerID) == x_registryIDs.end())
          x_registryIDs.push_back(s_reg.registerID);
        }
      // here x_keys is ready to move into cfg. structure

      copy2LKGconfig(); // copy current config Last Knwon Good

      if (!cfgLock()) {
        bzqPrintf(LOG_DEBUG, "[mqttCallback] xCfgMutex ERROR: lock timeout - write config\n");
        // xSemaphoreGiveRecursive(xMqttMutex);
        return;
      }

      // process new config from payload_json and save it to cfg
      cfg.device_name           = payload_json["device_name"].as<String>();
      cfg.device_screen_timeout = payload_json["device_screen_timeout"];

      cfg.ntp_tz                = payload_json["ntp"]["tz"].as<String>();
      cfg.ntp_server1           = payload_json["ntp"]["server1"].as<String>();
      cfg.ntp_server2           = payload_json["ntp"]["server2"].as<String>();

      cfg.mqtt_buf_size         = payload_json["mqtt"]["buf_size"];

      cfg.hp_device_id          = payload_json["hp"]["device_id"].as<String>();
      cfg.hp_model              = payload_json["hp"]["model"].as<String>();
      cfg.hp_frequency          = payload_json["hp"]["frequency"];
      cfg.hp_rxPin              = payload_json["hp"]["rx_pin"];
      cfg.hp_txPin              = payload_json["hp"]["tx_pin"];
      
      // load cfg.hp_keys
      //cfg.hp_keys.clear();
      //cfg.hp_keys.reserve(payload_json["hp"]["registers"].as<JsonArray>().size());
      cfg.hp_keys               = std::move(x_keys);
      hp_registers              = std::move(x_registers);
      registryIDs               = std::move(x_registryIDs);


/*      
      for (JsonObjectConst r : payload_json["hp"]["registers"].as<JsonArray>()) {
        long reg;
        if (r["reg"].is<const char*>())
          reg = strtol(r["reg"].as<const char*>(), nullptr, 0);  // "0x10" or "16"
        else
          reg = r["reg"] | -1;
        long off  = r["offset"] | -1;
        long conv = r["conv"]   | -1;
        long size = r["size"]   | -1;

        if (reg < 0 || reg > 255){
          Serial.printf("[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad reg.\n");
          break; 
        }
        if (off < 0 || off > 255){
          Serial.printf("[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad offset.\n");
          break;
        }
        if (conv < 0 || conv > 1023){
          Serial.printf("[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad conv.\n");
          break;
        }
        if (size < 1 || size > 15){
          Serial.printf("[mqttCallback] Error parsing JSON config message. inside \"registers\" is bad size.\n");
          break;
        }

        uint32_t key = regKey(reg, off, conv, size);
        //((uint32_t)reg << 24) | ((uint32_t)off << 16) | ((uint32_t)conv << 4) | (uint32_t)size;
        cfg.hp_keys.push_back(key);
      }
  */
      cfgUnlock();

      saveConfig();

      // mark in NVS new configuration as pending 
      Preferences p;
      p.begin("bootguard", false);
      p.putBool("pending", true); // this is the flag showing we have new config
      p.end();
    }
  return;
}
