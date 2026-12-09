"""
sensor_relay.py - runs on the Pi. Reads the robot ESP32's readings from the
USB cable and sends them to the website.

    ESP32 --USB--> this script --WebSocket (port 8765)--> website (sensors.js)

The ESP32 isn't on Wi-Fi (its radio is busy with the glove's ESP-NOW),
so the Pi passes the readings on instead.

It reads the same lines you see in Serial Monitor:
    Distance: 49.99 cm
    No echo detected
    MQ2 ADC: 1234 | Baseline: 1200 | Gas Increase: 34 | Temperature: 21.5 C | Humidity: 45.0 % | Status: CAUTION
and ignores everything else. If the wording of those prints in FAIRBOT.ino
changes, the patterns below need changing too.

It never writes to the ESP32, because FAIRBOT treats anything it receives
over USB as a drive command.

Run it (same .venv as the speaker script, close Serial Monitor first):
    source .venv/bin/activate
    python -m pip install pyserial      (first time only)
    python sensor_relay.py --print      (--print shows the readings here too)
Then on the website: CONNECT LIVE ESP32 DATA -> ws://PI_IP:8765
"""

import argparse
import asyncio
import glob
import json
import re
import time

import serial   # pyserial
from websockets.asyncio.server import serve, broadcast
from websockets.exceptions import ConnectionClosed

# the website is only allowed from these addresses (same as pi_audio_receiver.py)
ALLOWED_ORIGINS = [
    "http://localhost:8000", "http://127.0.0.1:8000",
    "http://localhost:5500", "http://127.0.0.1:5500",
    "http://localhost:5000", "http://127.0.0.1:5000",
]

SEND_EVERY_SECONDS = 0.5   # distance lines come ~14 times a second, so slow it down

connected_websites = set()
latest = {
    "type": "telemetry",
    "distance_cm": None,
    "gas_raw": None,
    "gas_baseline": None,
    "gas_increase": None,
    "temperature_c": None,
    "humidity_pct": None,
    "status": None,
}
latest_reading = None   # last message sent, given to new websites straight away

DISTANCE_LINE = re.compile(r"^Distance:\s*(\S+)\s*cm")
SENSOR_LINE = re.compile(
    r"^MQ2 ADC:\s*(\S+)\s*\|\s*Baseline:\s*(\S+)\s*\|\s*Gas Increase:\s*(\S+)"
    r"\s*\|\s*Temperature:\s*(\S+)\s*C\s*\|\s*Humidity:\s*(\S+)\s*%\s*\|\s*Status:\s*(.+)$"
)


def find_esp32_port():
    """Our ESP32 board shows up as /dev/ttyUSB0 on the Pi."""
    ports = (sorted(glob.glob("/dev/serial/by-id/*"))
             or sorted(glob.glob("/dev/ttyUSB*"))
             or sorted(glob.glob("/dev/ttyACM*")))
    return ports[0] if ports else None


def open_without_resetting(port_name, baud):
    """Opening the port normally can reset the ESP32 (DTR/RTS are wired to its
    reset button), so we turn them off before opening it."""
    port = serial.Serial()
    port.port = port_name
    port.baudrate = baud
    port.timeout = 1
    port.dtr = False
    port.rts = False
    port.open()
    return port


def number(text):
    """'21.5' -> 21.5, '--' -> None"""
    try:
        return float(text)
    except ValueError:
        return None


def parse_line(raw_line):
    """Returns the readings in one line, or None if it's not a line we want."""
    text = raw_line.decode("utf-8", errors="replace").strip()   # bad bytes can't crash it

    if text == "No echo detected":
        return {"distance_cm": None}

    match = DISTANCE_LINE.match(text)
    if match:
        return {"distance_cm": number(match.group(1))}

    match = SENSOR_LINE.match(text)
    if match:
        raw, baseline, increase, temperature, humidity, status = match.groups()
        return {
            "gas_raw": number(raw),
            "gas_baseline": number(baseline),
            "gas_increase": number(increase),
            "temperature_c": number(temperature),
            "humidity_pct": number(humidity),
            "status": status.strip(),
        }
    return None


async def read_from_esp32(port_override, baud, print_readings):
    global latest_reading
    last_sent = 0.0

    while True:   # keeps trying forever, e.g. if the ESP32 gets unplugged
        port_name = port_override or find_esp32_port()
        if not port_name:
            print("Waiting for the ESP32 to be plugged in...")
            await asyncio.sleep(2)
            continue
        try:
            esp32 = open_without_resetting(port_name, baud)
        except serial.SerialException as error:
            print(f"Couldn't open {port_name}: {error}. Trying again...")
            await asyncio.sleep(2)
            continue

        print(f"Connected to the ESP32 on {port_name}")
        try:
            while True:
                # readline waits for a line, so run it in another thread
                raw_line = await asyncio.to_thread(esp32.readline)
                if not raw_line:
                    continue
                update = parse_line(raw_line)
                if update is None:
                    continue
                latest.update(update)

                if time.monotonic() - last_sent < SEND_EVERY_SECONDS:
                    continue
                last_sent = time.monotonic()
                latest_reading = json.dumps(latest)
                broadcast(connected_websites, latest_reading)
                if print_readings:
                    print(latest_reading)

        except (serial.SerialException, OSError) as error:
            print(f"Lost the ESP32 ({error}). Reconnecting...")
            for key in latest:   # forget old values so they can't look live
                if key != "type":
                    latest[key] = None
        finally:
            esp32.close()
        await asyncio.sleep(2)


async def website_connected(websocket):
    connected_websites.add(websocket)
    print(f"Website connected ({len(connected_websites)} open)")
    try:
        if latest_reading:
            await websocket.send(latest_reading)
        await websocket.wait_closed()
    except ConnectionClosed:
        pass
    finally:
        connected_websites.discard(websocket)
        print(f"Website disconnected ({len(connected_websites)} open)")


async def main():
    parser = argparse.ArgumentParser(description="F.A.I.R. sensor relay: robot ESP32 (USB) -> website")
    parser.add_argument("--serial", help="USB port, e.g. /dev/ttyUSB0 (found automatically if left out)")
    parser.add_argument("--baud", type=int, default=115200, help="must match Serial.begin() on the ESP32")
    parser.add_argument("--port", type=int, default=8765, help="WebSocket port for the website")
    parser.add_argument("--print", action="store_true", help="also print every reading here")
    args = parser.parse_args()

    async with serve(website_connected, "0.0.0.0", args.port,
                     origins=ALLOWED_ORIGINS, ping_interval=5, ping_timeout=5):
        print(f"Sensor relay running - website address: ws://PI_IP:{args.port}")
        await read_from_esp32(args.serial, args.baud, args.print)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nSensor relay stopped")
