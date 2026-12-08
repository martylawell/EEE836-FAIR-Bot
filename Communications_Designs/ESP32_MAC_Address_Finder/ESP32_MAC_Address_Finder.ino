
#include <WiFi.h>

/*
  ESP32 MAC Address Identification

  Works with ESP32 development boards.

  Serial Monitor: 115200 baud
*/

void setup() {
  Serial.begin(115200);
  delay(1500);

  // Set ESP32 to Wi-Fi Station mode
  WiFi.mode(WIFI_STA);

  // Disconnect from any Wi-Fi network
  WiFi.disconnect();

  Serial.println("======================");
  Serial.println("ESP32 MAC ADDRESS TEST");
  Serial.println("======================");
}

void loop() {

  Serial.print("ESP32 MAC Address: ");
  Serial.println(WiFi.macAddress());

  Serial.println("----------------------");

  delay(3000);
}

