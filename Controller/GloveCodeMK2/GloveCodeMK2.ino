#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include <WiFi.h>
#include <esp_now.h>

//Pin assigment

const int flexPins[] = {A3, A2, A1, A0};
const int ledPin = D4;

const byte MPU = 0x68;

Adafruit_SSD1306 display(128, 64, &Wire, -1);

//Flex sensor bent and unbent values and calibration

int straight[] = {1420, 1470, 1180, 1900};
int bent[] = {2130, 2280, 1900, 2700};

int raw[4];
int bend[4];

const int flexThreshold = 65;
const int tiltThreshold = 18;

//ESPNOW bot address

uint8_t receiver[] = {
  0x00, 0x4B, 0x12, 0x9A, 0xC0, 0xFC
};

unsigned long lastHeartbeat = 0;

bool radioReady = false;

//Set up code

void setup() {

  Serial.begin(115200);

  pinMode(ledPin, OUTPUT);

  Wire.begin(D2, D3);

  // Wake MPU6050
  Wire.beginTransmission(MPU);
  Wire.write(0x6B);
  Wire.write(0);
  Wire.endTransmission();

  // OLED
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);

  // ESP-NOW
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW failed");
    return;
  }

  esp_now_peer_info_t peer = {};

  memcpy(peer.peer_addr, receiver, 6);
  peer.channel = 0;
  peer.encrypt = false;

  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("Failed to add tank");
    return;
  }

  radioReady = true;

  Serial.println("Glove ready");
}

// MPU reads

int16_t read16() {

  uint8_t high = Wire.read();
  uint8_t low = Wire.read();

  return (int16_t)((high << 8) | low);
}

void loop() {

  // Flex sensor main code

  for (int i = 0; i < 4; i++) {

    long total = 0;

    for (int j = 0; j < 10; j++) {
      total += analogRead(flexPins[i]);
    }

    raw[i] = total / 10;

    bend[i] = map(raw[i], straight[i], bent[i], 0, 100);
    bend[i] = constrain(bend[i], 0, 100);
  }


  // Mode selection for bot

  int mode = 0;
  int fingersBent = 0;

  for (int i = 0; i < 4; i++) {

    if (bend[i] > flexThreshold) {

      mode = i + 1;
      fingersBent++;
    }
  }

  // Only allow one finger at a time
  if (fingersBent != 1)
    mode = 0;

  digitalWrite(ledPin, mode == 1);


  //Read codes for MPU

  float roll = 0;
  float pitch = 0;

  char command = 'x';

  Wire.beginTransmission(MPU);
  Wire.write(0x3B);

  if (Wire.endTransmission(false) == 0 &&
      Wire.requestFrom(MPU, (uint8_t)6) == 6) {

    float x = read16() / 16384.0;
    float y = read16() / 16384.0;
    float z = read16() / 16384.0;

    roll = atan2(y, z) * 180.0 / PI;

    pitch = atan2(-x, sqrt(y*y + z*z)) * 180.0 / PI;


    // Switch for mode select - combinational logic

    switch (mode) {

      case 1: // A3 - DRIVING

        if (pitch > tiltThreshold)
          command = 'w';

        else if (pitch < -tiltThreshold)
          command = 's';

        else if (roll > tiltThreshold)
          command = 'd';

        else if (roll < -tiltThreshold)
          command = 'a';

        break;


      case 2: // A2 - TORCH

        if (roll > tiltThreshold)
          command = 'T';

        else if (roll < -tiltThreshold)
          command = 't';

        break;


      case 3: // A1 - CAMERA

        if (pitch > tiltThreshold)
          command = 'D';

        else if (pitch < -tiltThreshold)
          command = 'U';

        else if (roll > tiltThreshold)
          command = 'R';

        else if (roll < -tiltThreshold)
          command = 'L';

        break;


      case 4: // A0 - BUZZER

        command = 'b';

        break;


      default: // IDLE

        command = 'x';

        break;
    }
  }


  //Data transmission

  if (radioReady) {

    // Continuously send current command
    esp_now_send(receiver, (uint8_t *)&command, 1);

    // Heartbeat every 500ms
    if (millis() - lastHeartbeat >= 500) {

      lastHeartbeat = millis();

      char heartbeat = 'h';

      esp_now_send(receiver, (uint8_t *)&heartbeat, 1);
    }
  }

  // Screen display

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(0, 0);

  switch (command) {

    case 'w':
      display.println("FORWARD");
      break;

    case 's':
      display.println("BACKWARD");
      break;

    case 'a':
      display.println("LEFT");
      break;

    case 'd':
      display.println("RIGHT");
      break;

    case 'T':
      display.println("TORCH +");
      break;

    case 't':
      display.println("TORCH -");
      break;

    case 'L':
      display.println("PAN LEFT");
      break;

    case 'R':
      display.println("PAN RIGHT");
      break;

    case 'U':
      display.println("TILT UP");
      break;

    case 'D':
      display.println("TILT DOWN");
      break;

    case 'b':
      display.println("BUZZER");
      break;

    default:
      display.println("STOP");
      break;
  }


  // Mode selection for screen display

  display.setTextSize(1);
  display.setCursor(0, 28);

  switch (mode) {

    case 1:
      display.println("MODE: DRIVING");
      break;

    case 2:
      display.println("MODE: TORCH");
      break;

    case 3:
      display.println("MODE: CAMERA");
      break;

    case 4:
      display.println("MODE: BUZZER");
      break;

    default:
      display.println("MODE: IDLE");
      break;
  }


  // ============ OLED FLEX DEBUG ============

  /*
  display.setTextSize(1);

  for (int i = 0; i < 4; i++) {

    display.setCursor(0, 20 + i * 9);

    display.print("Flex ");
    display.print(i + 1);
    display.print(": ");
    display.print(bend[i]);
    display.print("%");
  }
  */


  // Display MPU value 

  display.setTextSize(1);
  display.setCursor(0, 56);

  display.print("R:");
  display.print(roll, 0);

  display.print(" P:");
  display.print(pitch, 0);

  display.display();


  // For debug flex sensor 

  for (int i = 0; i < 4; i++) {

    Serial.print("F");
    Serial.print(i + 1);
    Serial.print(": ");
    Serial.print(raw[i]);
    Serial.print(" (");
    Serial.print(bend[i]);
    Serial.print("%) | ");
  }


  // For debug MPU

  Serial.print("Mode: ");
  Serial.print(mode);

  Serial.print(" | Roll: ");
  Serial.print(roll, 1);

  Serial.print(" | Pitch: ");
  Serial.print(pitch, 1);

  Serial.print(" | Command: ");
  Serial.println(command);

  delay(100);
}