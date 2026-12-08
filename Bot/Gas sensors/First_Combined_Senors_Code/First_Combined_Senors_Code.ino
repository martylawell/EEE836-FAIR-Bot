// ---------- LIBRARIES ----------

#include <DHT.h>       // this is the library we use for the temperature and humidity sensor
#include <math.h>      // used to check if the DHT11 has returned a proper reading


// ---------- SENSOR PINS ----------

#define MQ 32           // this is the analogue pin we have connected our MQ2 sensor to
#define DHT_Pin 27      // this is where the DHT11 data wire is connected
#define LED_Pin 26      // this is the pin for our warning LED
#define DHT_Type DHT11  // telling the library which temperature sensor we are using

DHT dht(DHT_Pin, DHT_Type);   // setting up the DHT11 using the pin and sensor type


// ---------- WARNING LEVELS ----------

const int Caution = 20;       // if the gas reading increases by 20 above baseline we show caution
const int Warning = 40;       // if it increases by 40 we show a warning
const float HighTemp = 43;   // temperature we have chosen to turn the warning LED on


// ---------- SENSOR VALUES ----------

int baseline = 0;             // this is the MQ2 reading we get in normal air
bool baselineReady = false;   // this tells us when calibration has finished
int currentValue = 0;         // this is the current reading from the MQ2 sensor
int correctedValue = 0;       // this is the reading after we subtract our baseline

float temperature = 0;        // used to store the temperature reading
float humidity = 0;           // used to store the humidity reading


// ---------- SETUP ----------

void setup() {
  Serial.begin(115200);       // starts the serial monitor so we can see the readings

  pinMode(MQ, INPUT);         // MQ2 is connected to an analogue input
  pinMode(LED_Pin, OUTPUT);   // setting our warning LED pin as an output
  digitalWrite(LED_Pin, LOW); // making sure the LED is off when we first start

  analogReadResolution(12);  // sets the MQ2 sensor reading to 12 bit so we get values from 0 to 4095
                            // this gives us more detail when looking for small changes in gas levels
  dht.begin();               // starts the temperature and humidity sensor


  // ---------- MQ2 WARM UP ----------

  Serial.println("MQ2 warming up...");
  delay(60000);               // gives the MQ2 a minute to warm up for our prototype test
                                


  // ---------- BASELINE CALIBRATION ----------

  Serial.println("Calibrating MQ2, keep it in normal air");

  long sum = 0;
  const int CAL_SAMPLES = 50; // taking 50 readings so we can work out the normal air value

  for (int i = 0; i < CAL_SAMPLES; i++) {
    sum += analogRead(MQ);    // adds each sensor reading together
    delay(20);                // small gap between each reading
  }

  baseline = sum / CAL_SAMPLES; // the average of the readings becomes our baseline
  baselineReady = true;       // calibration is now completed

  Serial.print("Baseline: ");
  Serial.println(baseline);
  Serial.println("Both sensors ready");
}


// ---------- MAIN LOOP ----------

void loop() {

  // ---------- MQ2 SENSOR READINGS ----------

  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(MQ);     // we take 10 readings to make the value less jumpy
    delay(20);
  }

  currentValue = sum / 10;     // works out the average gas reading

  if (baselineReady) {
    correctedValue = currentValue - baseline;  // subtract the normal air reading
    if (correctedValue < 0) correctedValue = 0; // stops negative values being shown
  }


  // ---------- TEMPERATURE AND HUMIDITY ----------

  temperature = dht.readTemperature();  // reads the temperature in degrees celsius
  humidity = dht.readHumidity();        // reads the humidity percentage

  bool DHT_Ready = !isnan(temperature) && !isnan(humidity);
                                  // makes sure the DHT11 has returned proper readings


  // ---------- WARNING SYSTEM ----------

  if (correctedValue >= Warning || (DHT_Ready && temperature >= HighTemp)) {
    digitalWrite(LED_Pin, HIGH);  // turns the LED on if gas or temperature is too high
    Serial.println("Status: WARNING");
  } else if (correctedValue >= Caution) {
    digitalWrite(LED_Pin, LOW);   // at this stage caution is just shown on serial monitor
    Serial.println("Status: CAUTION");
  } else {
    digitalWrite(LED_Pin, LOW);   // normal readings so the warning LED stays off
    Serial.println("Status: NORMAL");
  }


  // ---------- SERIAL MONITOR ----------

  Serial.print("MQ2 current reading: ");
  Serial.println(currentValue);

  Serial.print("Gas above baseline: ");
  Serial.println(correctedValue);

  if (DHT_Ready) {
    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.println(" C");

    Serial.print("Humidity: ");
    Serial.print(humidity);
    Serial.println(" %");
  } else {
    Serial.println("DHT11 not reading, check sensor connections");
  }

  Serial.println("------------------------");
  delay(1800);                  // another reading roughly every 2 seconds
}
