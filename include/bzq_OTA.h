#include <ArduinoOTA.h>
#include <TelnetStream.h>

/*
pio run -e m5stack-core2 -v -t uploadfs --upload-port 10.0.0.228     # filesystem image
pio run -e m5stack-core2 -v -t upload  --upload-port 10.0.0.228     # firmware
*/

unsigned long OTAonStartTime;

void ota_handle( void * parameter ) {
  for (;;) {
    ArduinoOTA.handle();
    delay(1500);
  }
}

void setupOTA(const char* nameprefix) {
  // Configure the hostname
  uint16_t maxlen = strlen(nameprefix) + 7;
  char *fullhostname = new char[maxlen];
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(fullhostname, maxlen, "%s-%02x%02x%02x", nameprefix, mac[3], mac[4], mac[5]);
  ArduinoOTA.setHostname(fullhostname);

  delete[] fullhostname;
  
/*
  // Wait for connection
  while (WiFi.waitForConnectResult() != WL_CONNECTED) {
    Serial.println("[setupOTA]:Connection Failed! Rebooting...");
    delay(5000);
    ESP.restart();
  }
*/
  if (WiFi.waitForConnectResult() != WL_CONNECTED) {
    return;
  }
  // Port defaults to 3232
  // ArduinoOTA.setPort(3232); // Use 8266 port if you are working in Sloeber IDE, it is fixed there and not adjustable

  // No authentication by default
  // ArduinoOTA.setPassword("admin");

  // Password can be set with it's md5 value as well
  // MD5(admin) = 21232f297a57a5a743894a0e4a801fc3
  // ArduinoOTA.setPasswordHash("21232f297a57a5a743894a0e4a801fc3");

  ArduinoOTA.onStart([]() {
  //NOTE: make .detach() here for all functions called by Ticker.h library - not to interrupt transfer process in any way.
    String type;
    OTAonStartTime = millis();
    if (ArduinoOTA.getCommand() == U_FLASH) {
      type = "sketch";
    } else {                      // U_SPIFFS: filesystem image (LittleFS)
      type = "filesystem";
      LittleFS.end();             // unmount before the partition is overwritten
    }
  
    // NOTE: if updating SPIFFS this would be the place to unmount SPIFFS using SPIFFS.end()
    TelnetStream.println("Start updating " + type);
    //Serial.println("Start updating " + type);
    //busy = true;
  });
  
  ArduinoOTA.onEnd([]() {
    TelnetStream.printf("\nDone!!!\n\rTotal transfer time: %d[sek]\n",(millis() - OTAonStartTime)/1000);

    //Serial.println("\nDone!!!");
    //busy = false;
  });
  
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    int x_progress = (progress / (total / 100));
    int baud_rate;
    int rem_time;
    if (millis() >= OTAonStartTime + 3000)
      baud_rate = ((progress * 1000)/ (millis() - OTAonStartTime))/1024;
    else
      baud_rate = -1;
    
    if (baud_rate > 0) 
      rem_time = ((total-progress)/1024)/baud_rate;
    else
      rem_time = -1;
    
    char str_progress[] = "                                                            ";
    for (int i = 0; i<strlen(str_progress)*progress/total; i++)
      str_progress[i] = '=';
    #ifdef SERIAL_VIA_TELNET
//      if (TelnetStream.available())
        //TelnetStream.printf("Progress: %u%%\r", (progress / (total / 100)));
    #else
//      TelnetStream.printf("Progress: %u%%\r", x_progress);
      TelnetStream.printf("Uploading: [%s] %u%% \t%dkB out of %dkB @ %dkBps \tremaining time: %dsek\t\t\r", str_progress, x_progress, (progress/1024), (total/1024), baud_rate, rem_time);
      //Serial.printf("Uploading: [%s] %u%% \t@%d kBps \tremaining time: %d sek\r", str_progress, x_progress, baud_rate, rem_time);
    #endif
  });
  
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("Error[%u]: ", error);
    LittleFS.begin(false);      // remount in case a filesystem update failed
    if (error == OTA_AUTH_ERROR) Serial.println("\nAuth Failed");
    else if (error == OTA_BEGIN_ERROR) Serial.println("\nBegin Failed");
    else if (error == OTA_CONNECT_ERROR) Serial.println("\nConnect Failed");
    else if (error == OTA_RECEIVE_ERROR) Serial.println("\nReceive Failed");
    else if (error == OTA_END_ERROR) Serial.println("\nEnd Failed");
    //busy = false;
  });

  ArduinoOTA.begin();
  TelnetStream.begin();

  if (TelnetStream.available()){
      TelnetStream.println("OTA Initialized");
      TelnetStream.printf("Connected to: %s\n\r", ArduinoOTA.getHostname().c_str());
      TelnetStream.printf("IP address: %s\n\r", WiFi.localIP());
  }
  Serial.println("OTA Initialized with address: " + WiFi.localIP().toString());
}