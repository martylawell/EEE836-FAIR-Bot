#define TRIG 2
#define ECHO 3

#define BRAKE_LED 4
#define WARNING_LED 5

float distance;
unsigned long duration;

// Timing variables
unsigned long previousMeasure = 0;
unsigned long previousBlink = 0;

unsigned long blinkInterval;

bool ledState = LOW;

void setup()
{
    Serial.begin(115200);

    pinMode(TRIG, OUTPUT);
    pinMode(ECHO, INPUT);

    pinMode(BRAKE_LED, OUTPUT);
    pinMode(WARNING_LED, OUTPUT);

    digitalWrite(TRIG, LOW);
    digitalWrite(BRAKE_LED, LOW);
    digitalWrite(WARNING_LED, LOW);

    distance = -1;
}

void loop()
{
    unsigned long currentTime = millis();

    // Measure distance every 70ms
    if (currentTime - previousMeasure >= 70)
    {
        previousMeasure = currentTime;

        // Trigger ultrasonic sensor
        digitalWrite(TRIG, LOW);
        delayMicroseconds(2);

        digitalWrite(TRIG, HIGH);
        delayMicroseconds(10);
        digitalWrite(TRIG, LOW);

        // Measure echo duration
        duration = pulseIn(ECHO, HIGH, 25000);

        if (duration > 0)
        {
            distance = duration * 0.0343 / 2.0;

            Serial.print("Distance: ");
            Serial.print(distance);
            Serial.println(" cm");
        }
        else
        {
            distance = -1;
            Serial.println("No echo detected");
        }
    }

    // Update time after distance measurement
    currentTime = millis();

    // Emergency braking LED
    if (distance >= 0 && distance <= 20)
    {
        digitalWrite(BRAKE_LED, HIGH);
    }
    else
    {
        digitalWrite(BRAKE_LED, LOW);
    }

    // Proximity warning LED
    if (distance < 0 || distance > 100)
    {
        digitalWrite(WARNING_LED, LOW);
        ledState = LOW;
    }
    else
    {
        // Calculate flashing interval based on distance
        if (distance <= 20)
        {
            blinkInterval = 80;
        }
        else
        {
            blinkInterval = 80 + (distance - 20) * 5.25;
        }

        // Flash LED without stopping distance measurements
        if (currentTime - previousBlink >= blinkInterval)
        {
            previousBlink = currentTime;

            ledState = !ledState;

            digitalWrite(WARNING_LED, ledState);
        }
    }
}