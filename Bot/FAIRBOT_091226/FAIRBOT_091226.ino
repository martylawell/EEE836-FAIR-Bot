#include <WiFi.h>
#include <esp_now.h>
#include <ESP32Servo.h>
#include <DHT.h>     //  library for the DHT11 sensor
#include <math.h>    //  for isnan() — checks the DHT11 gave a real number
#include <esp_task_wdt.h>
#include <esp_system.h>

// Pin assigment


//heartbeat - test
const int LINK_LED = 2;

//Motor pins
const int AIN1 = 27;
const int AIN2 = 26;
const int BIN1 = 18;
const int BIN2 = 19;

//motor set high
const int PWMA = 25;
const int PWMB = 21;
const int STBY = 13;

//torch pins — LED1 and LED2 are BOTH the torch
const int LED1 = 16;
const int LED2 = 17;

//Buzzer
const int BUZZER = 14;

// Dedicated PWM channels
const int TORCH_CH1 = 14;
const int TORCH_CH2 = 15;
const int BUZZER_CH = 12;
bool torch1Ready = false;
bool torch2Ready = false;
bool buzzerReady = false;

// Ultrasonic sensor
const int TRIG = 32;
const int ECHO = 33;

// Camera servos
const int S1_PAN_PIN = 22;
const int S2_TILT_PIN = 23;

//Temp sensor
const int Temp_Sig = 4;      // DHT11 data (used by the gas/temp code below)

//Gase sensor
const int Gas_AO = 34;


// Variable definitions

volatile char command = 'x';
volatile bool newCommand = false;

// ESP-NOW command protection
portMUX_TYPE commandMux = portMUX_INITIALIZER_UNLOCKED;

// Watchdog timer
const unsigned long WATCHDOG_TIMEOUT = 2000;

// Continuous motor control
char motorDirection = 'x';
volatile unsigned long lastMotorCommand = 0;
const unsigned long MOTOR_TIMEOUT = 500;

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
const int STEP_TIME = 30;



// GAS + TEMPERATURE SENSORS

DHT dht(Temp_Sig, DHT11);

// Warning levels
const int Caution = 20;            // increase above baseline where we show caution
const int Warning = 40;            // increase above baseline where we show a warning
const float TempCaution = 35;      // temperature chosen for caution
const float TempWarning = 43;      // temperature chosen for a warning

enum GasStage { GAS_WARMING_UP, GAS_CALIBRATING, GAS_READY };
GasStage gasStage = GAS_WARMING_UP;

const unsigned long MQ_WARMUP_MS = 60000;  // 60 s warm-up
const int CAL_SAMPLES = 50;                 // 50 readings for the baseline
const unsigned long CAL_GAP_MS = 100;       // 100 ms apart
const int AVG_SAMPLES = 10;                 // average 10 readings
const unsigned long AVG_GAP_MS = 20;        // 20 ms apart

int baseline = 0;              // normal-air reading, found during calibration
int currentValue = 0;          // latest averaged reading (0-4095)
int correctedValue = 0;        // how far above the baseline
bool gasHasReading = false;    // false until the first proper reading exists

long gasSum = 0;               // running total while collecting readings
int gasCount = 0;              // how many readings collected so far
unsigned long lastGasSample = 0;

float temperature = NAN;
float humidity = NAN;
unsigned long lastDhtRead = 0;
const unsigned long DHT_INTERVAL_MS = 2000;   // the DHT11 can't be read faster than this



// Reciever code for ESP-NOW

void received(
  const esp_now_recv_info_t *info,
  const uint8_t *data,
  int len
) {
  if (len != 1) {
    return;
  }

  portENTER_CRITICAL(&commandMux);

  if (data[0] == 'h') {
    lastHeartbeat = millis();
  }
  else {

    // Refresh motor timeout when a driving command arrives
    if (data[0] == 'w' || data[0] == 's' ||
        data[0] == 'a' || data[0] == 'd') {
      lastMotorCommand = millis();
    }

    command = data[0];
    newCommand = true;
  }

  portEXIT_CRITICAL(&commandMux);
}

// Set up code

