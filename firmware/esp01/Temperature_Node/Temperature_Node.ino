#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>

//==================================================
// WIFI CONFIGURATION
//==================================================

const char* WIFI_SSID = "Industrial_ICU";
const char* WIFI_PASSWORD = "ICUChangeMe26";

//==================================================
// ESP32 CONFIGURATION
//==================================================

const char* ESP32_IP_ADDRESS = "192.168.4.1";
const unsigned int ESP32_HTTP_PORT = 80;

//==================================================
// TIMING CONSTANTS
//==================================================

const unsigned long TEMPERATURE_INTERVAL = 5000;
const unsigned long MESSAGE_INTERVAL = 5000;
const unsigned long REPORT_INTERVAL = 10000;

//==================================================
// DS18B20 CONFIGURATION
//==================================================

const uint8_t ONE_WIRE_BUS = 2;  // ESP-01S GPIO2

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

//==================================================
// SYSTEM STATES
//==================================================

String systemStatus = "ONLINE";
String networkStatus = "DISCONNECTED";
String sensorStatus = "OFFLINE";
String temperatureStatus = "WAITING";
String messageStatus = "WAITING";

const String currentBuild = "BUILD-006";

String lastMessage = "NOT AVAILABLE";

//==================================================
// TEMPERATURE VARIABLES
//==================================================

float currentTemperature = DEVICE_DISCONNECTED_C;
float previousTemperature = DEVICE_DISCONNECTED_C;

//==================================================
// SYSTEM VARIABLES
//==================================================

unsigned long systemUptime = 0;
unsigned long previousTemperatureTime = 0;
unsigned long previousMessageTime = 0;
unsigned long previousReportTime = 0;

//==================================================
// SYSTEM INITIALIZATION
//==================================================

void initializeSystem() {
  systemStatus = "ONLINE";
}

void initializeESP01() {
  Serial.println();
  Serial.println("====================================");
  Serial.println(" ESP-01S TEMPERATURE MONITOR");
  Serial.println(" BUILD-006");
  Serial.println("====================================");
  Serial.println();
}

void updateSystemUptime() {
  systemUptime = millis() / 1000;
}

//==================================================
// WIFI FUNCTIONS
//==================================================

void connectWiFi() {

  Serial.println();
  Serial.println("CONNECTING TO ESP32 ACCESS POINT...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startAttemptTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startAttemptTime < 20000UL) {

    Serial.print(".");
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED) {

    networkStatus = "CONNECTED";

    Serial.println();
    Serial.println("WIFI CONNECTION SUCCESSFUL");

    Serial.print("CONNECTED NETWORK: ");
    Serial.println(WiFi.SSID());

    Serial.print("ESP-01S IP ADDRESS: ");
    Serial.println(WiFi.localIP());

    Serial.print("ESP32 GATEWAY: ");
    Serial.println(WiFi.gatewayIP());

  } else {

    networkStatus = "FAILED";

    Serial.println();
    Serial.println("WIFI CONNECTION FAILED");
  }

  Serial.println();
}

