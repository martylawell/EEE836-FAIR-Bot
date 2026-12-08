
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

/*
  ESP32 RECEIVER - MPU-6500 LED CONTROL

  Receives F, B, L, R, S commands
  from the master ESP32 using ESP-NOW.

  F = Blue LED
  B = Green LED
  L = Red LED
  R = Yellow LED
  S = All LEDs OFF

  Serial Monitor: 115200 baud
*/

// ========== LED PINS ==========

const int LED_FORWARD = 25;  // Blue
const int LED_BACK    = 26;  // Green
const int LED_LEFT    = 27;  // Red
const int LED_RIGHT   = 33;  // Yellow

// ========== ESP-NOW SETTINGS ==========

const int ESPNOW_CHANNEL = 1;

// Must match the sender's message
struct Message {
  char movement;
};

// Latest received command
QueueHandle_t commandQueue;

char currentCommand = 'S';

// Connection timeout (500ms)
const unsigned long TIMEOUT_MS = 500;

unsigned long lastReceived = 0;
bool connectionActive = false;

// ========== TURN OFF ALL LEDS ==========

void allLEDsOff() {

  digitalWrite(LED_FORWARD, LOW);
  digitalWrite(LED_BACK, LOW);
  digitalWrite(LED_LEFT, LOW);
  digitalWrite(LED_RIGHT, LOW);
}

// ========== CONTROL LEDS ==========

void displayMovement(char command) {

  // First switch all LEDs off
  allLEDsOff();

  switch (command) {

    case 'F':
      digitalWrite(LED_FORWARD, HIGH);
      break;

    case 'B':
      digitalWrite(LED_BACK, HIGH);
      break;

    case 'L':
      digitalWrite(LED_LEFT, HIGH);
      break;

    case 'R':
      digitalWrite(LED_RIGHT, HIGH);
      break;

    case 'S':
      // All LEDs remain OFF
      break;
  }

  currentCommand = command;
}

// ========== ESP-NOW RECEIVE CALLBACK ==========

void onDataReceived(
    const esp_now_recv_info_t *info,
    const uint8_t *data,
    int len) {

  // Verify message size
  if (len != sizeof(Message)) {
    return;
  }

  Message receivedMessage;

  memcpy(&receivedMessage,
         data,
         sizeof(receivedMessage));

  char command = receivedMessage.movement;

  // Accept valid movement commands only
  if (command != 'F' &&
      command != 'B' &&
      command != 'L' &&
      command != 'R' &&
      command != 'S') {
    return;
  }

  // Store latest command for main loop
  xQueueOverwrite(commandQueue, &command);
}

// ========== SETUP ==========

void setup() {

  Serial.begin(115200);
  delay(1000);

  Serial.println("ESP32 LED Receiver");

  // Configure LEDs as outputs
  pinMode(LED_FORWARD, OUTPUT);
  pinMode(LED_BACK, OUTPUT);
  pinMode(LED_LEFT, OUTPUT);
  pinMode(LED_RIGHT, OUTPUT);

  // Start with all LEDs OFF
  allLEDsOff();

  // Create queue for incoming commands
  commandQueue = xQueueCreate(1, sizeof(char));

  if (commandQueue == NULL) {
    Serial.println("Queue creation failed!");
    while (true) {
      delay(1000);
    }
  }

  // ========== WIFI SETUP ==========

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_wifi_set_channel(
        ESPNOW_CHANNEL,
        WIFI_SECOND_CHAN_NONE) != ESP_OK) {

    Serial.println("WiFi channel error!");
    while (true) {
      delay(1000);
    }
  }

  Serial.print("Receiver MAC: ");
  Serial.println(WiFi.macAddress());

  // ========== ESP-NOW SETUP ==========

  if (esp_now_init() != ESP_OK) {

    Serial.println("ESP-NOW initialisation failed!");
    while (true) {
      delay(1000);
    }
  }

  if (esp_now_register_recv_cb(
        onDataReceived) != ESP_OK) {

    Serial.println("Receive callback failed!");
    while (true) {
      delay(1000);
    }
  }

  Serial.println("ESP-NOW Ready!");
  Serial.println("Waiting for MPU-6500 commands...");
}

// ========== MAIN LOOP ==========

void loop() {

  char receivedCommand;

  // Check for a received command
  if (xQueueReceive(
        commandQueue,
        &receivedCommand,
        0) == pdTRUE) {

    // Refresh communication timer
    lastReceived = millis();
    connectionActive = true;

    // Change LEDs if command changed
    if (receivedCommand != currentCommand) {

      displayMovement(receivedCommand);

      Serial.print("Movement received: ");
      Serial.println(receivedCommand);
    }
  }

  // Stop indication if communication is lost
  if (connectionActive &&
      millis() - lastReceived > TIMEOUT_MS) {

    connectionActive = false;
    displayMovement('S');

    Serial.println(
      "Connection lost - All LEDs OFF");
  }

  delay(5);
}


