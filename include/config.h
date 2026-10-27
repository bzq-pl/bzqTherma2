#include <Preferences.h>

#define CONFIG_NVS_NAMESPACE DEVICE ".cfg"

// ---------- Config model ----------
struct ESP32Config {
  // Generic host and device configuration
  String device_name;
  uint16_t device_id;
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
  uint32_t hp_frequency; // ms between two queries of all registries
  int8_t hp_rxPin;       // Pin connected to the TX pin of X10A
  int8_t hp_txPin;       // Pin connected to the RX pin of X10A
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
  char devIDhex[7];
 
  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), true); // read-only
  
  cfg.device_name     = prefs.getString("device_name", DEVICE_NAME);
  cfg.device_id       = prefs.getUInt("device_id", 0xFF);
  sprintf(devIDhex, "0x%04x", cfg.device_id);
  Serial.printf("device_id = %d/tdevIDhex = %s\n", cfg.device_id, devIDhex);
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
  cfg.mqtt_topic_lastwill = prefs.getString("mqtt_lastwill", String(MQTTtopicPrefix) + "/" + devIDhex + "/lastwill");
  cfg.mqtt_topic_publ_reading = prefs.getString("mqtt_pub_read", String(MQTTtopicPrefix) + "/" + devIDhex + "/readings");
  cfg.mqtt_topic_publ_log = prefs.getString("mqtt_pub_log", String(MQTTtopicPrefix) + "/" + devIDhex + "/log");
  cfg.mqtt_topic_publ_conf = prefs.getString("mqtt_pub_conf", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/show");
  cfg.mqtt_topic_subs_power = prefs.getString("mqtt_sub_power", String(MQTTtopicPrefix) + "/" + devIDhex + "/power");
  cfg.mqtt_topic_subs_config = prefs.getString("mqtt_sub_config", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/load");

  Serial.printf("cfg.mqtt_lastwill = %s\n", cfg.mqtt_topic_lastwill.c_str());
  // cfg.sensorCompensation = prefs.getInt("sens_compens", 0);
  // cfg.sensorReadFrq = prefs.getInt("sens_frq",0);

  prefs.end();
}

void saveConfig() {
  Preferences prefs;

  char devIDhex[7];
  sprintf(devIDhex, "0x%04x", cfg.device_id);

  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), false); // read-write

  prefs.putString("device_name", cfg.device_name);
  prefs.putUInt("device_id", cfg.device_id);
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

  prefs.putString("mqtt_server", cfg.mqtt_server);
  prefs.putInt("mqtt_port", cfg.mqtt_port);
  prefs.putString("mqtt_user", cfg.mqtt_user);
  prefs.putString("mqtt_password", cfg.mqtt_password);
  prefs.putInt("mqtt_attempts",cfg.mqtt_number_attempts);
  prefs.putString("mqtt_lastwill", String(MQTTtopicPrefix) + "/" + devIDhex + "/lastwill");
  prefs.putString("mqtt_pub_read", String(MQTTtopicPrefix) + "/" + devIDhex + "/readings");
  prefs.putString("mqtt_pub_log", String(MQTTtopicPrefix) + "/" + devIDhex + "/log");
  prefs.putString("mqtt_pub_conf", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/show");
  prefs.putString("mqtt_sub_power", String(MQTTtopicPrefix) + "/" + devIDhex + "/power");
  prefs.putString("mqtt_sub_config", String(MQTTtopicPrefix) + "/" + devIDhex + "/config/load");

  // need to update below cfg values because they are derived from other config variables.
  cfg.mqtt_topic_lastwill = String(MQTTtopicPrefix) + "/" + devIDhex + "/lastwill";
  cfg.mqtt_topic_publ_reading = String(MQTTtopicPrefix) + "/" + devIDhex + "/readings";
  cfg.mqtt_topic_publ_log = String(MQTTtopicPrefix) + "/" + devIDhex + "/log";
  cfg.mqtt_topic_publ_conf = String(MQTTtopicPrefix) + "/" + devIDhex + "/config/show";
  cfg.mqtt_topic_subs_power = String(MQTTtopicPrefix) + "/" + devIDhex + "/power";
  cfg.mqtt_topic_subs_config = String(MQTTtopicPrefix) + "/" + devIDhex + "/config/load";
  
  prefs.end();
}

void clearConfig() {
  Preferences prefs;
  //prefs.begin("bzqTherma-v2", false); // read-write
  prefs.begin(String(CONFIG_NVS_NAMESPACE).substring(0,12).c_str(), false); // read-write
  prefs.clear();
  prefs.end();
}

