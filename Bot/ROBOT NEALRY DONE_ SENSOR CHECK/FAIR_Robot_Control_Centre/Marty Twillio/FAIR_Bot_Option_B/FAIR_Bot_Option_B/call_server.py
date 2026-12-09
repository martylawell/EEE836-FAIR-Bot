"""Optional LOCAL demo call server for F.A.I.R. Robot.

Runs the existing HTML and, when configured, places an outbound Twilio
voice call to ONE pre-approved group-member number. This is a coursework
prototype, not an emergency services system, a public alerting service,
or a two-way browser-to-phone voice connection.

Install: python -m pip install flask twilio python-dotenv
Start:   python call_server.py
Open:    http://127.0.0.1:5000

Create a private .env file beside call_server.py from .env.example.
 Never commit .env or its values to GitHub.
 Required keys: TWILIO_ACCOUNT_SID, TWILIO_AUTH_TOKEN,
 TWILIO_FROM_NUMBER, FAIR_DEMO_RECIPIENT, FAIR_CALL_KEY

No credentials or destination number should be committed to GitHub.
"""
import hmac
import os
import re
import threading
import time
from pathlib import Path

from flask import Flask, jsonify, request, send_file
from dotenv import load_dotenv

# Load secrets from the local .env file (excluded from GitHub).
load_dotenv(Path(__file__).with_name(".env"))

app = Flask(__name__, static_folder=str(Path(__file__).parent), static_url_path="")
call_lock = threading.Lock()
last_call_at = 0.0
CALL_COOLDOWN_SECONDS = 120


def settings():
    names = ["TWILIO_ACCOUNT_SID", "TWILIO_AUTH_TOKEN", "TWILIO_FROM_NUMBER",
             "FAIR_DEMO_RECIPIENT", "FAIR_CALL_KEY"]
    cfg = {n: os.getenv(n, "").strip() for n in names}
    recipient = cfg["FAIR_DEMO_RECIPIENT"]
    from_num = cfg["TWILIO_FROM_NUMBER"]
    e164 = re.compile(r"\+[1-9]\d{7,14}\Z")
    enabled = all(cfg.values()) and len(cfg["FAIR_CALL_KEY"]) >= 16
    enabled = enabled and bool(e164.fullmatch(recipient) and e164.fullmatch(from_num))
    # Only the owner/admin controls the approved destination (never the browser).
    return cfg, enabled


@app.get("/")
def home():
    return send_file(Path(__file__).parent / "index.html")


@app.get("/api/call-service")
def call_service():
    cfg, enabled = settings()
    dest = cfg["FAIR_DEMO_RECIPIENT"]
    return jsonify({
        "ready": enabled,
        "recipient_masked": "••••" + dest[-4:] if enabled else None,
        "mode": "preapproved_test_contact_only",
    })


@app.post("/api/emergency-call")
def request_demo_call():
    global last_call_at
    cfg, enabled = settings()
    if not enabled:
        return jsonify({"error": "Demo call provider not configured"}), 503

    # Private team access code is supplied at click time, never embedded in HTML.
    supplied_code = request.headers.get("X-FAIR-Call-Key", "")
    if not hmac.compare_digest(supplied_code, cfg["FAIR_CALL_KEY"]):
        return jsonify({"error": "Incorrect team access code"}), 403

    # Avoid accepting cross-site requests that could trigger unwanted calls.
    origin = request.headers.get("Origin")
    if origin and origin.rstrip("/") != request.host_url.rstrip("/"):
        return jsonify({"error": "Incorrect request origin"}), 403

    with call_lock:
        now = time.monotonic()
        if now - last_call_at < CALL_COOLDOWN_SECONDS:
            return jsonify({"error": "Please wait before making another test call"}), 429
        last_call_at = now  # reserve the slot before calling the provider

    try:
        from twilio.rest import Client
        client = Client(cfg["TWILIO_ACCOUNT_SID"], cfg["TWILIO_AUTH_TOKEN"])
        # Trial Voice API permits sample instruction URLs, not inline TwiML.
        # This template plays Twilio's example speech, not our custom alert.
        call = client.calls.create(
            from_=cfg["TWILIO_FROM_NUMBER"],
            to=cfg["FAIR_DEMO_RECIPIENT"],
            url="https://webhooks.twilio.com/v1/Voice/Template/voice_text_to_speech",
        )
    except Exception:
        with call_lock:
            last_call_at = 0.0  # allow retry if the provider outright failed
        app.logger.exception("Provider rejected demo call")
        return jsonify({"error": "Call provider rejected request; check server logs"}), 502

    # Provider acceptance is not proof that the recipient answered.
    return jsonify({"accepted": True, "provider_status": str(call.status)})


if __name__ == "__main__":
    # Localhost-only by default; not meant to be published to the internet.
    app.run(host="127.0.0.1", port=5000, debug=False, use_reloader=False)
