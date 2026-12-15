#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
// #include <MQTTPubSubClient.h>
//  #include <DHT.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <TimeLib.h>
#include <WiFiUdp.h>
#include <espnow.h>
#include <ArduinoQueue.h>
#include <time.h>
#include <EEPROM.h>

#define DEBUG

/* #ifdef DEBUG
#define DPRINT(...) Serial.print(__VA_ARGS__)
#define DPRINTLN(...) Serial.println(__VA_ARGS__)
#define DPRINT_P(...) Serial.print(F(__VA_ARGS__))
#define DPRINTLN_P(...) Serial.println(F(__VA_ARGS__))
#define DBEGIN(...) Serial.begin(__VA_ARGS__)
#define DPRINTF(...) Serial.printf(__VA_ARGS__)
#else
#define DPRINT(...)     // blank line
#define DPRINTLN(...)   // blank line
#define DPRINT_P(...)   // blank line
#define DPRINTLN_P(...) // blank line
#define DBEGIN(...)     // blank line
#define DPRINTF(...)
#endif */

#ifdef DEBUG
#define DBG_PORT Serial
#define log_BEGIN(...) DBG_PORT.begin(__VA_ARGS__)
#define log_P(format, ...) DBG_PORT.printf_P(PSTR(format), ##__VA_ARGS__)
#define log(...) DBG_PORT.printf(__VA_ARGS__)
#else
#define DBG_PORT
#define log_BEGIN(...)
#define log_P(format, ...)
#define log(...)
#endif

#define CF_EEPROM_ADDR 0
#define CF_EEPROM_SIZE 2048
#define TRIGGER_PIN 0
#define PRESS_TIME_WIFI 3000
#define PRESS_TIME_OTA 5000

#define AP_NAME "Gateway-Sensor-AP"
#define AP_PASS "12121234"

#define MQTT_SERVER_LEN 60
#define MQTT_PORT_LEN 5
#define MQTT_USER_LEN 30
#define MQTT_PASS_LEN 30
#define MQTT_PREFIX_LEN 30
#define MQTT_TOPIC_LEN 60
#define MQTT_CLIENTID_LEN 30

#define MQTT_BUFFER_SIZE 2048
#define MQTT_KEEP_ALIVE 60
#define MQTT_RECONNET_INTERVAL_MIN 30
#define MQTT_RECONNET_INTERVAL_MAX 1800

#define DF_MQTT_SERVER "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud"
#define DF_MQTT_USER "node1"
#define DF_MQTT_PASS "tigonnpc1aA"
#define DF_MQTT_CLIENT_ID "Gateway-Sensor"
#define DF_MQTT_PREFIX "iot_smarthome/sensor/"
#define DF_MQTT_PORT 8883

// #define FPM_SLEEP_MAX_TIME 0xFFFFFFF
#define QUEUE_SIZE_ITEMS 10
// #define DHTTYPE DHT22 // DHT 22  (AM2302), AM2321

// const char *const RST_REASONS[] = {"REASON_DEFAULT_RST", "REASON_WDT_RST", "REASON_EXCEPTION_RST",
//                                    "REASON_SOFT_WDT_RST", "REASON_SOFT_RESTART",
//                                    "REASON_DEEP_SLEEP_AWAKE", "REASON_EXT_SYS_RST"};

// Change the credentials below, so your ESP8266 connects to your router
// constexpr const char *ssid = "HomeWifi";
// constexpr const char *password = "12121234@#";

// IPAddress ip(192, 168, 1, 223);
// IPAddress gateway(192, 168, 1, 1);
// IPAddress subnet(255, 255, 255, 0);
// IPAddress dns(1, 1, 1, 1);

// const char *ws_host = "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
// const int ws_port = 8884;
// const char *ws_path = "/mqtt";

