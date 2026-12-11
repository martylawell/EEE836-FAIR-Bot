const int AIN1 = 25;
const int AIN2 = 26;

void setup() {
  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
}

void loop() {

  // Forward
  digitalWrite(AIN1, HIGH);
  digitalWrite(AIN2, LOW);
  delay(2000);

  // Stop
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);
  delay(1000);

  // Reverse
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, HIGH);
  delay(2000);

  // Stop
  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, LOW);
  delay(1000);
}