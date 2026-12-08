
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

/*
  MIDDLE ESP32 - ESP-NOW OLED Receiver

  Receives movement commands from
  MPU-6500 Master ESP32.

  OLED wiring:
  GND -> GND
  VDD -> 3V3
  SCK -> GPIO22
  SDA -> GPIO21

  Serial Monitor: 115200 baud
*/

// ========== OLED SETTINGS ==========

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  OLED_RESET
);

// ========== ESP-NOW SETTINGS ==========

const int ESPNOW_CHANNEL = 1;

// Must match the Master's message
struct Message {
  char movement;
};

QueueHandle_t commandQueue = nullptr;

char currentCommand = 'S';

unsigned long lastReceived = 0;
bool connectionActive = false;

// Communication timeout
const unsigned long TIMEOUT_MS = 500;

// ========== OLED GRAPHICS ==========

void showMovement(char command) {

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);

  switch (command) {

    case 'F':
      display.setCursor(22, 0);
      display.println("FORWARD");

      // Up arrow
      display.fillRect(
        54, 34, 20, 25, SSD1306_WHITE);

      display.fillTriangle(
        64, 18,
        39, 42,
        89, 42,
        SSD1306_WHITE
      );
      break;

    case 'B':
      display.setCursor(10, 0);
      display.println("BACKWARD");

      // Down arrow
      display.fillRect(
        54, 25, 20, 22, SSD1306_WHITE);

      display.fillTriangle(
        39, 42,
        89, 42,
        64, 62,
        SSD1306_WHITE
      );
      break;

    case 'L':
      display.setCursor(40, 0);
      display.println("LEFT");

      // Left arrow
      display.fillRect(
        42, 34, 61, 14, SSD1306_WHITE);

      display.fillTriangle(
        21, 41,
        51, 20,
        51, 62,
        SSD1306_WHITE
      );
      break;

    case 'R':
      display.setCursor(35, 0);
      display.println("RIGHT");

      // Right arrow
      display.fillRect(
        25, 34, 61, 14, SSD1306_WHITE);

      display.fillTriangle(
        107, 41,
        77, 20,
        77, 62,
        SSD1306_WHITE
      );
      break;

    case 'S':
    default:
      display.setTextSize(3);
      display.setCursor(28, 12);
      display.println("STOP");

      display.setTextSize(1);
      display.setCursor(25, 50);
      display.println("Motors Stopped");
      break;
  }

  display.display();
}

// ========== ESP-NOW CALLBACK ==========

void onDataReceived(
    const esp_now_recv_info_t *info,
    const uint8_t *data,
    int len) {

  if (len != sizeof(Message)) {
    return;
  }

  Message receivedMessage;

  memcpy(
    &receivedMessage,
    data,
    sizeof(receivedMessage)
  );

  char command = receivedMessage.movement;

  // Check valid movement commands
  if (command != 'F' &&
      command != 'B' &&
      command != 'L' &&
      command != 'R' &&
      command != 'S') {
    return;
  }

  // Store newest command
  xQueueOverwrite(commandQueue, &command);
}

// ========== SETUP ==========

void setup() {

  Serial.begin(115200);
  delay(1000);

  Serial.println("ESP32 OLED Receiver");

  // Start I2C
  Wire.begin(21, 22);
  Wire.setClock(100000);

  // Check OLED address
  byte oledAddress = 0;

  Wire.beginTransmission(0x3C);

  if (Wire.endTransmission() == 0) {
    oledAddress = 0x3C;
  }
  else {
    Wire.beginTransmission(0x3D);

    if (Wire.endTransmission() == 0) {
      oledAddress = 0x3D;
    }
  }

  if (oledAddress == 0) {
    Serial.println("OLED not detected!");
    while (true) delay(1000);
  }

  // Initialise OLED
  if (!display.begin(
        SSD1306_SWITCHCAPVCC,
        oledAddress)) {

    Serial.println("OLED failed!");
    while (true) delay(1000);
  }

  // Default to STOP
  showMovement('S');

  // Create command queue
  commandQueue = xQueueCreate(
    1, sizeof(char)
  );

  if (commandQueue == nullptr) {
    Serial.println("Queue failed!");
    while (true) delay(1000);
  }

  // ========== WIFI SETUP ==========

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_wifi_set_channel(
        ESPNOW_CHANNEL,
        WIFI_SECOND_CHAN_NONE) != ESP_OK) {

    Serial.println("Channel error!");
    while (true) delay(1000);
  }

  Serial.print("Receiver MAC: ");
  Serial.println(WiFi.macAddress());

  // ========== ESP-NOW SETUP ==========

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW failed!");
    while (true) delay(1000);
  }

  if (esp_now_register_recv_cb(
        onDataReceived) != ESP_OK) {

    Serial.println("Callback failed!");
    while (true) delay(1000);
  }

  Serial.println("OLED + ESP-NOW Ready!");
  Serial.println("Waiting for commands...");
}

// ========== MAIN LOOP ==========

void loop() {

  char receivedCommand;

  // Check for a wireless command
  if (xQueueReceive(
        commandQueue,
        &receivedCommand,
        0) == pdTRUE) {

    lastReceived = millis();
    connectionActive = true;

    // Update screen if command changed
    if (receivedCommand != currentCommand) {

      currentCommand = receivedCommand;

      Serial.print("Movement received: ");
      Serial.println(currentCommand);

      showMovement(currentCommand);
    }
  }

  // Handle wireless connection loss
  if (connectionActive &&
      millis() - lastReceived > TIMEOUT_MS) {

    connectionActive = false;

    currentCommand = 'S';

    showMovement('S');

    Serial.println(
      "Connection lost - STOP");
  }

  delay(5);
}

