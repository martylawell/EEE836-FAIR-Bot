#include <WiFi.h>
#include <esp_now.h>
#include <ESP32Servo.h>

// Pin assigment

//heartbeat - test
const int LINK_LED = LED_BUILTIN;

//Motor pins
const int AIN1 = D27;
const int AIN2 = D26;
const int BIN1 = D18;
const int BIN2 = D19;

//motor set high
const int PWMA = D25;
const int PWMB = D21;
const int STBY = D13;

//torch pins
const int LED1 = D16;
const int LED2 = D17;

//Buzzer
const int BUZZER = D14;

// Ultrasonic sensor
const int TRIG = D32;
const int ECHO = D33;

// Camera servos
const int S1_PAN_PIN = D22;
const int S2_TILT_PIN = D23;

//Temp sensor 
const int Temp_Sig = D4;

//Gase sensor
const int Gas_AO = D34;

// Variable definitions

volatile char command = 'x';
volatile bool newCommand = false;

int brightness = 0;
const int fadeAmount = 7;

volatile unsigned long lastHeartbeat = 0;
unsigned long lastBlink = 0;

bool linkLedState = false;

// Ultrasonic definition

float distance = -1;
unsigned long duration;
unsigned long previousMeasure = 0;

const int measureInterval = 70;
const float stopDistance = 20.0;

// servo definitions

Servo panServo;
Servo tiltServo;

int panAngle = 90;
int tiltAngle = 90;

const int MIN_ANGLE = 45;
const int MAX_ANGLE = 135;

char direction = 'S';

unsigned long lastStep = 0;
const int STEP_TIME = 100;

// Reciever code for ESP-NOW

void received(
  const esp_now_recv_info_t *info,
  const uint8_t *data,
  int len
) {
  if (len != 1) {
    return;
  }

  Serial.print("Received: ");
  Serial.println((char)data[0]);

  if (data[0] == 'h') {
    lastHeartbeat = millis();
  }
  else {
    command = data[0];
    newCommand = true;
  }
}

// Set up code

void setup() {

  Serial.begin(115200);
  delay(1000);

  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);

  pinMode(TORCH, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(LINK_LED, OUTPUT);

  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);

  digitalWrite(TRIG, LOW);

  stopMotors();

  analogWrite(TORCH, brightness);
  digitalWrite(BUZZER, LOW);
  digitalWrite(LINK_LED, HIGH);

  // Initialise servos
  panServo.setPeriodHertz(50);
  tiltServo.setPeriodHertz(50);

  panServo.attach(PAN_PIN, 1000, 2000);
  panServo.write(panAngle);

  delay(500);

  tiltServo.attach(TILT_PIN, 1000, 2000);
  tiltServo.write(tiltAngle);

  delay(500);

  // ESP-NOW
  WiFi.mode(WIFI_STA);

  Serial.print("MAC: ");
  Serial.println(WiFi.macAddress());

  Serial.print("Channel: ");
  Serial.println(WiFi.channel());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW failed");
    return;
  }

  if (esp_now_register_recv_cb(received) != ESP_OK) {
    Serial.println("Callback failed");
    return;
  }

  Serial.println("Tank ready");
}

// Main repeating loop

void loop() {

  measureDistance();

  // Local Serial Monitor control
  if (Serial.available()) {

    char input = Serial.read();

    if (input == 'w' || input == 's' ||
        input == 'a' || input == 'd' ||
        input == 'x' || input == 't' ||
        input == 'T' || input == 'b' ||
        input == 'L' || input == 'R' ||
        input == 'U' || input == 'D' ||
        input == 'S' || input == 'C') {

      command = input;
      newCommand = true;

      Serial.print("Local command: ");
      Serial.println(input);
    }
  }

  // Heartbeat LED (active LOW)
  unsigned long heartbeat = lastHeartbeat;

  if (heartbeat != 0 &&
      millis() - heartbeat < 1500) {

    if (millis() - lastBlink >= 250) {

      lastBlink = millis();
      linkLedState = !linkLedState;

      digitalWrite(LINK_LED, !linkLedState);
    }
  }
  else {
    digitalWrite(LINK_LED, HIGH);
    linkLedState = false;
  }

  // Process incoming commands
  if (newCommand) {

    newCommand = false;

    switch (command) {

      case 'w':
        direction = 'S';
        Serial.println("Forward");
        safeForward();
        break;

      case 's':
        direction = 'S';
        Serial.println("Backward");
        backward();
        delay(200);
        stopMotors();
        break;

      case 'a':
        direction = 'S';
        Serial.println("Turn Left");
        turnLeft();
        delay(200);
        stopMotors();
        break;

      case 'd':
        direction = 'S';
        Serial.println("Turn Right");
        turnRight();
        delay(200);
        stopMotors();
        break;

      case 'x':
        Serial.println("Stop");
        direction = 'S';
        stopMotors();
        break;

      case 'T':
        stopMotors();

        brightness = brightness + fadeAmount;
        brightness = constrain(brightness, 0, 255);

        analogWrite(TORCH, brightness);

        Serial.print("Brightness: ");
        Serial.println(brightness);
        break;

      case 't':
        stopMotors();

        brightness = brightness - fadeAmount;
        brightness = constrain(brightness, 0, 255);

        analogWrite(TORCH, brightness);

        Serial.print("Brightness: ");
        Serial.println(brightness);
        break;

      case 'b':
        Serial.println("Jingle!");
        playJingle();
        break;

      // Camera control
      case 'L':
      case 'R':
      case 'U':
      case 'D':
      case 'S':
      case 'C':
        stopMotors();
        direction = command;
        break;
    }
  }

  updateServos();

  delay(1);
}

