
/*
  ELEGOO Smart Robot Car
  Bluetooth Motor Control

  F = Forward
  B = Backward
  L = Left
  R = Right
  S = Stop
  + = Increase Speed
  - = Decrease Speed
*/

// Motor driver pins
const int STBY = 3;

const int PWMA = 5;
const int PWMB = 6;

const int AIN1 = 7;
const int BIN1 = 8;

// Motor speed
int motorSpeed = 160;

// Automatic stop after 2 seconds
const unsigned long MOVE_TIME = 2000;

unsigned long movementStart = 0;
char currentCommand = 'S';

void setup() {
  Serial.begin(9600);

  pinMode(STBY, OUTPUT);
  pinMode(PWMA, OUTPUT);
  pinMode(PWMB, OUTPUT);
  pinMode(AIN1, OUTPUT);
  pinMode(BIN1, OUTPUT);

  stopMotors();

  Serial.println("ROBOT CAR READY!");
}

void loop() {

  // Read Bluetooth commands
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

  // Automatic movement timeout
  if (currentCommand != 'S' &&
      millis() - movementStart >= MOVE_TIME) {

    stopMotors();
    Serial.println("Auto stop");
  }
}

void applyMovement() {

  // Stop PWM before switching direction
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

  digitalWrite(STBY, HIGH);

  analogWrite(PWMA, motorSpeed);
  analogWrite(PWMB, motorSpeed);
}

void stopMotors() {

  analogWrite(PWMA, 0);
  analogWrite(PWMB, 0);

  digitalWrite(STBY, LOW);

  currentCommand = 'S';
}

