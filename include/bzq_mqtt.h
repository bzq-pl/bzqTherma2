#include <PubSubClient.h>

WiFiClient espClient;
PubSubClient MQTTclient(espClient);

void mqttCallback(char *topic, byte *payload, unsigned int length);

bool mqttConnect(){
  String x_clientId = cfg.device_name + ":" + cfg.hp_device_id.substring(7);
  String x_clientId = cfg.device_name + ":" + cfg.hp_device_id.substring(7);
  JsonDocument x_LWT_payload;
  struct tm timeinfo;

  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  // char devMAC[13];
  // uint8_t mac[6];
  // WiFi.macAddress(mac);
  // snprintf(devMAC, 13, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  
  MQTTclient.setBufferSize(cfg.mqtt_buf_size);
  MQTTclient.setCallback(mqttCallback);
  MQTTclient.setKeepAlive(60);
  MQTTclient.setServer(cfg.mqtt_server.c_str(), cfg.mqtt_port);

  Serial.print("[mqttConnect]: Connecting to MQTT server...\n");
  Serial.print("[mqttConnect]: Connecting to MQTT server...\n");

  int i = 0;
  int xPingResult;

  while (!MQTTclient.connected())
  {
    Serial.print("[mqttConnect]: Attempting MQTT connection...\n");
    Serial.print("[mqttConnect]: Attempting MQTT connection...\n");
    xPingResult = Ping.ping(cfg.mqtt_server.c_str());
    Serial.printf("[mqttConnect]: ping:%s result:%d\n",  cfg.mqtt_server.c_str(), xPingResult);
    Serial.printf("[mqttConnect]: ping:%s result:%d\n",  cfg.mqtt_server.c_str(), xPingResult);
    if (xPingResult == 0)
      return 0;
    addDeviceStatus(x_LWT_payload);
    /*
    x_LWT_payload["device"] = cfg.device_name;
    x_LWT_payload["MAC"] = WiFi.macAddress();
    x_LWT_payload["version"] = VERSION;
    x_LWT_payload["UpTime"] = (int64_t)esp_timer_get_time()/1000000;
    x_LWT_payload["IP"] = WiFi.localIP().toString();
    x_LWT_payload["Signal"] = WiFi.RSSI();
    x_LWT_payload["FreeMem"] = ESP.getFreeHeap();
    x_LWT_payload["connection_time_stamp"] = readLocalTime();
    */
    x_LWT_payload["status"] = "Offline";
    
    String x_LWT_payload_str;
    serializeJson(x_LWT_payload, x_LWT_payload_str);
    
    if (MQTTclient.connect(x_clientId.c_str(), cfg.mqtt_user.c_str(), cfg.mqtt_password.c_str(), cfg.mqtt_topic_lastwill.c_str(), 0, true, x_LWT_payload_str.c_str())){
      Serial.printf("[mqttConnect]: MQTT connected as client %s\n", x_clientId.c_str());
      TelnetStream.printf("[mqttConnect]: MQTT connected as client %s\n\r", x_clientId.c_str());
  
      x_LWT_payload["status"] = "Online";
      serializeJson(x_LWT_payload, x_LWT_payload_str);
      MQTTclient.publish(cfg.mqtt_topic_lastwill.c_str(), x_LWT_payload_str.c_str(), true);
      
      // Subscribe
      Serial.printf("[mqttConnect]: Subscribe for topic: %s\n", cfg.mqtt_topic_subs_power.c_str());
      Serial.printf("[mqttConnect]: Subscribe for topic: %s\n", cfg.mqtt_topic_subs_config.c_str());
      TelnetStream.printf("[mqttConnect]: Subscribe for topic: %s\n\r", cfg.mqtt_topic_subs_power.c_str());
      TelnetStream.printf("[mqttConnect]: Subscribe for topic: %s\n\r", cfg.mqtt_topic_subs_config.c_str());
      Serial.printf("[mqttConnect]: Subscribe for topic: %s\n", cfg.mqtt_topic_subs_power.c_str());
      Serial.printf("[mqttConnect]: Subscribe for topic: %s\n", cfg.mqtt_topic_subs_config.c_str());
      TelnetStream.printf("[mqttConnect]: Subscribe for topic: %s\n\r", cfg.mqtt_topic_subs_power.c_str());
      TelnetStream.printf("[mqttConnect]: Subscribe for topic: %s\n\r", cfg.mqtt_topic_subs_config.c_str());

      MQTTclient.subscribe(cfg.mqtt_topic_subs_power.c_str());
      MQTTclient.subscribe(cfg.mqtt_topic_subs_config.c_str());
      return 1;
    }
    else{
      Serial.printf("[mqttConnect]: failed, rc=%d, try again in 1 seconds\n", MQTTclient.state());
      TelnetStream.printf("[mqttConnect]: failed, rc=%d, try again in 1 seconds\n", MQTTclient.state());
      Serial.printf("[mqttConnect]: failed, rc=%d, try again in 1 seconds\n", MQTTclient.state());
      TelnetStream.printf("[mqttConnect]: failed, rc=%d, try again in 1 seconds\n", MQTTclient.state());
      delay(1000);
      if (i++ >= cfg.mqtt_number_attempts) {
        Serial.printf("[mqttConnect]: Tried 10 times, leaving now not connected to MQTT.\n");
        TelnetStream.printf("[mqttConnect]: Tried 10 times, leaving now not connected to MQTT.\n");
        Serial.printf("[mqttConnect]: Tried 10 times, leaving now not connected to MQTT.\n");
        TelnetStream.printf("[mqttConnect]: Tried 10 times, leaving now not connected to MQTT.\n");
        return 0;
      }
    }

  }
  // execution shouldn't get here. never. if we are here then someting wrong has happend.
  return 0;
}