// HiveMQ: "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
// constexpr const char *mqtt_username = "manager";
// constexpr const char *mqtt_password = "tigonnpc1aA";
// constexpr const char *mqtt_server = "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
// constexpr uint16_t mqtt_port = 8883;
char mqtt_clientId[30];
// constexpr const char *mqtt_prefix = "iot_smarthome/sensor/";
char mqtt_topic[60];
char say_topic[60];
uint8_t willQoS = 0;
char willTopic[60];
constexpr const char *willMessage = "Offline";
bool willRetain = true;
char jsonState[128];
// volatile bool hasNewData = false;
// uint8_t lastSenderMac[6];
bool shouldSaveConfig = false;
// unsigned long lastMqttReconnectAttempt = 0;
struct config_t
{
  char mqtt_server[MQTT_SERVER_LEN] = DF_MQTT_SERVER;
  char mqtt_user[MQTT_USER_LEN] = DF_MQTT_USER;
  char mqtt_pass[MQTT_PASS_LEN] = DF_MQTT_PASS;
  // char mqtt_clientId[MQTT_CLIENTID_LEN] = DF_MQTT_CLIENT_ID;
  char mqtt_prefix[MQTT_PREFIX_LEN] = DF_MQTT_PREFIX;
  uint16_t mqtt_port = DF_MQTT_PORT;
  uint32_t crc;
} __attribute__((packed, aligned(1))) config;

// struct_message incomingReadings;

struct espNow_message_t
{
  char bootReason[32] = "Unknown"; // 32
  char id[16] = "Sensor";          // 16
  unsigned int bootCount = 0;      // 4
  float dht_temperature;           // 4
  float dht_humidity;              // 4
  float aht_temperature;           // 4
  float aht_humidity;              // 4
  float bmp_temperature;           // 4
  float bmp_pressure;              // 4
  float bmp_altitude;              // 4
  float voltage = 0;               // 4
  int battery = 0;                 // 4
} sensorData;

constexpr char ntpServer[] = "time.cloudflare.com";  //"pool.ntp.org"
constexpr long ntpTimeZone = 7 * 3600L;              // GMT +7
constexpr unsigned long ntpInterval = 1800 * 1000UL; // seconds
// const uint16_t ntpTimeout = 1500;                  // milliseconds
// const time_t timeSyncInterval = 3600;              // seconds

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, ntpServer, ntpTimeZone, ntpInterval);

Client *wifiClient = nullptr;
PubSubClient mqttClient;

ArduinoQueue<espNow_message_t> msgQueue(QUEUE_SIZE_ITEMS);

uint32_t CRC32(const uint8_t *data, size_t length)
{
  static const uint32_t crc_table[16] PROGMEM = {
      0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
      0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
      0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
      0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};

  uint32_t crc = 0xFFFFFFFF;

  for (size_t i = 0; i < length; ++i)
  {
    crc = pgm_read_dword(&crc_table[(crc ^ data[i]) & 0x0F]) ^ (crc >> 4);
    crc = pgm_read_dword(&crc_table[(crc ^ (data[i] >> 4)) & 0x0F]) ^ (crc >> 4);
  }

  return crc ^ 0xFFFFFFFF;
}

void saveEepromConf()
{
  log_P("[CONFIG] Saving Config to EEPROM...\n");
  // snprintf(config.mqtt_clientId, sizeof(config.mqtt_clientId), "Sensor-Gateway-%06X", ESP.getChipId());

  config.crc = CRC32((uint8_t *)&config, sizeof(config_t) - sizeof(uint32_t));

  EEPROM.put(CF_EEPROM_ADDR, config);
  EEPROM.end();

  log_P("[CONFIG] Saving Config to EEPROM...END\n");
}

void readEepromConf()
{
  log_P("[CONFIG] Read Config from EEPROM...\n");

  config_t loadConfig;
  // memset(&loadConfig, 0, sizeof(config_t));

  EEPROM.get(CF_EEPROM_ADDR, loadConfig);

  uint32_t crc = CRC32((uint8_t *)&loadConfig, sizeof(config_t) - sizeof(uint32_t));

  log_P("[CONFIG] LoadConfig CRC32 checksum: %u\n", loadConfig.crc);
  log_P("[CONFIG] Calc CRC32 checksum: %u\n", crc);

  if (crc == loadConfig.crc)
  {
    memcpy(&config, &loadConfig, sizeof(loadConfig));
    // config = loadConfig;
  }
  else
  {
    log_P("[CONFIG] Saving Default Config to EEPROM...\n");
    saveEepromConf();
    ESP.restart();
    return;
  }

  log_P("[CONFIG] Read Config from EEPROM....END\n");
}

