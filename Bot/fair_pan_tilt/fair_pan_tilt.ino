/*
  F.A.I.R. Robot - pan/tilt camera mount

  two servos on an ESP32, controlled from the Arduino Cloud dashboard.
  you type a letter into the cameraCommand box and it moves:

    L - left
    R - right
    U - up
    D - down
    S - stop
    C - back to centre

  the camera keeps moving slowly in a direction until you send S
  (or it hits the end of its travel and stops by itself)
*/

#include "arduino_secrets.h"
#include "thingProperties.h"
#include <ESP32Servo.h>   // the normal Servo.h doesn't work on ESP32, need this one

Servo panServo;    // left / right
Servo tiltServo;   // up / down

// pins the servo signal wires are plugged into
const int PAN_PIN  = 18;
const int TILT_PIN = 19;

// 90 is straight ahead / level
int panAngle  = 90;
int tiltAngle = 90;

// don't let it go past these - the bracket hits itself
// and the cable gets yanked if you go much further
const int MIN_ANGLE = 45;
const int MAX_ANGLE = 135;

// which way we're currently moving, S = not moving
char direction = 'S';

// timing stuff so we don't use delay() in the loop
// (delay would block ArduinoCloud.update() and it drops the connection)
unsigned long lastStep = 0;
const int STEP_TIME = 100;   // ms between each 1 degree step. lower = faster


void setup() {
  Serial.begin(115200);
  delay(1500);   // gives the serial monitor a sec to open so we don't miss the first messages

  // standard hobby servos want a 50Hz signal
  panServo.setPeriodHertz(50);
  tiltServo.setPeriodHertz(50);

  // 1000-2000us pulse range. some servos go wider than this
  // but these numbers are safe for the ones in the kit
  panServo.attach(PAN_PIN, 1000, 2000);
  tiltServo.attach(TILT_PIN, 1000, 2000);

  // start pointing straight ahead
  panServo.write(panAngle);
  tiltServo.write(tiltAngle);

  // cloud setup - initProperties() comes from thingProperties.h
  initProperties();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);

  // turn this up to 4 if the wifi/cloud connection is acting up
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();

  Serial.println("camera ready");
}


void loop() {
  // this has to run all the time or the dashboard stops talking to the board
  ArduinoCloud.update();

  // only take a step every STEP_TIME ms, otherwise it would fly to the end instantly
  if (millis() - lastStep < STEP_TIME) {
    return;
  }
  lastStep = millis();

  // nudge one degree in whatever direction we're going
  switch (direction) {
    case 'L': panAngle--;  break;
    case 'R': panAngle++;  break;
    case 'U': tiltAngle--; break;   // tilt servo is mounted upside down so up = smaller angle
    case 'D': tiltAngle++; break;
    default: break;                 // 'S' = do nothing
  }

  // clamp so it never goes past the limits
  panAngle  = constrain(panAngle,  MIN_ANGLE, MAX_ANGLE);
  tiltAngle = constrain(tiltAngle, MIN_ANGLE, MAX_ANGLE);

  // if we've hit the end, just stop instead of sitting there pushing against the limit
  // (U goes towards MIN and D goes towards MAX because of the upside down thing above)
  if ((direction == 'L' && panAngle  == MIN_ANGLE) ||
      (direction == 'R' && panAngle  == MAX_ANGLE) ||
      (direction == 'U' && tiltAngle == MIN_ANGLE) ||
      (direction == 'D' && tiltAngle == MAX_ANGLE)) {
    direction = 'S';
    Serial.println("hit the limit, stopping");
  }

  panServo.write(panAngle);
  tiltServo.write(tiltAngle);
}


// Arduino Cloud calls this automatically whenever cameraCommand changes on the dashboard
void onCameraCommandChange() {
  String cmd = cameraCommand;
  cmd.trim();          // get rid of any spaces / newline
  cmd.toUpperCase();   // so "l" works the same as "L"

  if (cmd == "L" || cmd == "R" || cmd == "U" || cmd == "D" || cmd == "S") {
    direction = cmd.charAt(0);
  }
  else if (cmd == "C") {
    // stop and snap back to the middle
    direction = 'S';
    panAngle  = 90;
    tiltAngle = 90;
    panServo.write(panAngle);
    tiltServo.write(tiltAngle);
  }
  else if (cmd.length() > 0) {
    Serial.print("don't know that one: ");
    Serial.println(cmd);
    cameraCommand = "";
    return;
  }

  Serial.print("got: ");
  Serial.println(cmd);

  // clear the box, otherwise sending the same letter twice in a row
  // doesn't count as a "change" and this function never runs
  cameraCommand = "";
}
