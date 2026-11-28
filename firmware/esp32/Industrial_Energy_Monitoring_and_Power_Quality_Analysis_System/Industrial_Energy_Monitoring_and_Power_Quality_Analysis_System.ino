/*
  Industrial Energy Monitoring and Power Quality Analysis System
  ESP32 Industrial Control Unit (ICU)

  Network:
  - Access Point: Industrial_ICU
  - Station: Home Wi-Fi
  - HTTP API: Port 80
  - USB Serial: Debugging and commands

  Sensors:
  - BME280: SDA GPIO21, SCL GPIO22
  - PZEM-004T: RX GPIO16, TX GPIO17

  Relays:
  - Fan: GPIO27
  - Bulb: GPIO25

  Required libraries:
  - Adafruit BME280 Library
  - Adafruit Unified Sensor
  - PZEM004Tv30
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <PZEM004Tv30.h>
#include <math.h>
#include <stdlib.h>

// ==================================================
// 1. WIFI CONFIGURATION
// ==================================================

// Existing ICU access point: keep unchanged
const char* AP_SSID = "Industrial_ICU";
const char* AP_PASSWORD = "ICUChangeMe26";

// Replace these two values with your home Wi-Fi details
const char* WIFI_SSID = "House 12 A";
const char* WIFI_PASSWORD = "38951596";

// ICU access point IP configuration
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_GATEWAY(192, 168, 4, 1);
const IPAddress AP_SUBNET(255, 255, 255, 0);

// ==================================================
// 2. FIRMWARE AND PIN CONFIGURATION
// ==================================================

const char* FIRMWARE_VERSION = "v2.3.0";
const char* BUILD_NUMBER = "BUILD-005-HOME-WIFI";

constexpr uint8_t FAN_RELAY_PIN = 27;
constexpr uint8_t BULB_RELAY_PIN = 25;

constexpr uint8_t I2C_SDA_PIN = 21;
constexpr uint8_t I2C_SCL_PIN = 22;

constexpr int PZEM_RX_PIN = 16;
constexpr int PZEM_TX_PIN = 17;

constexpr bool RELAY_ACTIVE_LOW = true;

constexpr unsigned long SENSOR_UPDATE_INTERVAL_MS = 2000;
constexpr unsigned long STATUS_REPORT_INTERVAL_MS = 5000;

// ==================================================
// 3. OBJECTS
// ==================================================

WebServer server(80);

Adafruit_BME280 bme;

HardwareSerial PZEMSerial(2);

PZEM004Tv30 pzem(
  PZEMSerial,
  PZEM_RX_PIN,
  PZEM_TX_PIN
);

// ==================================================
// 4. SYSTEM STATE
// ==================================================

bool bmeAvailable = false;
bool pzemAvailable = false;

bool fanOn = false;
bool bulbOn = false;

float bmeTemperatureC = NAN;
float bmeHumidityPct = NAN;
float bmePressureHpa = NAN;

float voltageV = NAN;
float currentA = NAN;
float powerW = NAN;
float energyKWh = NAN;
float frequencyHz = NAN;
float powerFactor = NAN;

String remoteTemperature = "NOT AVAILABLE";
String remoteVibration = "NOT AVAILABLE";

String temperatureStatus = "WAITING";
String vibrationStatus = "WAITING";

unsigned long lastSensorUpdate = 0;
unsigned long lastStatusReport = 0;
unsigned long lastWiFiCheck = 0;

String serialCommandBuffer;

// ==================================================
// 5. HELPER FUNCTIONS
// ==================================================

String jsonFloat(float value, uint8_t decimals = 2) {
  if (!isfinite(value)) {
    return "null";
  }

  return String(value, (unsigned int)decimals);
}

void setRelay(uint8_t pin, bool on) {
  const uint8_t activeLevel =
    RELAY_ACTIVE_LOW ? LOW : HIGH;

  const uint8_t inactiveLevel =
    RELAY_ACTIVE_LOW ? HIGH : LOW;

  digitalWrite(pin, on ? activeLevel : inactiveLevel);
}

bool parseFiniteArg(
  const String& argName,
  float& out,
  bool allowNegative = true
) {
  if (!server.hasArg(argName)) {
    return false;
  }

  String value = server.arg(argName);
  value.trim();

  char* endPtr = nullptr;

  float number = strtof(value.c_str(), &endPtr);

  if (
    value.length() == 0 ||
    endPtr == value.c_str() ||
    *endPtr != '\0' ||
    !isfinite(number)
  ) {
    return false;
  }

  if (!allowNegative && number < 0.0f) {
    return false;
  }

  out = number;
  return true;
}

// ==================================================
// 6. SENSOR FUNCTIONS
// ==================================================

void updateBME280() {
  if (!bmeAvailable) {
    return;
  }

  float temperature = bme.readTemperature();
  float humidity = bme.readHumidity();
  float pressure = bme.readPressure() / 100.0F;

  if (
    isfinite(temperature) &&
    isfinite(humidity) &&
    isfinite(pressure)
  ) {
    bmeTemperatureC = temperature;
    bmeHumidityPct = humidity;
    bmePressureHpa = pressure;
  } else {
    bmeAvailable = false;
    Serial.println("BME280 read error.");
  }
}

void updatePZEM() {
  float voltage = pzem.voltage();
  float current = pzem.current();
  float power = pzem.power();
  float energy = pzem.energy();
  float frequency = pzem.frequency();
  float pf = pzem.pf();

  if (isfinite(voltage)) voltageV = voltage;
  if (isfinite(current)) currentA = current;
  if (isfinite(power)) powerW = power;
  if (isfinite(energy)) energyKWh = energy;
  if (isfinite(frequency)) frequencyHz = frequency;
  if (isfinite(pf)) powerFactor = pf;

  pzemAvailable =
    isfinite(voltage) ||
    isfinite(current) ||
    isfinite(power) ||
    isfinite(energy);
}

// ==================================================
// 7. HTTP STATUS API
// ==================================================

void handleApiStatus() {
  String json = "{";

  json += "\"system_status\":\"ONLINE\",";
  json += "\"system_health\":\"";
  json += (bmeAvailable || pzemAvailable)
    ? "HEALTHY"
    : "DEGRADED";
  json += "\",";

  json += "\"firmware_version\":\"";
  json += FIRMWARE_VERSION;
  json += "\",";

  json += "\"build_number\":\"";
  json += BUILD_NUMBER;
  json += "\",";

  json += "\"uptime_seconds\":";
  json += String(millis() / 1000UL);
  json += ",";

  json += "\"network_mode\":\"AP_STA\",";

  json += "\"ssid\":\"";
  json += AP_SSID;
  json += "\",";

  json += "\"ap_ip_address\":\"";
  json += WiFi.softAPIP().toString();
  json += "\",";

  json += "\"wifi_connected\":";
  json += (WiFi.status() == WL_CONNECTED)
    ? "true"
    : "false";
  json += ",";

  json += "\"wifi_ip_address\":\"";
  json += WiFi.status() == WL_CONNECTED
    ? WiFi.localIP().toString()
    : "";
  json += "\",";

  json += "\"temperature\":\"";
  json += remoteTemperature;
  json += "\",";

  json += "\"temperature_status\":\"";
  json += temperatureStatus;
  json += "\",";

  json += "\"vibration\":\"";
  json += remoteVibration;
  json += "\",";

  json += "\"vibration_status\":\"";
  json += vibrationStatus;
  json += "\",";

  json += "\"bme280_status\":\"";
  json += bmeAvailable ? "ONLINE" : "ERROR";
  json += "\",";

  json += "\"bme280_temperature_c\":";
  json += jsonFloat(bmeTemperatureC);
  json += ",";

  json += "\"bme280_humidity_pct\":";
  json += jsonFloat(bmeHumidityPct);
  json += ",";

  json += "\"bme280_pressure_hpa\":";
  json += jsonFloat(bmePressureHpa);
  json += ",";

  json += "\"pzem_status\":\"";
  json += pzemAvailable ? "ONLINE" : "WAITING_OR_ERROR";
  json += "\",";

  json += "\"voltage_v\":";
  json += jsonFloat(voltageV);
  json += ",";

  json += "\"current_a\":";
  json += jsonFloat(currentA, 3);
  json += ",";

  json += "\"power_w\":";
  json += jsonFloat(powerW);
  json += ",";

  json += "\"energy_kwh\":";
  json += jsonFloat(energyKWh, 3);
  json += ",";

  json += "\"frequency_hz\":";
  json += jsonFloat(frequencyHz);
  json += ",";

  json += "\"power_factor\":";
  json += jsonFloat(powerFactor, 3);
  json += ",";

  json += "\"fan_on\":";
  json += fanOn ? "true" : "false";
  json += ",";

  json += "\"bulb_on\":";
  json += bulbOn ? "true" : "false";

  json += "}";

  server.send(200, "application/json", json);
}

// ==================================================
// 8. ESP-01S SENSOR UPDATE ENDPOINT
// ==================================================

void handleUpdate() {
  float value;

  if (parseFiniteArg("temperature", value)) {
    remoteTemperature = String(value, 2);
    temperatureStatus = "ONLINE";

    Serial.printf(
      "Received TTMN temperature: %.2f C\n",
      value
    );

    server.send(
      200,
      "application/json",
      "{\"ok\":true,\"sensor\":\"temperature\",\"value\":" +
      remoteTemperature + "}"
    );

    return;
  }

  if (parseFiniteArg("vibration", value, false)) {
    remoteVibration = String(value, 4);
    vibrationStatus = "ONLINE";

    Serial.printf(
      "Received MVMN vibration RMS: %.4f g\n",
      value
    );

    server.send(
      200,
      "application/json",
      "{\"ok\":true,\"sensor\":\"vibration\",\"value\":" +
      remoteVibration + "}"
    );

    return;
  }

  server.send(
    400,
    "application/json",
    "{\"error\":\"Provide a valid temperature or vibration parameter\"}"
  );
}

// ==================================================
// 9. RELAY CONTROL ENDPOINT
// ==================================================

bool parseOnOff(String value, bool& on) {
  value.toLowerCase();

  if (
    value == "on" ||
    value == "1" ||
    value == "true"
  ) {
    on = true;
    return true;
  }

  if (
    value == "off" ||
    value == "0" ||
    value == "false"
  ) {
    on = false;
    return true;
  }

  return false;
}

void handleControl() {
  if (
    !server.hasArg("device") ||
    !server.hasArg("state")
  ) {
    server.send(
      400,
      "application/json",
      "{\"error\":\"Use /api/control?device=fan|bulb&state=on|off\"}"
    );

    return;
  }

  String device = server.arg("device");
  device.toLowerCase();

  bool requestedState;

  if (!parseOnOff(server.arg("state"), requestedState)) {
    server.send(
      400,
      "application/json",
      "{\"error\":\"state must be on or off\"}"
    );

    return;
  }

  if (device == "fan") {
    fanOn = requestedState;
    setRelay(FAN_RELAY_PIN, fanOn);
  } else if (device == "bulb" || device == "light") {
    bulbOn = requestedState;
    setRelay(BULB_RELAY_PIN, bulbOn);
  } else {
    server.send(
      400,
      "application/json",
      "{\"error\":\"device must be fan or bulb\"}"
    );

    return;
  }

  String response =
    "{\"ok\":true,\"device\":\"" + device +
    "\",\"state\":\"" +
    String(requestedState ? "on" : "off") +
    "\"}";

  server.send(200, "application/json", response);

  Serial.printf(
    "Control: %s -> %s\n",
    device.c_str(),
    requestedState ? "ON" : "OFF"
  );
}

// ==================================================
// 10. USB SERIAL COMMANDS
// ==================================================

void printSerialStatus() {
  Serial.print("{\"ok\":true,");
  Serial.print("\"system_status\":\"ONLINE\",");
  Serial.print("\"fan_on\":");
  Serial.print(fanOn ? "true" : "false");
  Serial.print(",\"bulb_on\":");
  Serial.print(bulbOn ? "true" : "false");

  Serial.print(",\"wifi_connected\":");
  Serial.print(WiFi.status() == WL_CONNECTED
    ? "true"
    : "false");

  Serial.print(",\"wifi_ip_address\":\"");
  Serial.print(WiFi.localIP().toString());

  Serial.print("\",\"ap_ip_address\":\"");
  Serial.print(WiFi.softAPIP().toString());

  Serial.println("\"}");
}

void processSerialCommand(String command) {
  command.trim();
  command.toUpperCase();

  if (command.length() == 0) {
    return;
  }

  if (command == "STATUS") {
    printSerialStatus();
    return;
  }

  if (command == "FAN ON") {
    fanOn = true;
    setRelay(FAN_RELAY_PIN, true);
    Serial.println("{\"ok\":true,\"device\":\"fan\",\"state\":\"on\"}");
    return;
  }

  if (command == "FAN OFF") {
    fanOn = false;
    setRelay(FAN_RELAY_PIN, false);
    Serial.println("{\"ok\":true,\"device\":\"fan\",\"state\":\"off\"}");
    return;
  }

  if (command == "BULB ON") {
    bulbOn = true;
    setRelay(BULB_RELAY_PIN, true);
    Serial.println("{\"ok\":true,\"device\":\"bulb\",\"state\":\"on\"}");
    return;
  }

  if (command == "BULB OFF") {
    bulbOn = false;
    setRelay(BULB_RELAY_PIN, false);
    Serial.println("{\"ok\":true,\"device\":\"bulb\",\"state\":\"off\"}");
    return;
  }

  Serial.println(
    "{\"ok\":false,\"error\":\"Unknown command\"}"
  );
}

void handleSerialCommands() {
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());

    if (c == '\r') {
      continue;
    }

    if (c == '\n') {
      processSerialCommand(serialCommandBuffer);
      serialCommandBuffer = "";
    } else if (serialCommandBuffer.length() < 80) {
      serialCommandBuffer += c;
    } else {
      serialCommandBuffer = "";
      Serial.println(
        "{\"ok\":false,\"error\":\"Command too long\"}"
      );
    }
  }
}

// ==================================================
// 11. SENSOR INITIALIZATION
// ==================================================

void initializeSensors() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  bmeAvailable = bme.begin(0x76);

  if (!bmeAvailable) {
    bmeAvailable = bme.begin(0x77);
  }

  Serial.printf(
    "BME280: %s\n",
    bmeAvailable ? "ONLINE" : "NOT DETECTED"
  );

  PZEMSerial.begin(
    9600,
    SERIAL_8N1,
    PZEM_RX_PIN,
    PZEM_TX_PIN
  );

  Serial.println(
    "PZEM-004T initialized; waiting for readings."
  );
}

// ==================================================
// 12. WEB SERVER INITIALIZATION
// ==================================================

void initializeWebServer() {
  server.on("/", HTTP_GET, handleApiStatus);
  server.on("/api/status", HTTP_GET, handleApiStatus);

  server.on("/update", HTTP_GET, handleUpdate);

  server.on("/api/control", HTTP_GET, handleControl);

  server.onNotFound([]() {
    server.send(
      404,
      "application/json",
      "{\"error\":\"Endpoint not found\"}"
    );
  });

  server.begin();

  Serial.println("HTTP API: ONLINE");
  Serial.println("GET /api/status");
  Serial.println("GET /update?temperature=<C>");
  Serial.println("GET /update?vibration=<gRMS>");
  Serial.println("GET /api/control?device=fan&state=on");
  Serial.println("GET /api/control?device=bulb&state=off");
}

// ==================================================
// 13. WIFI INITIALIZATION
// ==================================================

void initializeWiFi() {
  WiFi.mode(WIFI_AP_STA);

  WiFi.setAutoReconnect(true);

  WiFi.softAPConfig(
    AP_IP,
    AP_GATEWAY,
    AP_SUBNET
  );

  if (WiFi.softAP(AP_SSID, AP_PASSWORD)) {
    Serial.println("ICU Access Point: ONLINE");

    Serial.printf(
      "AP SSID: %s\n",
      AP_SSID
    );

    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println(
      "ERROR: ICU Access Point failed to start"
    );
  }

  Serial.printf(
    "Connecting to home Wi-Fi: %s\n",
    WIFI_SSID
  );

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startAttempt = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startAttempt < 20000
  ) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Home Wi-Fi: CONNECTED");

    Serial.print("ESP32 home Wi-Fi IP: ");
    Serial.println(WiFi.localIP());

    Serial.print("Wi-Fi signal strength: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  } else {
    Serial.println("Home Wi-Fi: CONNECTION FAILED");
    Serial.println(
      "ICU access point remains available."
    );
  }
}

// ==================================================
// 14. SETUP
// ==================================================

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=================================");
  Serial.println("INDUSTRIAL ICU");
  Serial.println("HOME WIFI FIRMWARE");
  Serial.println("=================================");

  pinMode(FAN_RELAY_PIN, OUTPUT);
  pinMode(BULB_RELAY_PIN, OUTPUT);

  // Keep both relays OFF at startup.
  setRelay(FAN_RELAY_PIN, false);
  setRelay(BULB_RELAY_PIN, false);

  initializeWiFi();
  initializeSensors();
  initializeWebServer();

  Serial.println("ICU initialization complete.");
}

// ==================================================
// 15. MAIN LOOP
// ==================================================

void loop() {
  server.handleClient();

  handleSerialCommands();

  unsigned long now = millis();

  if (
    now - lastSensorUpdate >=
    SENSOR_UPDATE_INTERVAL_MS
  ) {
    lastSensorUpdate = now;

    updateBME280();
    updatePZEM();
  }

  if (
    now - lastStatusReport >=
    STATUS_REPORT_INTERVAL_MS
  ) {
    lastStatusReport = now;

    Serial.printf(
      "BME280=%s | PZEM=%s | TTMN=%s | MVMN=%s | FAN=%s | BULB=%s\n",
      bmeAvailable ? "ONLINE" : "ERROR",
      pzemAvailable ? "ONLINE" : "WAITING/ERROR",
      temperatureStatus.c_str(),
      vibrationStatus.c_str(),
      fanOn ? "ON" : "OFF",
      bulbOn ? "ON" : "OFF"
    );

    Serial.printf(
      "AP IP: %s | Home Wi-Fi: %s | Home IP: %s\n",
      WiFi.softAPIP().toString().c_str(),
      WiFi.status() == WL_CONNECTED
        ? "CONNECTED"
        : "DISCONNECTED",
      WiFi.localIP().toString().c_str()
    );
  }

  // Reconnect if home Wi-Fi disconnects.
  if (
    now - lastWiFiCheck >= 10000
  ) {
    lastWiFiCheck = now;

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println(
        "Home Wi-Fi disconnected; attempting reconnect..."
      );

      WiFi.reconnect();
    }
  }

  delay(2);
}