
#include <Wire.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <math.h>

// ============================================================
// WIFI CONFIGURATION
// ============================================================

const char* WIFI_SSID = "Industrial_ICU";
const char* WIFI_PASSWORD = "ICUChangeMe26";

const unsigned long RECONNECT_INTERVAL = 5000;

unsigned long lastReconnectAttempt = 0;

// ============================================================
// ESP32 CONFIGURATION
// ============================================================

const char* ESP32_IP_ADDRESS = "192.168.4.1";
const unsigned int ESP32_HTTP_PORT = 80;

const String CURRENT_BUILD = "BUILD-006";

// ============================================================
// MPU6050 CONFIGURATION
// ============================================================

#define MPU6050_ADDRESS 0x68

#define WHO_AM_I_REG       0x75
#define PWR_MGMT_1_REG     0x6B
#define ACCEL_XOUT_H_REG   0x3B

// ESP-01S I2C pins
const int SDA_PIN = 2;   // GPIO2
const int SCL_PIN = 0;   // GPIO0

// MPU6050 accelerometer sensitivity: +/-2g
const float ACCEL_SCALE = 16384.0f;

// ============================================================
// VIBRATION PROCESSING CONFIGURATION
// ============================================================

const int SAMPLE_COUNT = 100;
const int SAMPLE_DELAY_MS = 10;

const float GRAVITY_ALPHA = 0.95f;

// ============================================================
// SYSTEM STATES
// ============================================================

String systemStatus = "ONLINE";
String networkStatus = "DISCONNECTED";
String sensorStatus = "WAITING";
String transmissionStatus = "WAITING";

// ============================================================
// GRAVITY ESTIMATE
// ============================================================

float gravityX = 0.0f;
float gravityY = 0.0f;
float gravityZ = 0.0f;

// ============================================================
// VIBRATION VARIABLES
// ============================================================

float vibrationRMS = 0.0f;

uint16_t validSamples = 0;
uint16_t failedSamples = 0;

unsigned long systemUptime = 0;

// ============================================================
// MPU6050 REGISTER FUNCTIONS
// ============================================================

void writeRegister(
  uint8_t registerAddress,
  uint8_t value
) {
  Wire.beginTransmission(MPU6050_ADDRESS);

  Wire.write(registerAddress);
  Wire.write(value);

  Wire.endTransmission();
}

// ============================================================
// READ REGISTER
// ============================================================

uint8_t readRegister(
  uint8_t registerAddress
) {
  Wire.beginTransmission(MPU6050_ADDRESS);

  Wire.write(registerAddress);

  if (Wire.endTransmission(false) != 0) {
    return 0;
  }

  Wire.requestFrom(
    (uint8_t)MPU6050_ADDRESS,
    (uint8_t)1
  );

  if (Wire.available()) {
    return Wire.read();
  }

  return 0;
}

// ============================================================
// READ RAW ACCELERATION
// ============================================================

bool readRawAcceleration(
  int16_t &x,
  int16_t &y,
  int16_t &z
) {
  Wire.beginTransmission(MPU6050_ADDRESS);

  Wire.write(ACCEL_XOUT_H_REG);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  uint8_t bytesReceived = Wire.requestFrom(
    (uint8_t)MPU6050_ADDRESS,
    (uint8_t)6
  );

  if (bytesReceived != 6) {
    return false;
  }

  x = ((int16_t)Wire.read() << 8) | Wire.read();
  y = ((int16_t)Wire.read() << 8) | Wire.read();
  z = ((int16_t)Wire.read() << 8) | Wire.read();

  return true;
}

// ============================================================
// CONVERT RAW ACCELERATION TO g
// ============================================================

float rawToG(int16_t rawValue) {
  return rawValue / ACCEL_SCALE;
}

// ============================================================
// UPDATE GRAVITY ESTIMATE
// ============================================================

void updateGravityEstimate(
  float x,
  float y,
  float z
) {
  gravityX =
    GRAVITY_ALPHA * gravityX +
    (1.0f - GRAVITY_ALPHA) * x;

  gravityY =
    GRAVITY_ALPHA * gravityY +
    (1.0f - GRAVITY_ALPHA) * y;

  gravityZ =
    GRAVITY_ALPHA * gravityZ +
    (1.0f - GRAVITY_ALPHA) * z;
}

