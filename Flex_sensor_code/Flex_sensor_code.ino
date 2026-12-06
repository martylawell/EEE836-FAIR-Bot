const int flexPin = A0;
const int ledPin = 23;

void setup() {
  Serial.begin(9600);
  pinMode(ledPin, OUTPUT);
}

void loop() {

  long total = 0;

  // Average 10 readings
  for (int i = 0; i < 10; i++) {
    total += analogRead(flexPin);
  }

  int flexValue = total / 10;

  // map to 0–100%
  int bendPercent = map(
    flexValue,
    1250,   // straight
    2600,   // fully bent
    0,
    100
  );

  bendPercent = constrain(bendPercent, 0, 100);

  Serial.print("Raw: ");
  Serial.print(flexValue);

  Serial.print("   Bend: ");
  Serial.print(bendPercent);
  Serial.println("%");

  if (bendPercent > 60)
    digitalWrite(ledPin, HIGH);
  else
    digitalWrite(ledPin, LOW);

  delay(20);
}