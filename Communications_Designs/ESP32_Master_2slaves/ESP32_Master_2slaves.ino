
#include <Wire.h>
#include <math.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

/*
  ESP32 MASTER - MPU-6500 Tilt Controller

  Sends movement commands to TWO ESP32 receivers.

  MPU-6500 Connections:
  SDA -> GPIO21
  SCL -> GPIO22
  VCC -> 3.3V
  GND -> GND

  ESP-NOW Channel: 1
  Serial Monitor: 115200 baud

  F = Forward
  B = Backward
  L = Left
  R = Right
  S = Stop
*/

// ========== RECEIVER MAC ADDRESSES ==========

// Right receiver
uint8_t rightReceiver[] = {
  0x20, 0x50, 0x0D, 0xD0, 0xBE, 0xA0
};

// Middle receiver
uint8_t middleReceiver[] = {
  0x20, 0x50, 0x0D, 0xCE, 0x04, 0x98
};

const int ESPNOW_CHANNEL = 1;

// ========== MPU-6500 SETTINGS ==========

const int SDA_PIN = 21;
const int SCL_PIN = 22;

const byte MPU_ADDR = 0x68;

// Movement threshold
const float TILT_LIMIT = 15.0;

// Send command every 150 ms
const int SEND_INTERVAL = 150;

// ========== MESSAGE STRUCTURE ==========

// Must match both receiver programs
struct Message {
  char movement;
};

Message message;

bool sensorReady = false;
bool radioReady = false;

bool rightReady = false;
bool middleReady = false;

unsigned long lastPrint = 0;
char lastPrintedCommand = '?';

// ========== MPU-6500 FUNCTIONS ==========

// Write to MPU register
bool writeRegister(byte reg, byte value) {

  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(value);

  return Wire.endTransmission() == 0;
}

// Combine two bytes into a 16-bit value
int16_t read16() {

  uint16_t high = (uint8_t)Wire.read();
  uint16_t low = (uint8_t)Wire.read();

  return (int16_t)((high << 8) | low);
}

// ========== ESP-NOW PEER FUNCTION ==========

// Register one ESP32 receiver
bool addReceiver(
    const uint8_t *address,
    const char *receiverName) {

  esp_now_peer_info_t peerInfo = {};

  memcpy(
    peerInfo.peer_addr,
    address,
    6
  );

  peerInfo.channel = ESPNOW_CHANNEL;
  peerInfo.ifidx = WIFI_IF_STA;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) == ESP_OK) {

    Serial.print(receiverName);
    Serial.println(" registered!");

    return true;
  }

  Serial.print("Failed to register ");
  Serial.println(receiverName);

  return false;
}

// ========== SETUP ==========

void setup() {

  Serial.begin(115200);
  delay(1000);

  Serial.println("============================");
  Serial.println("MPU-6500 DUAL ESP32 MASTER");
  Serial.println("============================");

  // ========== MPU-6500 SETUP ==========

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);

  // Check WHO_AM_I register
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x75);

  if (Wire.endTransmission(false) == 0 &&
      Wire.requestFrom(
        MPU_ADDR,
        (uint8_t)1) == 1) {

    byte id = Wire.read();

    if (id == 0x70) {
      sensorReady = true;
    }
  }

  // Configure MPU-6500
  if (sensorReady) {

    // Wake up sensor
    sensorReady &= writeRegister(0x6B, 0x01);

    // Accelerometer +/- 2g
    sensorReady &= writeRegister(0x1C, 0x00);

    // Gyroscope +/- 250 deg/s
    sensorReady &= writeRegister(0x1B, 0x00);
  }

  Serial.println(
    sensorReady
      ? "MPU-6500 Ready!"
      : "MPU-6500 ERROR!"
  );

  // ========== ESP-NOW SETUP ==========

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  // Set Wi-Fi channel to 1
  if (esp_wifi_set_channel(
        ESPNOW_CHANNEL,
        WIFI_SECOND_CHAN_NONE) != ESP_OK) {

    Serial.println("Channel setup failed!");
    return;
  }

  Serial.print("Master MAC: ");
  Serial.println(WiFi.macAddress());

  // Initialise ESP-NOW
  if (esp_now_init() != ESP_OK) {

    Serial.println("ESP-NOW init failed!");
    return;
  }

  // ========== REGISTER BOTH RECEIVERS ==========

  rightReady = addReceiver(
    rightReceiver,
    "RIGHT receiver"
  );

  middleReady = addReceiver(
    middleReceiver,
    "MIDDLE receiver"
  );

  radioReady = rightReady || middleReady;

  if (!radioReady) {

    Serial.println("No receivers registered!");
    return;
  }

  Serial.println("----------------------------");
  Serial.println("ESP-NOW Ready!");
  Serial.println("Tilt sensor to send commands.");
  Serial.println("----------------------------");
}