void setup() {

  // Keep motor driver disabled during startup
  pinMode(STBY, OUTPUT);
  digitalWrite(STBY, LOW);

  Serial.setTxBufferSize(1024);
  Serial.begin(115200);
  delay(1000);

  Serial.print("Reset reason: ");
  Serial.println((int)esp_reset_reason());

  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);
  pinMode(PWMA, OUTPUT);
  pinMode(PWMB, OUTPUT);

  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(LINK_LED, OUTPUT);

  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);

  digitalWrite(TRIG, LOW);

  stopMotors();


  digitalWrite(PWMA, HIGH);
  digitalWrite(PWMB, HIGH);

  digitalWrite(BUZZER, LOW);
  digitalWrite(LINK_LED, LOW);

  //  (from gas/temp code)
  analogReadResolution(12);
  dht.begin();
  Serial.println("MQ2 warming up for 60 s (robot can still be driven)");

  // Initialise servos before torch and buzzer PWM
  ESP32PWM::allocateTimer(0);
  panServo.setPeriodHertz(50);
  tiltServo.setPeriodHertz(50);

  panServo.attach(S1_PAN_PIN, 1000, 2000);
  panServo.write(panAngle);

  delay(500);

  tiltServo.attach(S2_TILT_PIN, 1000, 2000);
  tiltServo.write(tiltAngle);

  delay(500);

  // Initialise torch and buzzer on separate PWM channels
  torch1Ready = ledcAttachChannel(LED1, 1000, 8, TORCH_CH1);
  torch2Ready = ledcAttachChannel(LED2, 1000, 8, TORCH_CH2);
  buzzerReady = ledcAttachChannel(BUZZER, 523, 10, BUZZER_CH);

  if (torch1Ready) ledcWrite(LED1, brightness);
  if (torch2Ready) ledcWrite(LED2, brightness);
  if (buzzerReady) ledcWrite(BUZZER, 0);

  // Initialise watchdog timer
  esp_task_wdt_config_t wdtConfig = {};
  wdtConfig.timeout_ms = WATCHDOG_TIMEOUT;
  wdtConfig.idle_core_mask = 0x03;
  wdtConfig.trigger_panic = true;

  esp_err_t wdtResult = esp_task_wdt_init(&wdtConfig);

  // Reconfigure if the watchdog is already initialised
  if (wdtResult == ESP_ERR_INVALID_STATE) {
    wdtResult = esp_task_wdt_reconfigure(&wdtConfig);
  }

  // Register the main Arduino task
  if (wdtResult == ESP_OK) {
    if (esp_task_wdt_status(NULL) != ESP_OK) {
      wdtResult = esp_task_wdt_add(NULL);
    }
  }

  // Do not allow driving if watchdog setup fails
  if (wdtResult != ESP_OK) {
    stopMotors();
    Serial.println("Watchdog setup failed!");
    while (true) {
      delay(1000);
    }
  }

  esp_task_wdt_reset();
  Serial.println("Watchdog enabled - 2000 ms");

  // ESP-NOW
  // (No WiFi.begin() — the robot stays OFF the Wi-Fi network on purpose,
  //  so the glove's ESP-NOW channel never changes.)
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

  // NEW: two quick jobs. Each one checks its own timer and returns
  // straight away if it isn't time yet — neither of them ever waits.
  updateGasSensor();
  updateTemperatureSensor();   // also prints the readings line every 2 s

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

      portENTER_CRITICAL(&commandMux);

      // Refresh motor timeout for manual control
      if (input == 'w' || input == 's' ||
          input == 'a' || input == 'd') {
        lastMotorCommand = millis();
      }

      command = input;
      newCommand = true;

      portEXIT_CRITICAL(&commandMux);

      Serial.print("Local command: ");
      Serial.println(input);
    }
  }

  // Safely copy shared ESP-NOW variables
  portENTER_CRITICAL(&commandMux);

  unsigned long heartbeat = lastHeartbeat;
  unsigned long motorTime = lastMotorCommand;
  char activeCommand = command;
  bool pendingCommand = newCommand;

  newCommand = false;

  portEXIT_CRITICAL(&commandMux);

  // Heartbeat LED (connection)

  if (heartbeat != 0 &&
      millis() - heartbeat < 1500) {

    if (millis() - lastBlink >= 250) {

      lastBlink = millis();
      linkLedState = !linkLedState;

      digitalWrite(LINK_LED, linkLedState ? HIGH : LOW);
    }
  }
  else {
    digitalWrite(LINK_LED, LOW);
    linkLedState = false;
  }

  // Process incoming commands
  if (pendingCommand) {

    switch (activeCommand) {

      case 'w':
        direction = 'S';
        driveMotors('w', motorTime);
        break;

      case 's':
        direction = 'S';
        driveMotors('s', motorTime);
        break;

      case 'a':
        direction = 'S';
        driveMotors('a', motorTime);
        break;

      case 'd':
        direction = 'S';
        driveMotors('d', motorTime);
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

        if (torch1Ready) ledcWrite(LED1, brightness);
        if (torch2Ready) ledcWrite(LED2, brightness);

        Serial.print("Brightness: ");
        Serial.println(brightness);
        break;

      case 't':
        stopMotors();

        brightness = brightness - fadeAmount;
        brightness = constrain(brightness, 0, 255);

        if (torch1Ready) ledcWrite(LED1, brightness);
        if (torch2Ready) ledcWrite(LED2, brightness);

        Serial.print("Brightness: ");
        Serial.println(brightness);
        break;

      case 'b':
        stopMotors();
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
        direction = activeCommand;
        break;
    }
  }

  updateMotors(motorTime);
  updateServos();

  // Feed watchdog only after the main loop completes
  esp_task_wdt_reset();

  delay(1);
}


