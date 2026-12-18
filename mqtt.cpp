/*
** Make a connection to the MQTT server.
** This connection will be used for sending and reading values to/from MQTT
** 
*/

#include <ESP8266WiFi.h>
#include <Ticker.h>
#include <AsyncMqttClient.h>

#include "mqtt.h"
#include "kostal_piko.h"
#include "progmem.h"
#include "littlefs_rw.h"
#include "wifi_connect.h"
#include "webserver.h"
#include "webscraper.h"

bool mqtt_ok = false;

const char* MQTT_ID    = "KostalPiko";    // unique client ID
// --- MQTT topic base — all values published under this prefix ---
// e.g. solar/piko/ac/power, solar/piko/string1/voltage, etc.
const char* TOPIC_BASE = "/mqtt_status";

// KostalPiko MQTT Topics

const char *MQTT_PUB_Current_power          = "/sensor/Current_Power/state"; 
const char *MQTT_PUB_Total_energy           = "/sensor/Total_Energy/state";
const char *MQTT_PUB_Daily_energy           = "/sensor/Daily_Energy/state";
const char *MQTT_PUB_String1_voltage        = "/sensor/String1_Voltage/state";
const char *MQTT_PUB_String1_current        = "/sensor/String1_Current/state"; 
const char *MQTT_PUB_String2_voltage        = "/sensor/String2_Voltage/state";
const char *MQTT_PUB_String2_current        = "/sensor/String2_Current/state"; 
const char *MQTT_PUB_String3_voltage        = "/sensor/String3_Voltage/state";
const char *MQTT_PUB_String3_current        = "/sensor/String3_Current/state"; 
const char *MQTT_PUB_L1_output_voltage      = "/sensor/L1_output_voltage/state";
const char *MQTT_PUB_L1_output_power        = "/sensor/L1_output_power/state";
const char *MQTT_PUB_L2_output_voltage      = "/sensor/L2_output_voltage/state";
const char *MQTT_PUB_L2_output_power        = "/sensor/L2_output_power/state";
const char *MQTT_PUB_L3_output_voltage      = "/sensor/L3_output_voltage/state";
const char *MQTT_PUB_L3_output_power        = "/sensor/L3_output_power/state";
const char *MQTT_PUB_status                 = "/sensor/status/state";
const char *MQTT_PUB_kostalpiko_code        = "/sensor/kostalpiko_code/state";

const char *MQTT_PUB_base_total_energy      = "/sensor/base_Total_Energy/state";
const char *MQTT_PUB_out_total_energy       = "/sensor/out_Total_Energy/state";
const char *MQTT_PUB_out_daily_energy       = "/sensor/out_Daily_Energy/state";

AsyncMqttClient mqttClient;
Ticker mqttReconnectTimer;

volatile uint32_t mqttDisconnectCount = 0;
volatile int      mqttLastReason = -1;
volatile uint32_t mqttLastDisconnectMs = 0;

bool mqtt_debug = false;

//
// From ClaudeAI
//
void connectToMqtt() {
   if (!WiFi.isConnected()) {                 // WiFi not up yet: try again later
      mqttReconnectTimer.once(5, connectToMqtt);
      return;
   }
   printf("Connecting to MQTT...\n");
   mqttClient.connect();
}

void onMqttConnect(bool sessionPresent) {

   printf("Connected to MQTT. Session present: %d\n", sessionPresent);
   mqtt_ok = true;
   
   String t = str_wifi_hostname + TOPIC_BASE;
   mqttClient.publish(t.c_str(), 1, true, "KostalPiko online");
}

void onMqttDisconnect(AsyncMqttClientDisconnectReason reason) {
   mqttDisconnectCount++;
   mqttLastReason = (int)reason;
   mqttLastDisconnectMs = millis();
   mqtt_ok = false;
   Serial.printf("MQTT disconnected, reason %d, heap %u\n", (int)reason, ESP.getFreeHeap());
   mqttReconnectTimer.once(5, connectToMqtt);   // always retry
}


void onMqttSubscribe(uint16_t packetId, uint8_t qos) {
   printf("Subscribe acknowledged.\n");
   printf("  packetId: %d\n", packetId);
   printf("  qos: %d\n", qos);

}

void onMqttUnsubscribe(uint16_t packetId) {
   printf("Unsubscribe acknowledged.\n");
   printf("  packetId: %d\n", packetId);
}