// ============================================================
// CALCULATE DYNAMIC ACCELERATION MAGNITUDE
// ============================================================

float calculateDynamicMagnitude(
  float x,
  float y,
  float z
) {
  float dynamicX = x - gravityX;
  float dynamicY = y - gravityY;
  float dynamicZ = z - gravityZ;

  float magnitude = sqrt(
    dynamicX * dynamicX +
    dynamicY * dynamicY +
    dynamicZ * dynamicZ
  );

  return magnitude;
}

// ============================================================
// CALCULATE VIBRATION RMS
// Existing processing logic retained
// ============================================================

float calculateVibrationRMS(
  uint16_t &validSampleCount,
  uint16_t &failedSampleCount
) {
  float sumSquares = 0.0f;

  validSampleCount = 0;
  failedSampleCount = 0;

  for (int i = 0; i < SAMPLE_COUNT; i++) {

    int16_t rawX;
    int16_t rawY;
    int16_t rawZ;

    bool success = readRawAcceleration(
      rawX,
      rawY,
      rawZ
    );

    if (success) {

      float accelX = rawToG(rawX);
      float accelY = rawToG(rawY);
      float accelZ = rawToG(rawZ);

      updateGravityEstimate(
        accelX,
        accelY,
        accelZ
      );

      float dynamicMagnitude =
        calculateDynamicMagnitude(
          accelX,
          accelY,
          accelZ
        );

      sumSquares +=
        dynamicMagnitude * dynamicMagnitude;

      validSampleCount++;

    } else {

      failedSampleCount++;
    }

    // Allow ESP8266 Wi-Fi background processing
    delay(SAMPLE_DELAY_MS);
  }

  if (validSampleCount == 0) {
    return 0.0f;
  }

  float rms = sqrt(
    sumSquares / validSampleCount
  );

  return rms;
}

// ============================================================
// CONNECT TO ESP32 ACCESS POINT
// ============================================================

void connectToWiFi() {

  Serial.println();
  Serial.println("CONNECTING TO ESP32 ACCESS POINT...");

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  unsigned long startTime = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startTime < 15000UL
  ) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    networkStatus = "CONNECTED";

    Serial.println("WIFI CONNECTION SUCCESSFUL");

    Serial.print("NETWORK: ");
    Serial.println(WiFi.SSID());

    Serial.print("ESP-01S IP: ");
    Serial.println(WiFi.localIP());

    Serial.print("ESP32 GATEWAY: ");
    Serial.println(WiFi.gatewayIP());

    Serial.print("SIGNAL STRENGTH: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");

  } else {

    networkStatus = "DISCONNECTED";

    Serial.println("WIFI CONNECTION FAILED");
  }

  Serial.println();
}

// ============================================================
// CHECK WIFI CONNECTION
// ============================================================

void checkWiFi() {

  if (WiFi.status() == WL_CONNECTED) {

    networkStatus = "CONNECTED";

    return;
  }

  networkStatus = "DISCONNECTED";

  if (
    millis() - lastReconnectAttempt >=
    RECONNECT_INTERVAL
  ) {

    lastReconnectAttempt = millis();

    Serial.println("WIFI DISCONNECTED");
    Serial.println("ATTEMPTING RECONNECTION...");

    WiFi.disconnect();

    WiFi.begin(
      WIFI_SSID,
      WIFI_PASSWORD
    );
  }
}

// ============================================================
// TRANSMIT VIBRATION DATA TO ESP32
// ============================================================

