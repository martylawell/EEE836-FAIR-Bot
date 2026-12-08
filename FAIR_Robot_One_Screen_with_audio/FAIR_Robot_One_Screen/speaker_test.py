#!/usr/bin/env python3
"""Play a quiet one-second test tone through a chosen ALSA audio device."""
import argparse
import math
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

parser = argparse.ArgumentParser(description="Quiet MAX98357A speaker test")
parser.add_argument("--device", required=True, help="ALSA device from aplay -l, e.g. plughw:2,0")
args = parser.parse_args()
rate = 48000
with tempfile.TemporaryDirectory() as folder:
    output = Path(folder) / "fair_tone.wav"
    with wave.open(str(output), "wb") as wav:
        wav.setnchannels(2)   # Raspberry Pi I2S output is stereo.
        wav.setsampwidth(2)    # 16-bit PCM.
        wav.setframerate(rate)
        pcm = bytearray()
        for i in range(rate):
            # Quiet 440 Hz tone, with short fade-in/out.
            fade = min(1, i / 3000, (rate - i) / 3000)
            sample = round(2500 * fade * math.sin(2 * math.pi * 440 * i / rate))
            pcm += struct.pack("<hh", sample, sample)
        wav.writeframes(pcm)
    print("Playing a quiet 1-second tone...")
    subprocess.run(["aplay", "-D", args.device, str(output)], check=True)
    print("Finished. If nothing was heard, check ALSA device, wiring, and OS version.")