// ========== MAIN LOOP ==========

void loop() {

  if (!radioReady) {
    delay(1000);
    return;
  }

  // Default to STOP for safety
  char command = 'S';

  bool readingValid = false;

  float ax = 0, ay = 0, az = 0;
  float gx = 0, gy = 0, gz = 0;

  float roll = 0, pitch = 0;

  // ========== READ MPU-6500 ==========

  if (sensorReady) {

    Wire.beginTransmission(MPU_ADDR);
    Wire.write(0x3B);

    if (Wire.endTransmission(false) == 0 &&
        Wire.requestFrom(
          MPU_ADDR,
          (uint8_t)14) == 14) {

      int16_t rawAX = read16();
      int16_t rawAY = read16();
      int16_t rawAZ = read16();

      int16_t rawTemp = read16();
      (void)rawTemp;

      int16_t rawGX = read16();
      int16_t rawGY = read16();
      int16_t rawGZ = read16();

      // Convert acceleration into g
      ax = rawAX / 16384.0;
      ay = rawAY / 16384.0;
      az = rawAZ / 16384.0;

      // Convert gyro into degrees/second
      gx = rawGX / 131.0;
      gy = rawGY / 131.0;
      gz = rawGZ / 131.0;

      // Calculate roll
      roll = atan2(ay, az) * 180.0 / PI;

      // Calculate pitch
      pitch = atan2(
        -ax,
        sqrt(ay * ay + az * az)
      ) * 180.0 / PI;

      // Check acceleration magnitude
      float magnitude = sqrt(
        ax * ax +
        ay * ay +
        az * az
      );

      readingValid =
        isfinite(magnitude) &&
        magnitude > 0.7 &&
        magnitude < 1.3;
    }
  }

  // ========== MOVEMENT DECISION ==========

  if (readingValid) {

    if (pitch > TILT_LIMIT) {
      command = 'F';
    }
    else if (pitch < -TILT_LIMIT) {
      command = 'B';
    }
    else if (roll > TILT_LIMIT) {
      command = 'R';
    }
    else if (roll < -TILT_LIMIT) {
      command = 'L';
    }
  }

  // ========== PREPARE MESSAGE ==========

  message.movement = command;

  // ========== SEND TO RIGHT RECEIVER ==========

  esp_err_t rightResult = ESP_FAIL;

  if (rightReady) {

    rightResult = esp_now_send(
      rightReceiver,
      (uint8_t *)&message,
      sizeof(message)
    );
  }

  // ========== SEND TO MIDDLE RECEIVER ==========

  esp_err_t middleResult = ESP_FAIL;

  if (middleReady) {

    middleResult = esp_now_send(
      middleReceiver,
      (uint8_t *)&message,
      sizeof(message)
    );
  }

  // ========== SERIAL MONITOR ==========

  if (command != lastPrintedCommand ||
      millis() - lastPrint >= 750) {

    Serial.println("----------------------------");

    Serial.print("Roll: ");
    Serial.print(roll, 1);

    Serial.print(" | Pitch: ");
    Serial.println(pitch, 1);

    Serial.print("Movement: ");
    Serial.println(command);

    Serial.print("RIGHT receiver: ");

    Serial.println(
      rightResult == ESP_OK
        ? "Queued"
        : "Send Error"
    );

    Serial.print("MIDDLE receiver: ");

    Serial.println(
      middleResult == ESP_OK
        ? "Queued"
        : "Send Error"
    );

    if (!readingValid) {

      Serial.println(
        "Sensor invalid - STOP requested"
      );
    }

    lastPrint = millis();
    lastPrintedCommand = command;
  }

  delay(SEND_INTERVAL);
}

