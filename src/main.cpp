#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
// #include <PubSubClient.h>
#include <MQTTPubSubClient.h>
// #include <DHT.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <TimeLib.h>
#include <WiFiUdp.h>
#include <espnow.h>
#include <ArduinoQueue.h>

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

// #define FPM_SLEEP_MAX_TIME 0xFFFFFFF
#define QUEUE_SIZE_ITEMS 10
// #define DHTTYPE DHT22 // DHT 22  (AM2302), AM2321

// const char *const RST_REASONS[] = {"REASON_DEFAULT_RST", "REASON_WDT_RST", "REASON_EXCEPTION_RST",
//                                    "REASON_SOFT_WDT_RST", "REASON_SOFT_RESTART",
//                                    "REASON_DEEP_SLEEP_AWAKE", "REASON_EXT_SYS_RST"};

// Change the credentials below, so your ESP8266 connects to your router
const char *ssid = "Quoc Computer";
const char *password = "xincamon";

// IPAddress ip(192, 168, 1, 223);
// IPAddress gateway(192, 168, 1, 1);
// IPAddress subnet(255, 255, 255, 0);
// IPAddress dns(1, 1, 1, 1);

// const char *ws_host = "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
// const int ws_port = 8884;
// const char *ws_path = "/mqtt";

// HiveMQ: "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
const char *mqtt_username = "manager";
const char *mqtt_password = "tigonnpc1aA";
const char *mqtt_server = "730f5462ffac4a2cabbad5b899470417.s1.eu.hivemq.cloud";
const uint16_t mqtt_port = 8883;
char mqtt_clientId[30];
const char *mqtt_prefix = "iot_smarthome/sensor/";
char mqtt_topic[60];
char say_topic[60];
uint8_t willQoS = 0;
String willTopic;
const char *willMessage = "Offline";
bool willRetain = true;

// bool rtcValid = false;
// struct rtcData_t
// {
//   uint32_t crc32;         // 4 bytes
//   uint32_t bootCount = 1; // 4 bytes
//   uint32_t now;           // 4 bytes
//   uint32_t nextNtpSync;   // 4
//   uint8_t channel;        // 1 byte
//   uint8_t ap_mac[6];      // 6 bytes
//   uint8_t padding;        // 1 byte,  24 in total
// } rtcData;

// rst_info *resetInfoPtr = system_get_rst_info();

// typedef struct struct_message
// {
//   char id[16] = "DHT";        // 16
//   unsigned int bootCount = 1; // 4
//   float temperature;          // 4
//   float humidity;             // 4
//   int battery = 0;            // 4
// } struct_message;

// struct_message incomingReadings;

struct espNow_message_t
{
  char bootReason[32] = "Unknown"; // 32
  char id[16] = "DHT";             // 16
  unsigned int bootCount = 0;      // 4
  float dht_temperature;           // 4
  float dht_humidity;              // 4
  float aht_temperature;           // 4
  float aht_humidity;              // 4
  float bmp_temperature;           // 4
  float bmp_pressure;              // 4
  float bmp_altitude;              // 4
  int battery = 0;                 // 4
} sensorData;

// bool b_onDataRecv = false;
// const int DHTPin = 2;
// float humidity = 0;
// float temperatureC = 0;

// Initialize DHT sensor.
// DHT dht(DHTPin, DHTTYPE);

// long _now = millis();
//  long lastMeasure = 0;

// const long sleepTime = 900e6;

// int batterySensorValue = 0;
// float voltage = 0.0;
// int battery = 0;
// unsigned int batt;
// ADC_MODE(ADC_VCC);

const char *ntpServer = "time.cloudflare.com"; //"pool.ntp.org"
const int8_t ntpTimeZone = 7;
const int ntpInterval = 1800;         // seconds
const uint16_t ntpTimeout = 1500;     // milliseconds
const time_t timeSyncInterval = 3600; // seconds

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, ntpServer, ntpTimeZone * 3600, ntpInterval * 1000);

WiFiClientSecure wifiClient;
// MQTTPubSubClient mqttClient;
MQTTPubSub::PubSubClient<2048> mqttClient;