// GAS SENSOR

void updateGasSensor() {
  unsigned long now = millis();

  // Stage 1: warming up. Nothing to do until 60 s after switch-on.
  if (gasStage == GAS_WARMING_UP) {
    if (now >= MQ_WARMUP_MS) {
      gasStage = GAS_CALIBRATING;
      gasSum = 0;
      gasCount = 0;
      Serial.println("MQ2 warm-up done, calibrating baseline...");
    }
    return;
  }

  // Is it time for the next reading yet? (100 ms apart while calibrating,

  unsigned long gap = (gasStage == GAS_CALIBRATING) ? CAL_GAP_MS : AVG_GAP_MS;
  if (now - lastGasSample < gap) {
    return;   // not yet — carry on with everything else
  }
  lastGasSample = now;

  // Take ONE reading and add it to the running total
  gasSum += analogRead(Gas_AO);
  gasCount++;

  // got all 50 calibration readings? Average them = baseline.
  if (gasStage == GAS_CALIBRATING && gasCount >= CAL_SAMPLES) {
    baseline = gasSum / CAL_SAMPLES;
    gasSum = 0;
    gasCount = 0;
    gasStage = GAS_READY;
    Serial.print("MQ2 baseline: ");
    Serial.println(baseline);
  }

  //got 10 readings? Average them = the current gas value.
  else if (gasStage == GAS_READY && gasCount >= AVG_SAMPLES) {
    currentValue = gasSum / AVG_SAMPLES;
    correctedValue = currentValue - baseline;    // increase above normal air
    if (correctedValue < 0) correctedValue = 0;  // never show a negative increase
    gasHasReading = true;
    gasSum = 0;
    gasCount = 0;
  }
}



// TEMPERATURE + HUMIDITY (DHT11), every 2 seconds

void updateTemperatureSensor() {
  if (millis() - lastDhtRead < DHT_INTERVAL_MS) {
    return;   // not time yet
  }
  lastDhtRead = millis();

  // Each read takes a few milliseconds. Every 2 s that's fine.
  temperature = dht.readTemperature();   // Celsius (NAN if it failed)
  humidity = dht.readHumidity();         // percent (NAN if it failed)

  printSensorReadings();
}



// FROM GAS/TEMP CODE — WARNING STATUS (same rules, moved into a function)

const char* getSensorStatus() {
  bool tempOk = !isnan(temperature);

  if ((gasHasReading && correctedValue >= Warning) || (tempOk && temperature >= TempWarning)) {
    return "WARNING";
  }
  if ((gasHasReading && correctedValue >= Caution) || (tempOk && temperature >= TempCaution)) {
    return "CAUTION";
  }
  if (gasStage != GAS_READY) {
    return "WARMING UP";      // NEW: gas sensor not ready yet
  }
  if (isnan(temperature) || isnan(humidity)) {
    return "DHT ERROR";
  }
  return "NORMAL";
}

