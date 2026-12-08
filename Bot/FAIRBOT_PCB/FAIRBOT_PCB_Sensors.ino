

#include <WiFi.h>
#include <esp_now.h>
#include <ESP32Servo.h>
#include <DHT.h>     //  library for the DHT11 sensor
#include <math.h>    //  for isnan() — checks the DHT11 gave a real number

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

//torch pins — LED1 and LED2 are BOTH the torch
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
const int Temp_Sig = D4;      // DHT11 data (used by the gas/temp code below)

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

  
  Serial.setTxBufferSize(1024);
  Serial.begin(115200);
  delay(1000);

  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);
  pinMode(PWMA, OUTPUT);   
  pinMode(PWMB, OUTPUT);   
  pinMode(STBY, OUTPUT);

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
  digitalWrite(STBY, HIGH);

  analogWrite(LED1, brightness);  
  analogWrite(LED2, brightness);   
  digitalWrite(BUZZER, LOW);
  digitalWrite(LINK_LED, LOW);     .

  //  (from gas/temp code)
  analogReadResolution(12);        
  dht.begin();
  Serial.println("MQ2 warming up for 60 s (robot can still be driven)");

  // Initialise servos
  panServo.setPeriodHertz(50);
  tiltServo.setPeriodHertz(50);

  panServo.attach(S1_PAN_PIN, 1000, 2000);     
  panServo.write(panAngle);

  delay(500);

  tiltServo.attach(S2_TILT_PIN, 1000, 2000);   
  tiltServo.write(tiltAngle);

  delay(500);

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

      command = input;
      newCommand = true;

      Serial.print("Local command: ");
      Serial.println(input);
    }
  }

  // Heartbeat LED (connection)
 
  unsigned long heartbeat = lastHeartbeat;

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

        analogWrite(LED1, brightness);   
        analogWrite(LED2, brightness);   

        Serial.print("Brightness: ");
        Serial.println(brightness);
        break;

      case 't':
        stopMotors();

        brightness = brightness - fadeAmount;
        brightness = constrain(brightness, 0, 255);

        analogWrite(LED1, brightness);   
        analogWrite(LED2, brightness);   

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
  else Serial.print(baseline);           // reading taken during calibration in normal air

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
// Moves the camera smoothly, 1 degree at a time, every 100 ms 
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