time_t convertCompileTime(char const *date, char const *time)
{
  char s_month[5];
  int year, day;
  int hour, minute, second;
  tmElements_t t;
  static const char month_names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  sscanf(date, "%s %d %d", s_month, &day, &year);
  // sscanf(time, "%2hhd %*c %2hhd %*c %2hhd", &t.Hour, &t.Minute, &t.Second);
  sscanf(time, "%2d %*c %2d %*c %2d", &hour, &minute, &second);
  // Find where is s_month in month_names. Deduce month value.
  t.Month = (strstr(month_names, s_month) - month_names) / 3 + 1;
  t.Day = day;
  // year can be given as '2010' or '10'. It is converted to years since 1970
  if (year > 99)
    t.Year = year - 1970;
  else
    t.Year = year + 50;
  t.Hour = hour;
  t.Minute = minute;
  t.Second = second;
  return makeTime(t); // seconds
}

String getDateTimeString()
{
  char buf[30];
  time_t moment = now();
  sprintf(buf, "%02d:%02d:%02d %02d/%02d/%02d",
          hour(moment), minute(moment), second(moment),
          day(moment), month(moment), year(moment));
  return buf;
}

String getISODatetime()
{
  char buf[30]; // Buffer for the ISO 8601 string (e.g., "2025-09-03T18:47:00 +07:00")
  time_t moment = now();
  sprintf(buf, "%04d-%02d-%02dT%02d:%02d:%02d %+03d00",
          year(moment), month(moment), day(moment),
          hour(moment), minute(moment), second(moment), hour(ntpTimeZone));
  return buf;
}
// the CRC routine
// uint32_t _calculateCRC32(const uint8_t *data, size_t length)
// {
//   uint32_t crc = 0xffffffff;
//   while (length--)
//   {
//     uint8_t c = *data++;
//     for (uint32_t i = 0x80; i > 0; i >>= 1)
//     {
//       bool bit = crc & 0x80000000;
//       if (c & i)
//       {
//         bit = !bit;
//       }

//       crc <<= 1;
//       if (bit)
//       {
//         crc ^= 0x04c11db7;
//       }
//     }
//   }

//   return crc;
// }

// float val = 37.777779;
// float rounded_down = floorf(val * 100) / 100;   /* Result: 37.77 */
// float nearest = roundf(val * 100) / 100;  /* Result: 37.78 */
// float rounded_up = ceilf(val * 100) / 100;      /* Result: 37.78 */

// float roundUp(float value, unsigned char decimalPlaces)
// {
//   float multiplier = powf(10.0f, decimalPlaces);
//   return ceilf(value * multiplier) / multiplier;
// }

double round2(double value)
{
  return (int)(value * 100 + 0.5) / 100.0;
  // return ceilf(value * 100) / 100;
}

// double roundff(double value, unsigned char decimalPlaces)
// {
//   char buf[33];
//   dtostrf(value, (decimalPlaces + 2), decimalPlaces, buf);
//   return atof(buf);
// }

uint16_t char2uint16t(const char *c)
{
  // String _buff = String(c);
  // uint16_t _port = strtol(_buff.c_str(), NULL, 0);
  uint16_t _port = 8883;
  if (sscanf(c, "%" SCNu16, &_port) != 1)
    return 0;
  return _port;
}

// callback function that will be executed when data is received
void OnDataRecv(uint8_t *mac_addr, uint8_t *incomingData, uint8_t len)
{
  if (len == 1)
    return;
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x",
           mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
  log_P("Packet received from: %s (%u bytes)\n", macStr, len);
  espNow_message_t inData;
  memcpy(&inData, incomingData, sizeof(inData));
  msgQueue.enqueue(inData);

  // log_P("Board ID %s: %u bytes\n", sensorData.id, len);
  // log_P("battery: %d\n", sensorData.battery);
  // log_P("bootCount: %d\n", sensorData.bootCount);
}

void initEspNowGateway()
{
  esp_now_deinit();
  if (esp_now_init() != 0)
  {
    log_P("Error initializing ESP-NOW\n");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_SLAVE);
  esp_now_register_recv_cb(OnDataRecv);

  log_P("ESP-NOW ready: %d | MAC Gateway: %s\n",
        WiFi.channel(), WiFi.macAddress().c_str());
}

void saveConfigCallback()
{
  shouldSaveConfig = true;
}