ArduinoQueue<espNow_message_t> msgQueue(QUEUE_SIZE_ITEMS);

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
  char buf[30]; // Buffer for the ISO 8601 string (e.g., "2025-09-03T18:47:00+07:00")
  time_t moment = now();
  sprintf(buf, "%04d-%02d-%02dT%02d:%02d:%02d",
          year(moment), month(moment), day(moment),
          hour(moment), minute(moment), second(moment));
  return buf;
}
// the CRC routine
uint32_t calculateCRC32(const uint8_t *data, size_t length)
{
  uint32_t crc = 0xffffffff;
  while (length--)
  {
    uint8_t c = *data++;
    for (uint32_t i = 0x80; i > 0; i >>= 1)
    {
      bool bit = crc & 0x80000000;
      if (c & i)
      {
        bit = !bit;
      }

      crc <<= 1;
      if (bit)
      {
        crc ^= 0x04c11db7;
      }
    }
  }

  return crc;
}

// rounds a number to 2 decimal places
// example: round(3.14159) -> 3.14
double round2(double value)
{
  return (int)(value * 100 + 0.5) / 100.0;
}

void WiFiConnect()
{
  WiFi.mode(WIFI_STA);
  // WiFi.persistent(false);
  // WiFi.config(ip, gateway, subnet, dns);
  log_P("Connecting to %s\n", ssid);

  WiFi.begin(ssid, password);

  int Attempt = 0;
  while (WiFi.status() != WL_CONNECTED)
  {
    log_P(". ");
    // log_P(Attempt);
    delay(500);
    Attempt++;
    if (Attempt == 30)
    {
      WiFi.disconnect();
      delay(10);
      WiFi.begin(ssid, password);
    }
    if (Attempt == 90)
    {
      log_P("Could not connect to WIFI...\n");
      ESP.restart();
      delay(100);
    }
  }

  log_P("WiFi connected - IP address: %s\n", WiFi.localIP());
  log_P("WiFi Channel: %d\n", WiFi.channel());

  // rtcData.channel = WiFi.channel();
  // memcpy(rtcData.ap_mac, WiFi.BSSID(), 6);
}

void callback(const char *topic, const char *message, const size_t length)
{
  log_P("Message arrived on topic: %s. Message: %s\n", topic, message);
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

void reconnect()
{
  if (WiFi.status() == WL_CONNECTED)
  {
    log_P("Connecting to host...");
    wifiClient.stop();
    wifiClient.setInsecure();
    while (!wifiClient.connect(mqtt_server, mqtt_port))
    {
      log_P(".");
      delay(1000);
    }
    log_P(" connected!\n");

    log_P("Connecting to mqtt broker...");
    if (wifiClient.connected())
    {
      mqttClient.disconnect();
      mqttClient.setWill(willTopic, willMessage, willRetain, willQoS);
      mqttClient.setKeepAliveTimeout(60);
      mqttClient.setTimeout(15 * 1000);
      mqttClient.subscribe(callback);

      int n = 0;
      while (!mqttClient.connect(mqtt_clientId, mqtt_username, mqtt_password))
      {
        n++;
        log_P(".");
        delay(1000);
        if (n >= 10)
        {
          log_P("Could not connect to MQTT Broker...\n");
          lwmqtt_err_t e = mqttClient.getLastError();
          log_P("[MQTT] Failed, rc = %d, try again in %d seconds\n", e, 5);
          n = 0;
          mqttClient.disconnect();
          delay(5000);
        }
      }
      mqttClient.publish(willTopic, "Online");
      log_P(" connected!\n");
    }
  }
  else
  {
    log_P("WiFi disconnected\n");
    WiFiConnect();
  }
}

void attachDev(DynamicJsonDocument &doc, const char *sensorId)
{
  JsonObject dev = doc.createNestedObject("dev");
  dev["ids"] = String(sensorId);
  dev["name"] = "IoT Smart Home Sensor";
  dev["mf"] = "IoT Smart Home Co";
  dev["mdl"] = "IoTSmartHomeSensor";
}

void sendDhtTemperatureDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/dht_temperature/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "DHT Temperature";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "°C";
  doc["dev_cla"] = "temperature";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.dht_temperature|default(0) }}";
  doc["uniq_id"] = "dht_temperature_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendDhtHumidityDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/dht_humidity/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "DHT Humidity";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "humidity";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.dht_humidity|default(0) }}";
  doc["uniq_id"] = "dht_humidity_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendAhtTemperatureDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/aht_temperature/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "AHT Temperature";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "°C";
  doc["dev_cla"] = "temperature";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.aht_temperature|default(0) }}";
  doc["uniq_id"] = "aht_temperature_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendAhtHumidityDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/aht_humidity/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "AHT Humidity";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "humidity";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.aht_humidity|default(0) }}";
  doc["uniq_id"] = "aht_humidity_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendBmpHumidityDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/bmp_humidity/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "BMP Humidity";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "humidity";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bmp_humidity|default(0) }}";
  doc["uniq_id"] = "bmp_humidity_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendBmpPressureDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/bmp_pressure/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "BMP Pressure";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "pressure";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bmp_pressure|default(0) }}";
  doc["uniq_id"] = "bmp_pressure_iot_smarthome";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendLastUpdateDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/lastupdate/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Last update";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.lastupdate }}";
  doc["uniq_id"] = "dht_sensor_last_update";
  doc["icon"] = "mdi:calendar-clock";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

