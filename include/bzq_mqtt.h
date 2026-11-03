#include <PubSubClient.h>

WiFiClient espClient;
PubSubClient MQTTclient(espClient);

void mqttCallback(char *topic, byte *payload, unsigned int length);

bool mqttConnect(){
  String x_clientId = cfg.device_name + ":" + cfg.hp_device_id.substring(7);
  JsonDocument x_LWT_payload;
  struct tm timeinfo;

  char devMAC[13];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(devMAC, 13, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  
  MQTTclient.setBufferSize(cfg.mqtt_buf_size);
  MQTTclient.setCallback(mqttCallback);
  MQTTclient.setKeepAlive(60);
  MQTTclient.setServer(cfg.mqtt_server.c_str(), cfg.mqtt_port);

  Serial.print("[mqttConnect]: Connecting to MQTT server...\n");

  int i = 0;
  int xPingResult;

  while (!MQTTclient.connected())
  {
    Serial.print("[mqttConnect]: Attempting MQTT connection...\n");
    xPingResult = Ping.ping(cfg.mqtt_server.c_str());
    Serial.printf("[mqttConnect]: ping:%s result:%d\n",  cfg.mqtt_server.c_str(), xPingResult);
    if (xPingResult == 0)
      return 0;
    x_LWT_payload["device"] = cfg.device_name;
    x_LWT_payload["MAC"] = devMAC;
    x_LWT_payload["version"] = VERSION;
    x_LWT_payload["UpTime"] = (int64_t)esp_timer_get_time()/1000000;
    x_LWT_payload["IP"] = WiFi.localIP().toString();
    x_LWT_payload["Signal"] = WiFi.RSSI();
    x_LWT_payload["FreeMem"] = ESP.getFreeHeap();
    x_LWT_payload["connection time stamp"] = readLocalTime();
    x_LWT_payload["status"] = "Offline";
    
    String x_LWT_payload_str;
    serializeJson(x_LWT_payload, x_LWT_payload_str);
    
    if (MQTTclient.connect(x_clientId.c_str(), cfg.mqtt_user.c_str(), cfg.mqtt_password.c_str(), cfg.mqtt_topic_lastwill.c_str(), 0, true, x_LWT_payload_str.c_str())){
      Serial.println("[mqttConnect]: MQTT connected!");
      TelnetStream.println("[mqttConnect]: MQTT connected!");
  
      x_LWT_payload["status"] = "Online";
      serializeJson(x_LWT_payload, x_LWT_payload_str);
      MQTTclient.publish(cfg.mqtt_topic_lastwill.c_str(), x_LWT_payload_str.c_str(), true);
      
      // Subscribe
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
      delay(1000);
      if (i++ >= cfg.mqtt_number_attempts) {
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

void mqttCallback(char *topic, byte *payload, unsigned int length){
  JsonDocument payload_json;
  String messageTemp;  

  Serial.printf("[mqttCallback]: Message arrived on topic: %s\n", topic);
  TelnetStream.printf("[mqttCallback]: Message arrived on topic: %s\n\r", topic);

  for (int i = 0; i < length; i++)
    messageTemp += (char)payload[i];

  Serial.printf("[mqttCallback]: payload: %s\n", messageTemp);
  TelnetStream.printf("[mqttCallback]: payload: %s\n\r", messageTemp);
 
  DeserializationError error = deserializeJson(payload_json, payload, length);
  if (error){
    Serial.printf("[mqttCallback]: Deserialization failed. Error: %s\n", error.c_str());
    TelnetStream.printf("[mqttCallback]: Deserialization failed. Error: %s\n\r", error.c_str());
    return;
  }
  Serial.printf("[mqttCallback]: Deserialization done :-) !\n");
  TelnetStream.printf("[mqttCallback]: Deserialization done :-) !\n\r");

  if (strcmp(topic, cfg.mqtt_topic_subs_power.c_str()) == 0){
    // Reboot
    if (payload_json["command"] == "Reboot" /*&& payload_json["device_id"] == cfg.device_id*/){
      Serial.printf("[mqttCallback]: Rebooting in 5 seconds !\n");
      TelnetStream.printf("[mqttCallback]: Rebooting in 5 seconds :-) !\n\r");
      delay(5000);
      esp_restart();
    }  
  } else
    if (strcmp(topic, cfg.mqtt_topic_subs_config.c_str()) == 0){
      // New config

    }
  return;
}
