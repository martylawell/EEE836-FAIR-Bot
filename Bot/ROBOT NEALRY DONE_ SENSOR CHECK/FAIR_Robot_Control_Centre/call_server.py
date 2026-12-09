"""
call_server.py - runs the dashboard on http://127.0.0.1:5000 and lets the
AUTO CALL button ring a real phone through Twilio.
Twilio part originally written by [colleague's name], merged into the dashboard.

Why it needs a server: Twilio needs a secret Auth Token. If it was in the
JavaScript anyone could read it, so it stays here in the private .env file
and the webpage just asks this server to make the call.

Run it (in this folder):
    py -m pip install -r requirements.txt   (first time only)
    py call_server.py

.env settings (copy .env.example to .env and fill it in, never put .env on GitHub):
    TWILIO_ACCOUNT_SID, TWILIO_AUTH_TOKEN, TWILIO_FROM_NUMBER,
    FAIR_DEMO_RECIPIENT (the only number it can ring),
    FAIR_CALL_KEY (team access code, 16+ characters)

Safety checks: fixed number, access code, one call every 2 minutes,
only accepts requests from this page, only runs on this laptop (127.0.0.1),
and only serves the dashboard files (not .env or this script).
"""

import hmac
import os
import re
import threading
import time
from pathlib import Path

from dotenv import load_dotenv
from flask import Flask, abort, jsonify, request, send_from_directory

PROJECT_FOLDER = Path(__file__).parent
ALLOWED_FOLDERS = {"css", "js", "images"}   # anything else gets a 404

load_dotenv(PROJECT_FOLDER / ".env")
app = Flask(__name__, static_folder=None)   # don't serve every file in the folder

CALL_COOLDOWN_SECONDS = 120
call_lock = threading.Lock()   # stops two clicks at once both getting through
last_call_at = float("-inf")   # "never", so the first call is never blocked


def load_settings():
    """Reads the .env settings. ready is only True if everything is filled in properly."""
    names = ["TWILIO_ACCOUNT_SID", "TWILIO_AUTH_TOKEN", "TWILIO_FROM_NUMBER",
             "FAIR_DEMO_RECIPIENT", "FAIR_CALL_KEY"]
    settings = {name: os.getenv(name, "").strip() for name in names}

    phone_format = re.compile(r"\+[1-9]\d{7,14}\Z")   # e.g. +447123456789
    ready = (
        all(settings.values())
        and len(settings["FAIR_CALL_KEY"]) >= 16
        and bool(phone_format.fullmatch(settings["FAIR_DEMO_RECIPIENT"]))
        and bool(phone_format.fullmatch(settings["TWILIO_FROM_NUMBER"]))
    )
    return settings, ready


# ---------- the dashboard files ----------
@app.get("/")
def home():
    return send_from_directory(PROJECT_FOLDER, "index.html")


@app.get("/<folder>/<path:filename>")
def dashboard_files(folder, filename):
    if folder not in ALLOWED_FOLDERS:
        abort(404)
    return send_from_directory(PROJECT_FOLDER / folder, filename)   # also blocks ../ tricks


# ---------- the call API (used by js/next-of-kin.js) ----------
@app.get("/api/call-service")
def call_service_status():
    """Is calling set up? Only sends back the last 4 digits of the number."""
    settings, ready = load_settings()
    number = settings["FAIR_DEMO_RECIPIENT"]
    return jsonify({"ready": ready, "recipient_masked": "••••" + number[-4:] if ready else None})


@app.post("/api/emergency-call")
def make_call():
    global last_call_at
    settings, ready = load_settings()

    if not ready:
        return jsonify({"error": "Calling isn't set up - check the .env file"}), 503

    # compare_digest is a safer way of comparing passwords
    typed_code = request.headers.get("X-FAIR-Call-Key", "")
    if not hmac.compare_digest(typed_code.encode(), settings["FAIR_CALL_KEY"].encode()):
        return jsonify({"error": "Wrong access code"}), 403

    # only accept requests from our own page
    origin = request.headers.get("Origin")
    if origin and origin.rstrip("/") != request.host_url.rstrip("/"):
        return jsonify({"error": "Request came from the wrong website"}), 403

    with call_lock:
        now = time.monotonic()
        if now - last_call_at < CALL_COOLDOWN_SECONDS:
            wait = int(CALL_COOLDOWN_SECONDS - (now - last_call_at))
            return jsonify({"error": f"Please wait {wait} seconds before calling again"}), 429
        last_call_at = now   # set before calling so a double click can't sneak in

    try:
        from twilio.rest import Client
        client = Client(settings["TWILIO_ACCOUNT_SID"], settings["TWILIO_AUTH_TOKEN"])
        call = client.calls.create(
            from_=settings["TWILIO_FROM_NUMBER"],
            to=settings["FAIR_DEMO_RECIPIENT"],
            # trial accounts can only play Twilio's sample message
            url="https://webhooks.twilio.com/v1/Voice/Template/voice_text_to_speech",
        )
    except Exception:
        with call_lock:
               last_call_at = float("-inf")  # call failed, so let them try again
        app.logger.exception("Twilio rejected the call")
        return jsonify({"error": "Twilio rejected the call - see the VS Code terminal"}), 502

    # accepted doesn't mean anyone answered
    return jsonify({"accepted": True, "provider_status": str(call.status)})


if __name__ == "__main__":
    settings, ready = load_settings()
    print("F.A.I.R. dashboard + call server: http://127.0.0.1:5000")
    print("Twilio calling:", "READY" if ready else "NOT SET UP (check .env) - dashboard still works")
    app.run(host="127.0.0.1", port=5000, debug=False, use_reloader=False)
