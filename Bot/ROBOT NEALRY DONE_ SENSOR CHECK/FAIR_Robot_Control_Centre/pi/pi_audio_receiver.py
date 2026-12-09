#!/usr/bin/env python3
"""F.A.I.R. robot: receive low-latency speech over a local WebSocket.

PCM format: 16-kHz, signed 16-bit, two identical channels (stereo).
Audio is played by ALSA through a MAX98357A amplifier.
Prototype use on a trusted local Wi-Fi only; not encrypted or internet-facing.
"""

import argparse
import asyncio
import hmac
import json
import subprocess

from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosed

SAMPLE_RATE = 16000
# Only accept the dashboard when it's opened from one of these addresses:
#   :8000 = py -m http.server 8000      :5500 = VS Code Live Server
#   :5000 = py call_server.py (the Twilio call server)
ALLOWED_ORIGINS = [
    "http://localhost:8000", "http://127.0.0.1:8000",
    "http://localhost:5500", "http://127.0.0.1:5500",
    "http://localhost:5000", "http://127.0.0.1:5000",
]
active_client = asyncio.Lock()


def begin_playback(device):
    # Avoid system default, which might point to HDMI rather than the speaker.
    command = [
        "aplay", "-q", "-D", device, "-t", "raw",
        "-f", "S16_LE", "-r", str(SAMPLE_RATE), "-c", "2",
        "-B", "120000", "-F", "30000", "-",
    ]
    return subprocess.Popen(
        command, stdin=subprocess.PIPE,
        stdout=subprocess.DEVNULL,
        stderr=None,  # Show ALSA errors in the Pi Terminal if audio setup fails.
        bufsize=0,
    )


def stop_playback(process):
    if process is None:
        return
    if process.poll() is None:
        process.kill()  # Avoid playing buffered audio after release.
    try:
        process.wait(timeout=1)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
    if process.stdin:
        try:
            process.stdin.close()
        except OSError:
            pass


async def main():
    parser = argparse.ArgumentParser(description="F.A.I.R. Pi speaker receiver")
    parser.add_argument("--device", required=True, help="ALSA device, e.g. plughw:2,0")
    parser.add_argument("--pin", required=True, help="Shared test PIN (same as webpage)")
    parser.add_argument("--port", type=int, default=8766)
    args = parser.parse_args()

    async def receiver(websocket):
        origin = websocket.request.headers.get("Origin")
        if origin not in ALLOWED_ORIGINS:
            await websocket.close(1008, "Open the webpage via localhost:8000, :5500 or :5000")
            return
        if active_client.locked():
            await websocket.close(1013, "Another operator is connected")
            return

        async with active_client:
            player = None
            try:
                first = await asyncio.wait_for(websocket.recv(), timeout=8)
                try:
                    hello = json.loads(first) if isinstance(first, str) else {}
                except json.JSONDecodeError:
                    hello = {}
                if hello.get("type") != "auth" or not hmac.compare_digest(
                    str(hello.get("pin", "")), args.pin
                ):
                    await websocket.close(1008, "Incorrect PIN")
                    return

                await websocket.send(json.dumps({"type": "ready"}))
                print("Operator connected and authenticated")

                async for packet in websocket:
                    if isinstance(packet, str):
                        try:
                            command = json.loads(packet).get("type")
                        except (json.JSONDecodeError, AttributeError):
                            continue
                        if command == "start":
                            stop_playback(player)
                            player = begin_playback(args.device)
                            await websocket.send(json.dumps({"type": "playing"}))
                            print("Push-to-talk started")
                        elif command == "stop":
                            stop_playback(player)
                            player = None
                            await websocket.send(json.dumps({"type": "stopped"}))
                            print("Push-to-talk stopped")
                    elif player is not None and player.poll() is None:
                        # Maximum packet size limits accidental excessive buffering.
                        if len(packet) > 16384:
                            continue
                        try:
                            await asyncio.to_thread(player.stdin.write, packet)
                        except (BrokenPipeError, ValueError, OSError):
                            print("Audio playback closed unexpectedly; check ALSA device")
                            stop_playback(player)
                            player = None
                            await websocket.send(json.dumps({"type": "error", "message": "Audio device unavailable"}))
            except (ConnectionClosed, asyncio.TimeoutError):
                pass
            finally:
                stop_playback(player)
                print("Operator disconnected; audio stopped")

    async with serve(
        receiver, "0.0.0.0", args.port,
        origins=ALLOWED_ORIGINS,
        max_size=16384,
        compression=None,
        ping_interval=5,
        ping_timeout=5,
    ):
        print(f"F.A.I.R. speaker receiver running on port {args.port}")
        print(f"ALSA output: {args.device}")
        print("Use only on a trusted private Wi-Fi network. Ctrl+C stops the receiver.")
        await asyncio.Future()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\nReceiver stopped")
