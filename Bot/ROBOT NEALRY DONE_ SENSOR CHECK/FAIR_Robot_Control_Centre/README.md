# F.A.I.R. Robot Control Centre

A one-screen web dashboard for controlling the F.A.I.R. search-and-rescue robot.
It shows the live Pi camera and the robot's sensor readings, has push-to-talk
through the robot's speaker, and can call a next-of-kin contact.

## Where everything is

| Feature | Code | Runs on |
|---|---|---|
| Layout | `index.html`, `css/style.css` | laptop |
| Pi camera | `js/camera.js` | laptop |
| Sensor readings + person warning | `js/sensors.js`, `pi/sensor_relay.py`, `esp32/FAIRBOT/FAIRBOT.ino` | laptop, Pi, ESP32 |
| Push-to-talk speaker | `js/voice.js`, `js/pcm-worklet.js`, `pi/pi_audio_receiver.py` | laptop, Pi |
| Next-of-kin + Twilio call | `js/next-of-kin.js`, `call_server.py` | laptop |

## Running the dashboard (laptop)

Don't double-click `index.html`, the mic only works when the page is opened
through a local server. In VS Code open this folder, then Terminal → New Terminal:

```
py -m pip install -r requirements.txt     (first time only)
py call_server.py
```
Open **http://127.0.0.1:5000** in Chrome and leave the terminal open.

(`py -m http.server 8000` and http://localhost:8000 also works, just without AUTO CALL.)

## On the Pi

Use the same `.venv` for both scripts, each in its own terminal:
```
source .venv/bin/activate
python pi/pi_audio_receiver.py --device plughw:2,0 --pin YOURPIN    (speaker)
python pi/sensor_relay.py --print                                  (sensor readings)
```
`sensor_relay.py` needs `python -m pip install pyserial` the first time.
Close Arduino's Serial Monitor first, only one program can use the USB port.

## Connecting things on the webpage

- **Camera:** Camera Source → Raspberry Pi Camera → `http://PI_IP:8000/stream.mjpg` → MJPEG → Connect.
- **Sensors:** CONNECT LIVE ESP32 DATA → `ws://PI_IP:8765` → Connect Data.
- **Speaker:** Speaker settings → `ws://PI_IP:8766` + PIN → Enter. Press the big button once to allow the mic, then hold it to talk.
- **AUTO CALL:** needs the `.env` file next to `call_server.py` (copy `.env.example`). Never put `.env` on GitHub.

The Pi is on a phone hotspot right now (172.20.10.2), so if the IP changes, update it in all three places.

## How the sensor data gets to the website

```
Glove --ESP-NOW--> robot ESP32 --USB--> Pi (sensor_relay.py) --WebSocket--> website
```
The robot's ESP32 isn't on Wi-Fi, because its radio is used for the glove's
ESP-NOW commands, and joining Wi-Fi could change its channel and cut the glove
off. The USB cable powers the ESP32 and carries the readings to the Pi instead.

`sensor_relay.py` reads FAIRBOT's normal Serial Monitor lines (`Distance: ... cm`
and the `MQ2 ADC: ... | Status: ...` line), so **don't change the wording of those
prints** without changing the patterns in `sensor_relay.py` too.

After switching on, the gas reading says "warming up" for about 65 seconds while
the MQ2 heats up and measures normal air. Switch the robot on in clean air.

## Design decisions

- **WebSockets** for sensors and audio: the connection stays open, so data arrives straight away instead of the page asking over and over.
- **Gas shown as "rise above normal"**: the MQ2 isn't calibrated, so we don't show ppm. CAUTION/WARNING use our own thresholds, so it's a warning hint, not a proper gas alarm.
- **Stale data check**: if no readings arrive for 6 seconds, the numbers are blanked so old values can't look live.
- **Push-to-talk**: the mic is muted unless the button is held, and mutes if you switch tab.
- **Audio settings**: 16 kHz (enough for speech, small amount of data), stereo (the Pi's speaker driver needs it), 30% volume (the small speaker distorts).
- **Twilio goes through a Python server** so the secret Auth Token never ends up in the webpage. The server only rings one fixed number, needs an access code, allows one call every 2 minutes, and only serves the dashboard files.
- **No delay() in the sensor code on the ESP32**: the glove commands can come at any time, so the sensors use millis() timers instead.

## Known limitations

- Audio and sensor data aren't encrypted, so it's for a private network only.
- Only one person can use the speaker at a time.
- The next-of-kin contact is only saved in this browser, and CALL needs a calling app on the laptop.
- AUTO CALL only rings the number in `.env`, and "accepted" doesn't mean anyone answered.
- Person detection runs on the Pi, the dashboard just shows the result.
- If the robot is switched on near gas, the baseline will be wrong.

## References

- MDN, Using AudioWorklet: https://developer.mozilla.org/docs/Web/API/Web_Audio_API/Using_AudioWorklet
- web.dev, Process audio from the microphone: https://web.dev/patterns/media/microphone-process
- Random Nerd Tutorials, Pi MJPEG streaming with Picamera2: https://randomnerdtutorials.com/raspberry-pi-mjpeg-streaming-web-server-picamera2/
- Random Nerd Tutorials, ESP-NOW and Wi-Fi together: https://randomnerdtutorials.com/esp32-esp-now-wi-fi-web-server/
- Python websockets examples: https://websockets.readthedocs.io/en/15.0/intro/examples.html
- Adafruit, MAX98357 I2S amp: https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp
- Twilio, making outbound calls: https://www.twilio.com/docs/voice/tutorials/how-to-make-outbound-phone-calls