void transmitVibration(float rmsValue) {

  if (WiFi.status() != WL_CONNECTED) {

    transmissionStatus = "FAILED";

    Serial.println(
      "TRANSMISSION FAILED: WIFI DISCONNECTED"
    );

    return;
  }

  if (validSamples == 0) {

    transmissionStatus = "SKIPPED";

    Serial.println(
      "TRANSMISSION SKIPPED: NO VALID MPU6050 SAMPLES"
    );

    return;
  }

  WiFiClient client;
  HTTPClient http;

  String url = String("http://") +
               ESP32_IP_ADDRESS +
               ":" +
               String(ESP32_HTTP_PORT) +
               "/update?vibration=" +
               String(rmsValue, 4);

  http.setTimeout(3000);

  Serial.println();
  Serial.println("SENDING VIBRATION DATA TO ESP32");

  Serial.print("URL: ");
  Serial.println(url);

  if (!http.begin(client, url)) {

    transmissionStatus = "FAILED";

    Serial.println("HTTP INITIALIZATION FAILED");

    return;
  }

  int responseCode = http.GET();

  if (responseCode >= 200 && responseCode < 300) {

    transmissionStatus = "TRANSMITTED";

    Serial.print("HTTP RESPONSE CODE: ");
    Serial.println(responseCode);

    Serial.print("ESP32 RESPONSE: ");
    Serial.println(http.getString());

    Serial.print("VIBRATION RMS SENT: ");
    Serial.print(rmsValue, 4);
    Serial.println(" g");

  } else {

    transmissionStatus = "FAILED";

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

// ============================================================
// STATUS REPORT
// ============================================================

void statusReport() {

  systemUptime = millis() / 1000;

  Serial.println();
  Serial.println("================================");
  Serial.println(" ESP-01S VIBRATION NODE");
  Serial.println(" BUILD-006");
  Serial.println("================================");

  Serial.print("SYSTEM STATUS: ");
  Serial.println(systemStatus);

  Serial.print("NETWORK STATUS: ");
  Serial.println(networkStatus);

  Serial.print("SENSOR STATUS: ");
  Serial.println(sensorStatus);

  Serial.print("VALID SAMPLES: ");
  Serial.println(validSamples);

  Serial.print("FAILED SAMPLES: ");
  Serial.println(failedSamples);

  Serial.print("VIBRATION RMS: ");
  Serial.print(vibrationRMS, 4);
  Serial.println(" g");

  Serial.print("TRANSMISSION STATUS: ");
  Serial.println(transmissionStatus);

  Serial.print("UPTIME: ");
  Serial.print(systemUptime);
  Serial.println(" seconds");

  if (WiFi.status() == WL_CONNECTED) {

    Serial.print("ESP-01S IP: ");
    Serial.println(WiFi.localIP());

    Serial.print("WIFI RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  }

  Serial.println("================================");
  Serial.println();
}

// ============================================================
// SETUP
// ============================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println("ESP-01S VIBRATION NODE");
  Serial.println("MPU6050 + ESP32 AP");
  Serial.println("BUILD-006");
  Serial.println("================================");

  // Start I2C
  Wire.begin(
    SDA_PIN,
    SCL_PIN
  );

  // Wake up MPU6050
  writeRegister(
    PWR_MGMT_1_REG,
    0x00
  );

  delay(100);

  // Check MPU6050 identity
  uint8_t deviceID = readRegister(
    WHO_AM_I_REG
  );

  Serial.print("MPU6050 WHO_AM_I: 0x");
  Serial.println(deviceID, HEX);

  if (deviceID == 0x68) {

    sensorStatus = "ONLINE";

    Serial.println("MPU6050 DETECTED");

  } else {

    sensorStatus = "ERROR";

    Serial.println(
      "WARNING: MPU6050 NOT DETECTED"
    );
  }

  // Connect to ESP32 AP
  connectToWiFi();

  lastReconnectAttempt = millis();

  Serial.println();
  Serial.println("VIBRATION NODE INITIALIZATION COMPLETE");
}

// ============================================================
// MAIN LOOP
// ============================================================

void loop() {

  // Maintain Wi-Fi connection
  checkWiFi();

  // Calculate vibration using existing processing
  vibrationRMS = calculateVibrationRMS(
    validSamples,
    failedSamples
  );

  // Display measurement
  Serial.print("Valid: ");
  Serial.print(validSamples);

  Serial.print("/");
  Serial.print(SAMPLE_COUNT);

  Serial.print(" | Failed: ");
  Serial.print(failedSamples);

  Serial.print(" | Vibration RMS: ");
  Serial.print(vibrationRMS, 4);

  Serial.println(" g");

  // Display Wi-Fi state
  if (WiFi.status() == WL_CONNECTED) {

    Serial.print("Wi-Fi: CONNECTED");
    Serial.print(" | IP: ");
    Serial.print(WiFi.localIP());

    Serial.print(" | RSSI: ");
    Serial.print(WiFi.RSSI());

    Serial.println(" dBm");

  } else {

    Serial.println("Wi-Fi: DISCONNECTED");
  }

  // Send vibration measurement to ESP32
  transmitVibration(vibrationRMS);

  // Print status report
  statusReport();

  delay(100);
}