// ultrasonic sensor function

void measureDistance() {

  unsigned long currentTime = millis();

  if (currentTime - previousMeasure >= measureInterval) {

    previousMeasure = currentTime;

    digitalWrite(TRIG, LOW);
    delayMicroseconds(2);

    digitalWrite(TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG, LOW);

    duration = pulseIn(ECHO, HIGH, 25000);

    if (duration > 0) {

      distance = duration * 0.0343 / 2.0;

      Serial.print("Distance: ");
      Serial.print(distance);
      Serial.println(" cm");
    }
    else {

      distance = -1;
      Serial.println("No echo detected");
    }
  }
}

bool obstacleDetected() {

  return (distance >= 0 && distance <= stopDistance);
}

// Ultrasonic function for safeforward movement

void safeForward() {

  measureDistance();

  if (obstacleDetected()) {
    stopMotors();
    Serial.println("Forward blocked!");
    return;
  }

  forward();

  unsigned long startTime = millis();

  while (millis() - startTime < 200) {

    measureDistance();

    if (obstacleDetected()) {
      stopMotors();
      Serial.println("Emergency stop!");
      break;
    }

    if (newCommand && command == 'x') {
      break;
    }

    delay(1);
  }

  stopMotors();
}

// Servo function for camera control

void updateServos() {

  if (direction == 'S') {
    return;
  }

  if (millis() - lastStep < STEP_TIME) {
    return;
  }

  lastStep = millis();

  switch (direction) {

    case 'L':
      panAngle--;
      break;

    case 'R':
      panAngle++;
      break;

    case 'U':
      tiltAngle--;
      break;

    case 'D':
      tiltAngle++;
      break;

    case 'C':
      // Centre one servo at a time
      if (panAngle != 90) {
        panAngle += (panAngle < 90) ? 1 : -1;
      }
      else if (tiltAngle != 90) {
        tiltAngle += (tiltAngle < 90) ? 1 : -1;
      }
      else {
        direction = 'S';
      }
      break;
  }

  panAngle = constrain(panAngle, MIN_ANGLE, MAX_ANGLE);
  tiltAngle = constrain(tiltAngle, MIN_ANGLE, MAX_ANGLE);

  panServo.write(panAngle);
  tiltServo.write(tiltAngle);

  // Stop at angle limits
  if ((direction == 'L' && panAngle == MIN_ANGLE) ||
      (direction == 'R' && panAngle == MAX_ANGLE) ||
      (direction == 'U' && tiltAngle == MIN_ANGLE) ||
      (direction == 'D' && tiltAngle == MAX_ANGLE)) {

    direction = 'S';
  }
}

// Movement function codes

void forward() {

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, HIGH);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, HIGH);
}

void backward() {

  digitalWrite(AIN1, HIGH);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, HIGH);
  digitalWrite(BIN2, LOW);
}

void turnLeft() {

  digitalWrite(AIN1, HIGH);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, HIGH);
}

void turnRight() {

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, HIGH);

  digitalWrite(BIN1, HIGH);
  digitalWrite(BIN2, LOW);
}

void stopMotors() {

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, LOW);
}

// Buzzer code

void playJingle() {

  tone(BUZZER, 523);
  delay(120);
  noTone(BUZZER);
  delay(40);

  tone(BUZZER, 659);
  delay(120);
  noTone(BUZZER);
  delay(40);

  tone(BUZZER, 784);
  delay(120);
  noTone(BUZZER);
  delay(40);

  tone(BUZZER, 1047);
  delay(220);
  noTone(BUZZER);
}