void print_mqtt_status() {
   Serial.printf("up=%lus mqtt=%d ok=%d disc=%lu lastReason=%d WiFi=%d RSSI=%d heap=%u maxblk=%u\n",
      millis()/1000, mqttClient.connected(), mqtt_ok,
      (unsigned long)mqttDisconnectCount, mqttLastReason,
      WiFi.status(), WiFi.RSSI(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
}



void onMqttMessage(char* topic, char* payload, AsyncMqttClientMessageProperties properties, size_t len, size_t index, size_t total) {
   printf("Publish received.\n");
   printf("  topic: %s\n", topic);
   printf("  qos: ");
   Serial.println(properties.qos);
   printf("  dup: ");
   Serial.println(properties.dup);
   printf("  retain: ");
   Serial.println(properties.retain);
   printf("  len: ");
   Serial.println(len);
   printf("  index: ");
   Serial.println(index);
   printf("  total: ");
   Serial.println(total);
}

void onMqttPublish(uint16_t packetId) {
//  printf("Publish acknowledged.\n");
//  printf("  packetId: %d\n", packetId);

}

// The MQTT library only stores a pointer to the will topic, so the text must stay alive.
static String will_topic;

bool setup_mqtt() {

   mqttClient.setClientId(str_wifi_hostname.c_str());
   // Credentials must be defined before the OnConnect
   // If your broker requires authentication (username and password), set them below
   mqttClient.setCredentials(file_mqtt_user.c_str(), file_mqtt_password.c_str());
   //
   mqttClient.onConnect(onMqttConnect);             // set callback functions
   mqttClient.onDisconnect(onMqttDisconnect);
   will_topic = str_wifi_hostname + TOPIC_BASE;
   mqttClient.setWill(will_topic.c_str(), 1, true, "KostalPiko offline");
   mqttClient.onSubscribe(onMqttSubscribe);
   mqttClient.onUnsubscribe(onMqttUnsubscribe);
   mqttClient.onMessage(onMqttMessage);
   mqttClient.onPublish(onMqttPublish);
   //
   mqttClient.setKeepAlive(120);   // 120 seconds
   //    
   mqttClient.setServer(file_mqtt_host.c_str(), atoi(file_mqtt_port.c_str()));  // IP address or host name
   
   int mqtt_count = 0;
   Serial.println();
   Serial.print("MQTT Connecting.\n");
   
   // Loop until we're reconnected

      mqttClient.connect();                 // try to make a connection
  
   printf("\n");
   
                                     // success
      if (mqttClient.connected()) {
         printf("Connected to MQTT\n");
         // Subscribe

         mqtt_ok = true;
      } 
      else {
         mqtt_ok = false;
      }

   return mqtt_ok;
}  

//
// Generated via ClaudeAI
//
static void pub(const char* suffix, const char* value) {
   String topic = str_wifi_hostname + suffix;
   if (mqttClient.publish(topic.c_str(), 0, true, value) == 0) {                      // 0 = QoS
      printf("publish FAILED: %s (heap %u)\n", topic.c_str(), ESP.getFreeHeap());
   }
}

//
// Publish values to MQTT
//
void publish_mqtt() {
  
  
   
   if (!mqttClient.connected()) {
      printf("mqtt not connected, skipping publish\n");
      mqtt_ok = false;
      if (!mqttReconnectTimer.active()) {
         mqttReconnectTimer.once(1, connectToMqtt);
      }
      return;
   }
   mqtt_ok = true;

   pub(MQTT_PUB_status,           char_status);
   pub(MQTT_PUB_kostalpiko_code,  char_kostalpiko_code);
   pub(MQTT_PUB_Current_power,    char_current_power);
   pub(MQTT_PUB_Total_energy,     char_total_energy);
   pub(MQTT_PUB_Daily_energy,     char_out_daily_energy);
   pub(MQTT_PUB_String1_voltage,  char_string1_voltage);
   pub(MQTT_PUB_String1_current,  char_string1_current);
   pub(MQTT_PUB_String2_voltage,  char_string2_voltage);
   pub(MQTT_PUB_String2_current,  char_string2_current);
   pub(MQTT_PUB_String3_voltage,  char_string3_voltage);
   pub(MQTT_PUB_String3_current,  char_string3_current);
   pub(MQTT_PUB_L1_output_voltage, char_L1_output_voltage);
   pub(MQTT_PUB_L1_output_power,   char_L1_output_power);
   pub(MQTT_PUB_L2_output_voltage, char_L2_output_voltage);
   pub(MQTT_PUB_L2_output_power,   char_L2_output_power);
   pub(MQTT_PUB_L3_output_voltage, char_L3_output_voltage);
   pub(MQTT_PUB_L3_output_power,   char_L3_output_power);
}


