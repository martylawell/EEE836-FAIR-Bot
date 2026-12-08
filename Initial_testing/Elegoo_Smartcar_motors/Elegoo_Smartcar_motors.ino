
/*
  ELEGOO SmartCar-Shield V1.1
  Serial Monitor Motor Control

  F = Forward
  B = Backward
  L = Turn Left
  R = Turn Right
  S = Stop
  + = Increase Speed
  - = Decrease Speed
*/

// Motor driver pins
const int STBY = 3;

const int PWMA = 5;  // Right motor speed
const int PWMB = 6;  // Left motor speed

const int AIN1 = 7;  // Right motor direction
const int BIN1 = 8;  // Left motor direction

// Motor settings
int motorSpeed = 160;

const unsigned long MOVE_TIME_MS = 2000;

// Current movement
char currentCommand = 'S';
unsigned long movementStart = 0;

void setup() {
  Serial.begin(9600);

  pinMode(STBY, OUTPUT);
  pinMode(PWMA, OUTPUT);
  pinMode(PWMB, OUTPUT);
  pinMode(AIN1, OUTPUT);
  pinMode(BIN1, OUTPUT);

  stopMotors();

  Serial.println("ELEGOO Robot Car Ready!");
  Serial.println("----------------------");
  Serial.println("F = Forward");
  Serial.println("B = Backward");
  Serial.println("L = Left");
  Serial.println("R = Right");
  Serial.println("S = Stop");
  Serial.println("+ = Increase Speed");
  Serial.println("- = Decrease Speed");
  Serial.println("----------------------");
}

void loop() {

  // Read commands from Serial Monitor
  while (Serial.available() > 0) {

    char command = Serial.read();

    // Convert lowercase to uppercase
    if (command >= 'a' && command <= 'z') {
      command -= 32;
    }

    switch (command) {

      case 'F':
      case 'B':
      case 'L':
      case 'R':
        currentCommand = command;
        movementStart = millis();
        applyMovement();

        Serial.print("Movement: ");
        Serial.println(command);
        break;

      case 'S':
        stopMotors();
        Serial.println("STOPPED");
        break;

      case '+':
        motorSpeed = constrain(
          motorSpeed + 20, 80, 255
        );

        if (currentCommand != 'S') {
          applyMovement();
        }

        Serial.print("Speed: ");
        Serial.println(motorSpeed);
        break;

      case '-':
        motorSpeed = constrain(
          motorSpeed - 20, 80, 255
        );

        if (currentCommand != 'S') {
          applyMovement();
        }

        Serial.print("Speed: ");
        Serial.println(motorSpeed);
        break;
    }
  }

  // Automatic stop after 2 seconds
  if (currentCommand != 'S' &&
      millis() - movementStart >= MOVE_TIME_MS) {

    stopMotors();
    Serial.println("Auto stop");
  }
}

// Apply the requested movement
void applyMovement() {

  // Pause PWM while changing direction
  analogWrite(PWMA, 0);
  analogWrite(PWMB, 0);

  switch (currentCommand) {

    case 'F':
      digitalWrite(AIN1, HIGH);
      digitalWrite(BIN1, HIGH);
      break;

    case 'B':
      digitalWrite(AIN1, LOW);
      digitalWrite(BIN1, LOW);
      break;

    case 'L':
      digitalWrite(AIN1, HIGH);
      digitalWrite(BIN1, LOW);
      break;

    case 'R':
      digitalWrite(AIN1, LOW);
      digitalWrite(BIN1, HIGH);
      break;

    default:
      stopMotors();
      return;
  }

  // Enable driver and apply speed
  digitalWrite(STBY, HIGH);

  analogWrite(PWMA, motorSpeed);
  analogWrite(PWMB, motorSpeed);
}

// Stop the motors
void stopMotors() {

  analogWrite(PWMA, 0);
  analogWrite(PWMB, 0);

  digitalWrite(STBY, LOW);

  currentCommand = 'S';
}