boolean mqttReconnect(int force_disconnect){
  Serial.println("[mqttReconnect]: start");
  TelnetStream.println("[mqttReconnect]: start");
  if (force_disconnect){
    Serial.println("[mqttReconnect]: Disconnection forced");
    TelnetStream.println("[mqttReconnect]: Disconnection forced");
    MQTTclient.disconnect();
  }
  if (!MQTTclient.connected()){
    Serial.println("[mqttReconnect]: not connceted - reconnecting ...");
    TelnetStream.println("[mqttReconnect]: not connceted - reconnecting ...");
    return mqttConnect();
  }
  else{
    Serial.println("[mqttReconnect]: connceted. leaving.");
    TelnetStream.println("[mqttReconnect]: connceted. leaving.");
    return false;   //nothing to reconnect - mqtt broker disconnected!!!
  }
}

boolean mqttPublish(String x_topic, String x_msg){
  if (!MQTTclient.connected())
    mqttConnect();
  if (MQTTclient.connected()){
    return MQTTclient.publish(x_topic.c_str(), x_msg.c_str()); 
  }
  else
    return false;
}

bool validateJsonAtribute(JsonObjectConst o, const char *atributeName, const char* atributeType, String& err){
  JsonVariantConst v = o[atributeName];
  //Serial.printf("[validateJsonAtribute]: atributeName:%s atributeType:%s\n", atributeName, atributeType);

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

  Serial.printf("[mqttCallback]: Message arrived on topic: %s\n", topic);
  TelnetStream.printf("[mqttCallback]: Message arrived on topic: %s\n\r", topic);
  Serial.printf("[mqttCallback]: Message arrived on topic: %s\n", topic);
  TelnetStream.printf("[mqttCallback]: Message arrived on topic: %s\n\r", topic);

  for (int i = 0; i < length; i++)
    messageTemp += (char)payload[i];

  Serial.printf("[mqttCallback]: payload: %s\n", messageTemp.c_str());
  TelnetStream.printf("[mqttCallback]: payload: %s\n\r", messageTemp.c_str());
 
  DeserializationError error = deserializeJson(payload_json, payload, length);
  if (error){
    Serial.printf("[mqttCallback]: Deserialization failed. Error: %s\n", error.c_str());
    TelnetStream.printf("[mqttCallback]: Deserialization failed. Error: %s\n\r", error.c_str());
    Serial.printf("[mqttCallback]: Deserialization failed. Error: %s\n", error.c_str());
    TelnetStream.printf("[mqttCallback]: Deserialization failed. Error: %s\n\r", error.c_str());
    return;
  }
  Serial.printf("[mqttCallback]: Deserialization done :-) !\n");
  TelnetStream.printf("[mqttCallback]: Deserialization done :-) !\n\r");
  Serial.printf("[mqttCallback]: Deserialization done :-) !\n");
  TelnetStream.printf("[mqttCallback]: Deserialization done :-) !\n\r");

  if (strcmp(topic, cfg.mqtt_topic_subs_power.c_str()) == 0){
    // Reboot
    if (payload_json["command"] == "Reboot" /*&& payload_json["device_id"] == cfg.device_id*/){
      Serial.printf("[mqttCallback]: Rebooting in 5 seconds !\n");
      TelnetStream.printf("[mqttCallback]: Rebooting in 5 seconds :-) !\n\r");
    if (payload_json["command"] == "Reboot" /*&& payload_json["device_id"] == cfg.device_id*/){
      Serial.printf("[mqttCallback]: Rebooting in 5 seconds !\n");
      TelnetStream.printf("[mqttCallback]: Rebooting in 5 seconds :-) !\n\r");
      delay(5000);
      esp_restart();
    }  
  } else
    if (strcmp(topic, cfg.mqtt_topic_subs_config.c_str()) == 0){
      // New config arrived
      // check if payload_joson contains all fileds
      
      if (payload_json["command"] == "show" || payload_json.size() == 0){
        // dump current config to JSON: {"currentConfig:" {JSON_with_current_config}, set of standard message footer parameters - like in LWT}
        String strCurCfg;
        serializeJsonPretty(configToJson(cfg), strCurCfg);

        // send current config to MQTT topic cfg.mqtt_topic_publ_conf
        mqttPublish(cfg.mqtt_topic_publ_conf, strCurCfg);
        //MQTTclient.publish(cfg.mqtt_topic_publ_conf.c_str(), strCurCfg.c_str());
      }

      String jsonParseError = "OK";
      if (!validateJsonAtribute(payload_json.as<JsonObjectConst>(), "device_name", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json.as<JsonObjectConst>(), "device_screen_timeout", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "tz", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "server1", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
     if (!validateJsonAtribute(payload_json["ntp"].as<JsonObjectConst>(), "server2", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["mqtt"].as<JsonObjectConst>(), "buf_size", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["mqtt"].as<JsonObjectConst>(), "number_attempts", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "device_id", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "frequency", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "model", "string", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "rx_pin", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!validateJsonAtribute(payload_json["hp"].as<JsonObjectConst>(), "tx_pin", "number", jsonParseError)){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. %s\n", jsonParseError.c_str());
        return;
      };
      if (!payload_json["hp"]["registers"].is<JsonArrayConst>()){
        Serial.printf("[mqttCallback]: Error parsing JSON config message. \"registers\" is not array.\n");
        return;
      };

      copy2LKGconfig(); // copy current config Last Knwon Good

      // process new config from payload_json and save it to cfg
      cfg.device_name = payload_json["device_name"].as<String>();
      cfg.device_screen_timeout = payload_json["device_screen_timeout"];

      cfg.ntp_tz = payload_json["ntp"]["tz"].as<String>();
      cfg.ntp_server1 = payload_json["ntp"]["server1"].as<String>();
      cfg.ntp_server2 = payload_json["ntp"]["server2"].as<String>();

      cfg.mqtt_buf_size = payload_json["mqtt"]["buf_size"];
      cfg.mqtt_number_attempts = payload_json["mqtt"]["number_attempts"];

      cfg.hp_device_id = payload_json["hp"]["device_id"].as<String>();
      cfg.hp_model = payload_json["hp"]["model"].as<String>();
      cfg.hp_frequency = payload_json["hp"]["frequency"];
      cfg.hp_rxPin = payload_json["hp"]["rx_pin"];
      cfg.hp_txPin = payload_json["hp"]["tx_pin"];
      
      // load cfg.hp_keys
      cfg.hp_keys.clear();
      cfg.hp_keys.reserve(payload_json["hp"]["registers"].as<JsonArray>().size());
      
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
          Serial.printf("[mqttCallback]: Error parsing JSON config message. inside \"registers\" is bad reg.\n");
          break; 
        }
        if (off < 0 || off > 255){
          Serial.printf("[mqttCallback]: Error parsing JSON config message. inside \"registers\" is bad offset.\n");
          break;
        }
        if (conv < 0 || conv > 1023){
          Serial.printf("[mqttCallback]: Error parsing JSON config message. inside \"registers\" is bad conv.\n");
          break;
        }
        if (size < 1 || size > 15){
          Serial.printf("[mqttCallback]: Error parsing JSON config message. inside \"registers\" is bad size.\n");
          break;
        }

        uint32_t key = ((uint32_t)reg << 24) | ((uint32_t)off << 16) | ((uint32_t)conv << 4) | (uint32_t)size;
        cfg.hp_keys.push_back(key);
      }
      saveConfig();

      // mark in NVS new configuration as pending 
      Preferences p;
      p.begin("bootguard", false);
      p.putBool("pending", true); // this is the flag showing we have new config
      p.end();
    }
  return;
}