/* void sendMQTTVoltageDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/voltage/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Voltage";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "V";
  doc["dev_cla"] = "voltage";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.voltage|default(0) }}";
  doc["uniq_id"] = "dht_sensor_voltage";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
} */

void sendBatteryDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/battery/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Battery";
  doc["stat_t"] = stateTopic;
  doc["unit_of_meas"] = "%";
  doc["dev_cla"] = "battery";
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.battery|default(0) }}";
  doc["uniq_id"] = "dht_sensor_battery";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendBootCountDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/bootcount/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Boot Count";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bootcount}}";
  doc["uniq_id"] = "dht_sensor_bootcount";
  doc["ic"] = "mdi:counter";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendBootReasonDiscoveryMsg(const char *sensorId)
{
  String discoveryTopic = "homeassistant/sensor/" + String(sensorId) + "/bootreason/config";
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";

  DynamicJsonDocument doc(1024);
  char buffer[1024];

  doc["name"] = "Boot Reason";
  doc["stat_t"] = stateTopic;
  doc["frc_upd"] = true;
  doc["val_tpl"] = "{{ value_json.bootreason}}";
  doc["uniq_id"] = "dht_sensor_bootreason";
  doc["ic"] = "mdi:information";

  attachDev(doc, sensorId);

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(discoveryTopic, buffer, n);
  log_P("%s\n", discoveryTopic);
}

void sendDhtSensorConfig(const char *sensorId)
{
  log_P("Send Sensor Config...\n");

  sendDhtTemperatureDiscoveryMsg(sensorId);
  sendDhtHumidityDiscoveryMsg(sensorId);
  sendAhtTemperatureDiscoveryMsg(sensorId);
  sendAhtHumidityDiscoveryMsg(sensorId);
  sendBmpPressureDiscoveryMsg(sensorId);
  sendBmpHumidityDiscoveryMsg(sensorId);
  sendBatteryDiscoveryMsg(sensorId);
  sendBootCountDiscoveryMsg(sensorId);
  sendBootReasonDiscoveryMsg(sensorId);
  sendLastUpdateDiscoveryMsg(sensorId);
}

/* void publishSensorData(const char *sensorId)
{
  String stateTopic = mqtt_prefix + String(sensorId) + "/state";
  DynamicJsonDocument doc(2048);
  char buffer[2048];

  Serial.println("Publish Sensor Data...");

  doc["lastupdate"] = getISODatetime();
  doc["id"] = sensorData.id;
  doc["dht_humidity"] = round2(sensorData.dht_humidity);
  doc["dht_temperature"] = round2(sensorData.dht_temperature);
  doc["aht_humidity"] = round2(sensorData.aht_humidity);
  doc["aht_temperature"] = round2(sensorData.aht_temperature);
  doc["bmp_humidity"] = round2(sensorData.bmp_temperature);
  doc["bmp_pressure"] = round2(sensorData.bmp_pressure);
  doc["bmp_altitude"] = round2(sensorData.bmp_altitude);
  doc["battery"] = sensorData.battery;
  doc["bootreason"] = sensorData.bootReason;
  doc["bootcount"] = sensorData.bootCount;

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(stateTopic.c_str(), buffer, n);
  Serial.println(buffer);
  Serial.println();
} */

/* void getBatteryInfo()
{
  pinMode(A0, INPUT);
  Serial.println("Read Battery...");

  int batterySensorValue = analogRead(A0);
  float voltage = ((batterySensorValue / 1023.0) * 7.5);
  // voltage = ESP.getVcc() / 1000.0;
  // voltage = round2(voltage);
  battery = map(voltage * 100, 280, 420, 0, 100);
  // battery = ((voltage - 2.8) / (4.2 - 2.8)) * 100;
  battery = constrain(battery, 0, 100);

  log_P("Voltage: ");
  log_P(voltage);
  log_P(" V, Battery: ");
  log_P(battery);
  Serial.println(" %");
} */

