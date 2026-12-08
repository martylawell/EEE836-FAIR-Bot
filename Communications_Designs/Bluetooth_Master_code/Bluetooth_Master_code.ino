
#include <SoftwareSerial.h>

/*
  Arduino UNO #1 - MASTER
  Laptop to Bluetooth communication

  HC-05 TX -> Arduino D10
  HC-05 RX -> Arduino D11 (voltage divider)
*/

// RX = 10, TX = 11
SoftwareSerial Bluetooth(10, 11);

void setup() {
  // Communication with laptop
  Serial.begin(9600);

  // Communication with HC-05
  Bluetooth.begin(9600);

  Serial.println("MASTER BLUETOOTH READY!");
  Serial.println("Enter F, B, L, R or S");
}

void loop() {

  // Laptop -> Bluetooth Master
  if (Serial.available() > 0) {
    char command = Serial.read();

    Bluetooth.write(command);
  }

  // Bluetooth Slave -> Laptop
  if (Bluetooth.available() > 0) {
    char received = Bluetooth.read();

    Serial.write(received);
  }
}