void openConfigPortal(bool isOnDemand)
{
  shouldSaveConfig = false;

  char mport[6];
  snprintf(mport, sizeof(mport), "%d", config.mqtt_port);
  WiFiManagerParameter p_server("mqtt_server", "MQTT Broker IP/Domain", config.mqtt_server, MQTT_SERVER_LEN);
  WiFiManagerParameter p_port("mqtt_port", "MQTT Port", mport, MQTT_PORT_LEN);
  WiFiManagerParameter p_user("mqtt_user", "MQTT User", config.mqtt_user, MQTT_USER_LEN);
  WiFiManagerParameter p_pass("mqtt_pass", "MQTT Password", config.mqtt_pass, MQTT_PASS_LEN);
  WiFiManagerParameter p_prefix("mqtt_prefix", "MQTT Topic Prefix", config.mqtt_prefix, MQTT_PREFIX_LEN);

  WiFiManager wifiManager;
  wifiManager.setSaveConfigCallback(saveConfigCallback);
  wifiManager.addParameter(&p_server);
  wifiManager.addParameter(&p_port);
  wifiManager.addParameter(&p_user);
  wifiManager.addParameter(&p_pass);
  wifiManager.addParameter(&p_prefix);

  if (isOnDemand)
  {
    wifiManager.startConfigPortal(AP_NAME);
  }
  else
  {
    if (!wifiManager.autoConnect(AP_NAME))
    {
      ESP.restart();
    }
  }

  if (shouldSaveConfig)
  {
    strcpy(config.mqtt_server, p_server.getValue());
    config.mqtt_port = char2uint16t(p_port.getValue());
    strcpy(config.mqtt_user, p_user.getValue());
    strcpy(config.mqtt_pass, p_pass.getValue());
    strcpy(config.mqtt_prefix, p_prefix.getValue());
    saveEepromConf();
  }

  // mqttClient.setServer(config.mqtt_server, config.mqtt_port);
  // initEspNowGateway();
}

void callback(const char *topic, uint8_t *message, unsigned int length)
{
  // Serial.print("Message arrived on topic: ");
  // Serial.print(topic);
  // Serial.print(". Message: ");
  // String messageTemp;

  // for (unsigned int i = 0; i < length; i++)
  // {
  //   Serial.print((char)message[i]);
  //   messageTemp += (char)message[i];
  // }
  log_P("Message arrived on topic: %s. Message: %s\n", topic, message);
  // Serial.println();
}

bool getMyChipId(char *cid)
{
  int n;
  n = sprintf(cid, "%06X", ESP.getChipId());
  if (n < 0)
    return false;
  return true;
}

String getclientId()
{
  char clientid[30];
  sprintf(mqtt_clientId, "Sensor-Gateway-%06X", ESP.getChipId());
  return String(clientid);
}

void attachDev(DynamicJsonDocument &doc, const char *sensorId)
{
  JsonObject dev = doc.createNestedObject("dev");
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  dev["ids"] = sid;
  dev["name"] = "IoT Sensor";
  dev["mf"] = "IoT Diy Co";
  dev["mdl"] = "IoTSensor";
}

void sendDhtTemperatureDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/dht_temperature/config";

  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  String uniqId = "dht_temperature_";
  uniqId += sid;

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "DHT Temperature";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "°C";
  doc["dev_cla"] = "temperature";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.dht_temperature|default(0) }}";
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendDhtHumidityDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/dht_humidity/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";
  String uniqId = "dht_humidity_";
  uniqId += sid;

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "DHT Humidity";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "humidity";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.dht_humidity|default(0) }}";
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendAhtTemperatureDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/aht_temperature/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "AHT Temperature";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "°C";
  doc["dev_cla"] = "temperature";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.aht_temperature|default(0) }}";
  String uniqId = "aht_temperature_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendAhtHumidityDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/aht_humidity/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "AHT Humidity";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "humidity";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.aht_humidity|default(0) }}";
  String uniqId = "aht_humidity_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendBmpTemperatureDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/bmp_temperature/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";
  String uniqId = "bmp_temperature_";
  uniqId += sid;

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "BMP Temperature";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "°C";
  doc["dev_cla"] = "temperature";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bmp_temperature|default(0) }}";
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendBmpPressureDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/bmp_pressure/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "BMP Pressure";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "hPa";
  doc["dev_cla"] = "pressure";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bmp_pressure|default(0) }}";
  String uniqId = "bmp_pressure_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendLastUpdateDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/lastupdate/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Last update";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.lastupdate }}";
  String uniqId = "lastupdate_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;
  doc["icon"] = "mdi:calendar-clock";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendVoltageDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/voltage/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Voltage";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "V";
  doc["dev_cla"] = "voltage";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.voltage|default(0) }}";
  String uniqId = "voltage_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendBatteryDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/battery/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Battery";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "battery";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.battery|default(0) }}";
  String uniqId = "battery_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendBootCountDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/bootcount/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Boot Count";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bootcount}}";
  String uniqId = "bootcount_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;
  doc["ic"] = "mdi:counter";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendBootReasonDiscoveryMsg(const char *sensorId)
{
  String sid = sensorId;
  sid.toLowerCase();
  sid.replace('-', '_');

  String discoveryTopic = "homeassistant/sensor/";
  discoveryTopic += sid;
  discoveryTopic += "/bootreason/config";
  String stateTopic = config.mqtt_prefix;
  stateTopic += sid;
  stateTopic += "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Boot Reason";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bootreason}}";
  String uniqId = "bootreason_";
  uniqId += sid;
  doc["uniq_id"] = uniqId;
  doc["ic"] = "mdi:information";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic.c_str(), buffer, n);
  log_P("%s\n", discoveryTopic.c_str());
}

