// ---------- LIBRARY ----------

 #include <DHT.h>    // this is the library used for the temperature and humidity sensor
 #include <math.h>   // used to check if the DHT11 has returned a proper reading


 // ---------- SENSOR PINS ----------

 #define MQ 32           // this is where the connected MQ2 analogue wire through the voltage divider
 #define DHT_Pin 27      // this is where the DHT11 data wire is connected
 #define DHT_Type DHT11  // telling the library which sensor is used
re 
 DHT dht(DHT_Pin, DHT_Type);  // setting up the temperature sensor


 // ---------- WARNING LEVELS ----------

 const int Caution = 20;          // MQ2 increase above baseline where we show caution
 const int Warning = 40;          // MQ2 increase above baseline where we show a warning
 const float TempCaution = 35;   // temperature chosen for caution
 const float TempWarning = 43;   // temperature  chosen for a warning


 // ---------- SENSOR VALUES ----------

 int baseline = 0;                // the normal air reading from the MQ2 sensor
 int currentValue = 0;            // current MQ2 reading from the ESP32
 int correctedValue = 0;          // MQ2 reading after taking away the baseline
 float temperature = NAN;         // current temperature from the DHT11
 float humidity = NAN;            // current humidity from the DHT11


 // ---------- SETUP ----------

 void setup() {
   Serial.begin(115200);          // starts the serial monitor
   analogReadResolution(12);      // gives MQ2 readings between 0 and 4095
   dht.begin();                   // starts the DHT11 sensor

   // ---------- MQ2 WARM UP ----------
   //  give the MQ2 some time to heat up before taking a baseline reading
   

   Serial.println("MQ2 warming up...");
   delay(60000);


   // ---------- BASELINE CALIBRATION ----------
   //  take 50 readings in normal air and average them to get our baseline
   // this lets us measure how much the gas reading increases from normal air

   long sum = 0;
   const int CAL_SAMPLES = 50;

   for (int i = 0; i < CAL_SAMPLES; i++) {
     sum += analogRead(MQ);
     delay(100);
   }

   baseline = sum / CAL_SAMPLES;

   Serial.print("MQ2 baseline: ");
   Serial.println(baseline);
   Serial.println("Sensors ready");
 }


 // ---------- MAIN LOOP ----------

 void loop() {

   // ---------- MQ2 SENSOR ----------
   // average 10 readings to make the value a bit more stable

   long sum = 0;

   for (int i = 0; i < 10; i++) {
     sum += analogRead(MQ);
     delay(20);
   }

   currentValue = sum / 10;

   correctedValue = currentValue - baseline;  // how much the sensor has increased from normal air

   if (correctedValue < 0) correctedValue = 0; // stops the gas increase showing a negative value


   // ---------- TEMPERATURE AND HUMIDITY ----------

   temperature = dht.readTemperature();   // gets the temperature in Celsius
   humidity = dht.readHumidity();         // gets the humidity as a percentage


   // ---------- WARNING STATUS ----------
   // no longer use an LED as the warning will eventually be shown on the website

   const char* sensorStatus = "NORMAL";

   if (correctedValue >= Warning || (!isnan(temperature) && temperature >= TempWarning)) {
     sensorStatus = "WARNING";
   }
   else if (correctedValue >= Caution || (!isnan(temperature) && temperature >= TempCaution)) {
     sensorStatus = "CAUTION";
   }
   else if (isnan(temperature) || isnan(humidity)) {
     sensorStatus = "DHT ERROR";
   }


   // ---------- SERIAL MONITOR ----------
   // this prints the sensor readings so we can test everything before using the webpage

   Serial.print("MQ2 ADC: ");
   Serial.print(currentValue);       // current sensor reading

   Serial.print(" | Baseline: ");
   Serial.print(baseline);           // reading taken during calibration in normal air

   Serial.print(" | Gas Increase: ");
   Serial.print(correctedValue);     // difference between current ADC and baseline

   Serial.print(" | Temperature: ");
   if (isnan(temperature)) Serial.print("--");
   else Serial.print(temperature, 1);

   Serial.print(" C | Humidity: ");
   if (isnan(humidity)) Serial.print("--");
   else Serial.print(humidity, 1);

   Serial.print(" % | Status: ");
   Serial.println(sensorStatus);

   delay(2000); // wait 2 seconds before the next reading as the DHT11 cannot be read too quickly