void maintainWiFi() {

  if (WiFi.status() == WL_CONNECTED) {
    networkStatus = "CONNECTED";
    return;
  }

  networkStatus = "DISCONNECTED";

  static unsigned long lastReconnectAttempt = 0;

  if (millis() - lastReconnectAttempt >= 5000UL) {

    lastReconnectAttempt = millis();

    Serial.println("Wi-Fi disconnected. Reconnecting...");

    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

//==================================================
// DS18B20 FUNCTIONS
//==================================================

void initializeDS18B20() {

  sensors.begin();

  if (sensors.getDeviceCount() > 0) {

    sensorStatus = "ONLINE";

    Serial.println("DS18B20 SENSOR DETECTED");

  } else {

    sensorStatus = "OFFLINE";

    Serial.println("WARNING: DS18B20 NOT DETECTED");
  }

  Serial.println();
}

bool acquireTemperature() {

  sensors.requestTemperatures();

  float reading = sensors.getTempCByIndex(0);

  if (reading == DEVICE_DISCONNECTED_C ||
      reading < -55.0f ||
      reading > 125.0f) {

    sensorStatus = "OFFLINE";
    temperatureStatus = "ERROR";
    lastMessage = "SENSOR ERROR";

    Serial.println("ERROR: Invalid DS18B20 reading");

    return false;
  }

  previousTemperature = currentTemperature;
  currentTemperature = reading;

  sensorStatus = "ONLINE";
  temperatureStatus = "AVAILABLE";

  lastMessage = String(currentTemperature, 1) + " C";

  return true;
}

void updateTemperature() {

  acquireTemperature();
}

//==================================================
// COMMUNICATION WITH ESP32
//==================================================

void transmitMessage() {

  if (WiFi.status() != WL_CONNECTED) {

    messageStatus = "FAILED";

    Serial.println("TRANSMISSION FAILED: Wi-Fi disconnected");

    return;
  }

  if (sensorStatus != "ONLINE" ||
      currentTemperature == DEVICE_DISCONNECTED_C) {

    messageStatus = "SKIPPED";

    Serial.println("TRANSMISSION SKIPPED: No valid temperature");

    return;
  }

  WiFiClient client;
  HTTPClient http;

  String url = String("http://") +
               ESP32_IP_ADDRESS +
               ":" +
               String(ESP32_HTTP_PORT) +
               "/update?temperature=" +
               String(currentTemperature, 1);

  http.setTimeout(3000);

  Serial.println();
  Serial.println("SENDING TEMPERATURE TO ESP32");

  Serial.print("URL: ");
  Serial.println(url);

  if (!http.begin(client, url)) {

    messageStatus = "FAILED";

    Serial.println("ERROR: HTTP INITIALIZATION FAILED");

    return;
  }

  int responseCode = http.GET();

  if (responseCode >= 200 && responseCode < 300) {

    messageStatus = "TRANSMITTED";

    Serial.print("HTTP RESPONSE CODE: ");
    Serial.println(responseCode);

    Serial.print("ESP32 RESPONSE: ");
    Serial.println(http.getString());

    Serial.print("TEMPERATURE SENT: ");
    Serial.print(currentTemperature, 1);
    Serial.println(" C");

  } else {

    messageStatus = "FAILED";

    Serial.print("HTTP TRANSMISSION FAILED: ");
    Serial.println(responseCode);

    if (responseCode > 0) {

      Serial.println(http.getString());

    } else {

      Serial.println(http.errorToString(responseCode));
    }
  }

  http.end();

  Serial.println();
}

//==================================================
// STATUS REPORT
//==================================================

void statusReport() {

  Serial.println();
  Serial.println("====================================");
  Serial.println(" ESP-01S TEMPERATURE STATUS");
  Serial.println("====================================");

  updateSystemUptime();

  Serial.print("SYSTEM STATUS: ");
  Serial.println(systemStatus);

  Serial.print("NETWORK STATUS: ");
  Serial.println(networkStatus);

  Serial.print("ESP-01S IP: ");

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("NOT AVAILABLE");
  }

  Serial.print("SENSOR STATUS: ");
  Serial.println(sensorStatus);

  Serial.print("TEMPERATURE STATUS: ");
  Serial.println(temperatureStatus);

  Serial.print("TEMPERATURE: ");

  if (sensorStatus == "ONLINE") {

    Serial.print(currentTemperature, 1);
    Serial.println(" C");

  } else {

    Serial.println("NOT AVAILABLE");
  }

  Serial.print("MESSAGE STATUS: ");
  Serial.println(messageStatus);

  Serial.print("LAST MESSAGE: ");
  Serial.println(lastMessage);

  Serial.print("UPTIME: ");
  Serial.print(systemUptime);
  Serial.println(" seconds");

  Serial.println("====================================");
  Serial.println();
}

//==================================================
// MAIN SERVICE
//==================================================

void runESP01() {

  updateSystemUptime();

  maintainWiFi();

  unsigned long currentTime = millis();

  // Temperature measurement
  if (currentTime - previousTemperatureTime >=
      TEMPERATURE_INTERVAL) {

    previousTemperatureTime = currentTime;

    updateTemperature();
  }

  // Send temperature to ESP32
  if (currentTime - previousMessageTime >=
      MESSAGE_INTERVAL) {

    previousMessageTime = currentTime;

    transmitMessage();
  }

  // Print status report
  if (currentTime - previousReportTime >=
      REPORT_INTERVAL) {

    previousReportTime = currentTime;

    statusReport();
  }
}

//==================================================
// SETUP
//==================================================

void setup() {

  Serial.begin(115200);

  delay(2000);

  initializeSystem();

  initializeESP01();

  connectWiFi();

  initializeDS18B20();

  // Schedule initial measurement and transmission.
  previousTemperatureTime = millis() - TEMPERATURE_INTERVAL;
  previousMessageTime = millis() - MESSAGE_INTERVAL;
  previousReportTime = millis();
}

//==================================================
// LOOP
//==================================================

void loop() {

  runESP01();
}