void sendDhtSensorConfig(const char *sensorId)
{
  log_P("Send Sensor Config...\n");

  sendDhtTemperatureDiscoveryMsg(sensorId);
  sendDhtHumidityDiscoveryMsg(sensorId);

  sendAhtTemperatureDiscoveryMsg(sensorId);
  sendAhtHumidityDiscoveryMsg(sensorId);

  sendBmpPressureDiscoveryMsg(sensorId);
  sendBmpTemperatureDiscoveryMsg(sensorId);

  sendVoltageDiscoveryMsg(sensorId);
  sendBatteryDiscoveryMsg(sensorId);
  sendBootCountDiscoveryMsg(sensorId);
  sendBootReasonDiscoveryMsg(sensorId);
  sendLastUpdateDiscoveryMsg(sensorId);
}

void updateTime()
{
  if (timeClient.update())
    setTime(timeClient.getEpochTime());
}

void initMqttClient()
{
  // 1. Destroy previous client if one exists (frees RAM/TLS buffers)
  if (wifiClient != nullptr)
  {
    mqttClient.disconnect();
    delete wifiClient;
    wifiClient = nullptr;
  }

  // 2. Allocate ONLY the required client
  if (config.mqtt_port == 8883)
  {
    log_P("Allocating WiFiClientSecure (Port 8883)\n");
    WiFiClientSecure *secure = new WiFiClientSecure();
    secure->setInsecure();
    // secure->setBufferSizes(2048, 2048);
    bool mfln = secure->probeMaxFragmentLength(config.mqtt_server, config.mqtt_port, 2048);
    if (mfln)
    {
      secure->setBufferSizes(2048, 512);
      log_P("Using MaxFragmentLength of 2048\n");
    }
    wifiClient = secure;
  }
  else
  {
    log_P("Allocating standard WiFiClient (Port 1883)\n");
    WiFiClient *standard = new WiFiClient();
    wifiClient = standard;
  }

  mqttClient.setClient(*wifiClient);
  mqttClient.setServer(config.mqtt_server, config.mqtt_port);
  mqttClient.setBufferSize(MQTT_BUFFER_SIZE);
  mqttClient.setKeepAlive(MQTT_KEEP_ALIVE);
  mqttClient.setCallback(callback);
  // mqttClient.setSocketTimeout(15);
}

void reconnect()
{
  log_P("Mqtt clientId: %s\n", mqtt_clientId);
  // log_P(mqtt_clientId);

  int Attempt = 0;
  // unsigned long start;
  while (!mqttClient.connected())
  {
    Attempt++;
    log_P("Attempting MQTT connection...");

    if (mqttClient.connect(mqtt_clientId, config.mqtt_user, config.mqtt_pass,
                           willTopic, willQoS, willRetain, willMessage))
    {
      log_P("connected.\n");
      mqttClient.publish(willTopic, "Online");
    }
    else
    {
      if (Attempt >= 10)
      {
        log_P("Could not connect to MQTT Broker...");
        ESP.restart();
        delay(100);
      }
      log_P("failed, rc=%d, try again in 5 seconds\n", mqttClient.state());
      delay(5000);

      // start = millis();
      // while ((millis() - start < 5000))
      // {
      //   yield();
      // }
    }
  }
}