void printSensorReadings() {

  const char* sensorStatus = getSensorStatus();

  Serial.print("MQ2 ADC: ");
  if (!gasHasReading) Serial.print("--");
  else Serial.print(currentValue);       // current sensor reading

  Serial.print(" | Baseline: ");
  if (!gasHasReading) Serial.print("--");
  else Serial.print(baseline);           // baseline taken during calibration

  Serial.print(" | Gas Increase: ");
  if (!gasHasReading) Serial.print("--");
  else Serial.print(correctedValue);     // difference between current ADC and baseline

  Serial.print(" | Temperature: ");
  if (isnan(temperature)) Serial.print("--");
  else Serial.print(temperature, 1);

  Serial.print(" C | Humidity: ");
  if (isnan(humidity)) Serial.print("--");
  else Serial.print(humidity, 1);

  Serial.print(" % | Status: ");
  Serial.println(sensorStatus);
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
      // Sound travels 343 m/s there and back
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

// True only for a real reading of 20 cm or less (stopDistance).
bool obstacleDetected() {

  return (distance >= 0 && distance <= stopDistance);
}


// Continuous motor control

void driveMotors(char requestedDirection, unsigned long motorTime) {

  // Do not start from an expired command
  if (millis() - motorTime >= MOTOR_TIMEOUT) {
    stopMotors();
    return;
  }

  // Block forward movement if obstacle detected
  if (requestedDirection == 'w' && obstacleDetected()) {
    stopMotors();
    Serial.println("Forward blocked!");
    return;
  }

  // Already moving in this direction, no need to restart motors
  if (motorDirection == requestedDirection) {
    return;
  }

  // Disable motor driver before changing direction
  digitalWrite(STBY, LOW);

  switch (requestedDirection) {

    case 'w':
      Serial.println("Forward");
      forward();
      break;

    case 's':
      Serial.println("Backward");
      backward();
      break;

    case 'a':
      Serial.println("Turn Left");
      turnLeft();
      break;

    case 'd':
      Serial.println("Turn Right");
      turnRight();
      break;

    default:
      stopMotors();
      return;
  }

  // Enable motor driver after setting direction
  digitalWrite(STBY, HIGH);

  motorDirection = requestedDirection;
}


// Continuously check motor safety

void updateMotors(unsigned long motorTime) {

  if (motorDirection == 'x') {
    return;
  }

  // Stop if driving commands are lost
  if (millis() - motorTime >= MOTOR_TIMEOUT) {
    stopMotors();
    Serial.println("Motor timeout - stopped");
    return;
  }

  // Stop forward movement if obstacle detected
  if (motorDirection == 'w' && obstacleDetected()) {
    stopMotors();
    Serial.println("Emergency stop!");
  }
}


// Servo function for camera control
// Moves the camera smoothly, 1 degree at a time, every 30 ms
void updateServos() {

  if (direction == 'S') {
    return;
  }

  if (millis() - lastStep < STEP_TIME) {
    return;
  }

  lastStep = millis();

  switch (direction) {

    case 'L': // pan left
      panAngle--;
      break;

    case 'R': // pan right
      panAngle++;
      break;

    case 'U': // tilt up
      tiltAngle--;
      break;

    case 'D': // tilt down
      tiltAngle++;
      break;

    case 'C': // back to centre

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
  // keep servo btwen 45 and 135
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

  // Disable motor driver completely
  digitalWrite(STBY, LOW);

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, LOW);

  motorDirection = 'x';
}

// Buzzer code

void playJingle() {

  if (!buzzerReady) return;

  ledcWriteTone(BUZZER, 523);
  delay(120);
  ledcWrite(BUZZER, 0);
  delay(40);

  ledcWriteTone(BUZZER, 659);
  delay(120);
  ledcWrite(BUZZER, 0);
  delay(40);

  ledcWriteTone(BUZZER, 784);
  delay(120);
  ledcWrite(BUZZER, 0);
  delay(40);

  ledcWriteTone(BUZZER, 1047);
  delay(220);
  ledcWrite(BUZZER, 0);
}