/* void getSensorData()
{
  dht.begin();
  delay(2000);

  Serial.println("Read Sensor data...");
  humidity = dht.readHumidity() - 20;
  temperatureC = dht.readTemperature();
  // float temperatureF = dht.readTemperature(true);

  if (isnan(humidity) || isnan(temperatureC))
  {
    Serial.println("Failed to read from DHT sensor!");
    // return;
    humidity = 0.0;
    temperatureC = 0.0;
  }

  log_P("Humidity: ");
  log_P(humidity);
  Serial.println(" %");
  log_P("Temperature: ");
  log_P(temperatureC);
  Serial.println(" ºC");
} */

void updateTime()
{
  if (timeClient.update())
    setTime(timeClient.getEpochTime());
}

void connectMQTT()
{
  if (!mqttClient.isConnected())
    reconnect();
}

void disconnectMQTT()
{
  log_P("mqttClient disconnect...\n");
  mqttClient.disconnect();
}

void porocessReceiveMsg(espNow_message_t &msg)
{
  String stateTopic = mqtt_prefix + String(msg.id) + "/state";
  DynamicJsonDocument doc(2048);
  char buffer[2048];

  log_P("Publish Sensor Data...\n");

  doc["lastupdate"] = getISODatetime();
  doc["id"] = sensorData.id;
  doc["dht_humidity"] = round2(sensorData.dht_humidity);
  doc["dht_temperature"] = round2(sensorData.dht_temperature);
  doc["aht_humidity"] = round2(sensorData.aht_humidity);
  doc["aht_temperature"] = round2(sensorData.aht_temperature);
  doc["bmp_humidity"] = round2(sensorData.bmp_temperature);
  doc["bmp_pressure"] = round2(sensorData.bmp_pressure);
  doc["bmp_altitude"] = round2(sensorData.bmp_altitude);
  doc["battery"] = sensorData.battery;
  doc["bootreason"] = sensorData.bootReason;
  doc["bootcount"] = sensorData.bootCount;

  size_t n = serializeJson(doc, buffer);

  mqttClient.publish(stateTopic, buffer, n);

  log_P("%s\n", buffer);
}

// callback function that will be executed when data is received
void OnDataRecv(uint8_t *mac_addr, uint8_t *incomingData, uint8_t len)
{
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x",
           mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
  log_P("Packet received from: %s\n", macStr);
  memcpy(&sensorData, incomingData, sizeof(sensorData));
  msgQueue.enqueue(sensorData);

  log_P("Board ID %s: %u bytes\n", sensorData.id, len);
  log_P("battery: %d\n", sensorData.battery);
  log_P("bootCount: %d\n", sensorData.bootCount);
}

void setup()
{
  log_BEGIN(74880);
  log_P("Starting...\n");

  sprintf(mqtt_clientId, "Sensor-Gateway-%06X", ESP.getChipId());

  // strcpy(mqtt_prefix,"iot_smarthome/sensor/");

  strcpy(mqtt_topic, mqtt_prefix);
  strcat(mqtt_topic, mqtt_clientId);

  strcpy(say_topic, mqtt_topic);
  strcat(say_topic, "/say");

  willTopic = mqtt_topic;
  willTopic += "/status/LWT";

  WiFiConnect();

  timeClient.begin();
  mqttClient.begin(wifiClient);

  // Init ESP-NOW
  if (esp_now_init() != 0)
  {
    log_P("Error initializing ESP-NOW\n");
    ESP.restart();
    delay(200);
  }

  esp_now_register_recv_cb(OnDataRecv);

  // connectMQTT();
}

void loop()
{
  updateTime();
  connectMQTT();
  mqttClient.update();

  if (!msgQueue.isEmpty())
  {
    espNow_message_t msg = msgQueue.dequeue();
    if (strstr(msg.id, "DHT") != NULL)
    {
      sendDhtSensorConfig(msg.id);
      porocessReceiveMsg(msg);
    }
  }

  static unsigned long prev_ms = millis();
  if (millis() > prev_ms + 5000)
  {
    prev_ms = millis();
    // String topic = "iot_smarthome/sensor/" + String(mqtt_clientId) + "say";
    mqttClient.publish(say_topic, "Hello world");
  }
}