void connectMQTT()
{
  if (!mqttClient.connected())
  {
    // wifiClient.setInsecure();
    // mqttClient.setServer(config.mqtt_server, config.mqtt_port);
    // mqttClient.setBufferSize(MQTT_BUFFER_SIZE);
    // mqttClient.setKeepAlive(MQTT_KEEP_ALIVE);
    // mqttClient.setSocketTimeout(15);
    // mqttClient.setCallback(callback);
    reconnect();
  }
  else
  {
    mqttClient.loop();
  }
}

void disconnectMQTT()
{
  log_P("mqttClient disconnect...\n");
  mqttClient.disconnect();
}

void porocessReceiveMsg(espNow_message_t &msg)
{
  String sid = msg.id;
  sid.toLowerCase();
  sid.replace('-', '_');

  String stateTopic = config.mqtt_prefix + sid + "/state";
  DynamicJsonDocument doc(2048);
  char buffer[2048];

  log_P("Publish Sensor Data...\n");

  doc["lastupdate"] = getDateTimeString();
  doc["id"] = sid;
  doc["dht_humidity"] = round2(msg.dht_humidity);
  doc["dht_temperature"] = round2(msg.dht_temperature);
  doc["aht_humidity"] = round2(msg.aht_humidity);
  doc["aht_temperature"] = round2(msg.aht_temperature);
  doc["bmp_temperature"] = round2(msg.bmp_temperature);
  doc["bmp_pressure"] = round2(msg.bmp_pressure);
  doc["bmp_altitude"] = round2(msg.bmp_altitude);
  doc["battery"] = msg.battery;
  doc["voltage"] = round2(msg.voltage);
  doc["bootreason"] = msg.bootReason;
  doc["bootcount"] = msg.bootCount;

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(stateTopic.c_str(), buffer, n);

  log_P("%s\n", buffer);
}

void setup()
{
  log_BEGIN(115200);
  log_P("Starting...\n");

  EEPROM.begin(CF_EEPROM_SIZE);
  readEepromConf();

  snprintf(mqtt_clientId, sizeof(mqtt_clientId), "Sensor-Gateway-%06X", ESP.getChipId());

  // strcpy(mqtt_prefix,"iot_smarthome/sensor/");

  strcpy(mqtt_topic, config.mqtt_prefix);
  strcat(mqtt_topic, mqtt_clientId);

  strcpy(say_topic, mqtt_topic);
  strcat(say_topic, "/tele/state");

  strcpy(willTopic, mqtt_topic);
  strcat(willTopic, "/tele/LWT");

  // WiFiConnect();
  setTime(convertCompileTime(__DATE__, __TIME__));

  openConfigPortal(false);

  timeClient.begin();

  initMqttClient();
  // Init ESP-NOW
  initEspNowGateway();
}

void loop()
{
  // if (WiFi.isConnected() == false)
  // {
  //   WiFiConnect();
  // }

  if (WiFi.isConnected())
  {
    updateTime();
    connectMQTT();
  }

  if (!msgQueue.isEmpty())
  {
    sensorData = msgQueue.dequeue();
    if (sensorData.id)
    {
      sendDhtSensorConfig(sensorData.id);
      porocessReceiveMsg(sensorData);
    }
  }

  static unsigned long prev_ms = millis();
  if (millis() > prev_ms + 30000ul)
  {

    mqttClient.publish(willTopic, "Online");
    // mqttClient.publish(say_topic, freeHeapStr);
    // char freeHeapStr[32];
    // snprintf(freeHeapStr, sizeof(freeHeapStr), "freeHeap: %u", ESP.getFreeHeap());

    snprintf(jsonState, sizeof(jsonState),
             "{\"id\":\"%s\",\"time\":\"%s\",\"freeHeap\":%u,\"HeapFrag\":%u}", mqtt_clientId,
             getDateTimeString().c_str(), ESP.getFreeHeap(), ESP.getHeapFragmentation());
    mqttClient.publish(say_topic, jsonState);
    prev_ms = millis();
  }

  if (digitalRead(TRIGGER_PIN) == LOW)
  {
    unsigned long pressTime = millis();
    while (digitalRead(TRIGGER_PIN) == LOW)
    {
      if (millis() - pressTime > 3000)
      {
        log_P("runWiFiConfigPortal:...\n");
        mqttClient.disconnect();
        openConfigPortal(true);
        break;
      }
      yield();
    }
  }
}