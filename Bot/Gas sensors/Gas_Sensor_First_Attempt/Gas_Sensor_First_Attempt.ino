// ---------- FIRST MQ2 GAS SENSOR TEST ----------
// this was my first version just to see the gas sensor readings on the ESP32
// I used an LED to show when the gas sensor reaches the warning level
// these are raw ADC readings, not an actual gas amount in ppm

const int MQ2_PIN = 32;           // the MQ2 AO is connected to D32 through the 2 resistors
const int LED_PIN = 26;           // warning LED on D26 through a 330 ohm resistor

// ---------- WARNING LEVELS ----------
// we started with fixed readings until we knew what our normal sensor value would be
const int WARNING_LEVEL = 150;  // the sensor needs to go above this to switch the warning on
const int CLEAR_LEVEL = 100;    // the reading has to drop lower before the warning turns off
const int NUMBER_OF_SAMPLES = 10; // this averages 10 samples so the reading doesnt jump as much

bool warningActive = false;      // this tells us if the LED warning is on or off

// ---------- SETUP ----------
void setup() {
  Serial.begin(115200);          // starts the serial monitor so we can see our sensor readings
  pinMode(MQ2_PIN, INPUT);       // setting the gas sensor pin as an input
  pinMode(LED_PIN, OUTPUT);      // setting the LED pin as an output
  digitalWrite(LED_PIN, LOW);   // starting with the LED switched off
  analogReadResolution(12);     // the ESP32 ADC gives readings from 0 to 4095
}

// ---------- MAIN LOOP ----------
void loop() {
  long total = 0;                // this is where we add our readings together

  for (int i = 0; i < NUMBER_OF_SAMPLES; i++) {
    total += analogRead(MQ2_PIN); // takes a reading from the MQ2 and adds it to total
    delay(10);                   // leave 10ms between each sample
  }

  int gasReading = total / NUMBER_OF_SAMPLES; // we divide by 10 to get the average reading

  // this turns the warning on when the value is high
  // we have a lower level for turning it off so the LED doesnt flash on and off
  if (!warningActive && gasReading >= WARNING_LEVEL) {
    warningActive = true;
  } else if (warningActive && gasReading <= CLEAR_LEVEL) {
    warningActive = false;
  }

  if (warningActive) {
    digitalWrite(LED_PIN, HIGH);  // turns the warning LED on
  } else {
    digitalWrite(LED_PIN, LOW);   // turns the warning LED off
  }

  Serial.print("Gas ADC: ");     // lets us see the averaged MQ2 value
  Serial.print(gasReading);
  Serial.print(" | Status: ");
  if (warningActive) {
    Serial.println("WARNING!");
  } else {
    Serial.println("Normal");
  }

  delay(500);                   // check again after half a second
