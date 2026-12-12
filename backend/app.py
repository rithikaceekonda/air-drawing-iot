"""
Air Drawing IoT Control — Flask Backend
────────────────────────────────────────
Receives gesture/shape commands from the browser frontend and relays
them to an ESP32 (or simulates them in demo mode).

Run:
    pip install flask flask-cors requests
    python app.py

Environment variables (optional):
    ESP32_IP      — IP of the ESP32 on your LAN (default: 192.168.1.100)
    PORT          — port to run Flask on (default: 5000)
    DEMO_MODE     — set to "1" to skip real ESP32 calls (default: 0)
"""

import os
import threading
import time
import requests
from datetime import datetime
from flask import Flask, request, jsonify
from flask_cors import CORS

# ════════════════════════════════════════════════════════
#  CONFIG
# ════════════════════════════════════════════════════════
ESP32_IP   = os.getenv("ESP32_IP",   "192.168.1.100")
ESP32_URL  = f"http://{ESP32_IP}"
PORT       = int(os.getenv("PORT",   "5000"))
DEMO_MODE  = os.getenv("DEMO_MODE",  "0") == "1"

app = Flask(__name__)
CORS(app, resources={r"/*": {"origins": "*"}})

# ════════════════════════════════════════════════════════
#  DEVICE REGISTRY
#  ─── Add new devices here only ────────────────────────
# ════════════════════════════════════════════════════════
DEVICES = {
    1: {"name": "Light",  "pin": 26, "state": False},
    2: {"name": "Fan",    "pin": 27, "state": False},
    # 3: {"name": "AC",   "pin": 14, "state": False},  # example: add device 3
}

# ════════════════════════════════════════════════════════
#  COMMAND → ESP32 ROUTE MAP
#  ─── Add new commands here only ───────────────────────
# ════════════════════════════════════════════════════════
COMMAND_MAP = {
    "light_on":  {"device_id": 1, "action": "on",  "esp32_path": "/device/1/on"},
    "light_off": {"device_id": 1, "action": "off", "esp32_path": "/device/1/off"},
    "fan_on":    {"device_id": 2, "action": "on",  "esp32_path": "/device/2/on"},
    "fan_off":   {"device_id": 2, "action": "off", "esp32_path": "/device/2/off"},
    # "ac_on":  {"device_id": 3, "action": "on",  "esp32_path": "/device/3/on"},
    # "ac_off": {"device_id": 3, "action": "off", "esp32_path": "/device/3/off"},
}

# ════════════════════════════════════════════════════════
#  IN-MEMORY LOG  (last 100 events)
# ════════════════════════════════════════════════════════
event_log  = []
log_lock   = threading.Lock()

def add_log(level: str, message: str):
    entry = {
        "ts":      datetime.utcnow().isoformat() + "Z",
        "level":   level,
        "message": message,
    }
    with log_lock:
        event_log.insert(0, entry)
        if len(event_log) > 100:
            event_log.pop()
    print(f"[{level.upper()}] {message}")

# ════════════════════════════════════════════════════════
#  ESP32 RELAY  (non-blocking)
# ════════════════════════════════════════════════════════
def relay_to_esp32(path: str):
    """Fire-and-forget GET to ESP32. Runs in background thread."""
    def _call():
        if DEMO_MODE:
            add_log("info", f"[DEMO] would call {ESP32_URL}{path}")
            return
        try:
            resp = requests.get(ESP32_URL + path, timeout=3)
            add_log("info", f"ESP32 {path} → {resp.status_code}")
        except requests.exceptions.ConnectionError:
            add_log("warn", f"ESP32 unreachable at {ESP32_URL}{path}")
        except Exception as e:
            add_log("error", f"ESP32 error: {e}")

    threading.Thread(target=_call, daemon=True).start()

# ════════════════════════════════════════════════════════
#  ROUTES
# ════════════════════════════════════════════════════════

@app.route("/command", methods=["POST"])
def handle_command():
    """
    Accepts: { "command": "light_on" }
    Returns: { "status": "ok", "command": "...", "devices": {...} }
    """
    data = request.get_json(force=True, silent=True) or {}
    cmd  = data.get("command", "").strip()

    if cmd not in COMMAND_MAP:
        add_log("warn", f"Unknown command: {cmd!r}")
        return jsonify({"error": f"unknown command '{cmd}'",
                        "valid": list(COMMAND_MAP.keys())}), 400

    mapping   = COMMAND_MAP[cmd]
    device_id = mapping["device_id"]
    action    = mapping["action"]

    # Update in-memory state
    if device_id in DEVICES:
        DEVICES[device_id]["state"] = (action == "on")

    add_log("info", f"Command received: {cmd} → device {device_id} {action.upper()}")

    # Relay to ESP32
    relay_to_esp32(mapping["esp32_path"])

    return jsonify({
        "status":  "ok",
        "command": cmd,
        "devices": _device_snapshot(),
    })


@app.route("/status", methods=["GET"])
def get_status():
    """Returns current state of all registered devices."""
    return jsonify({
        "devices":   _device_snapshot(),
        "esp32_ip":  ESP32_IP,
        "demo_mode": DEMO_MODE,
        "uptime_s":  round(time.time() - START_TIME, 1),
    })


@app.route("/devices", methods=["GET"])
def list_devices():
    """Lists all registered devices and their available commands."""
    result = []
    for did, dev in DEVICES.items():
        cmds = [k for k, v in COMMAND_MAP.items() if v["device_id"] == did]
        result.append({
            "id":       did,
            "name":     dev["name"],
            "pin":      dev["pin"],
            "state":    "on" if dev["state"] else "off",
            "commands": cmds,
        })
    return jsonify({"devices": result})


@app.route("/log", methods=["GET"])
def get_log():
    """Returns last 50 log entries."""
    with log_lock:
        return jsonify({"log": event_log[:50]})


@app.route("/reset", methods=["POST"])
def reset_all():
    """Turns off all devices."""
    for did in DEVICES:
        DEVICES[did]["state"] = False
    relay_to_esp32("/reset")
    add_log("info", "All devices reset to OFF")
    return jsonify({"status": "ok", "message": "all devices off"})


# ════════════════════════════════════════════════════════
#  HELPERS
# ════════════════════════════════════════════════════════
def _device_snapshot():
    return {
        str(did): {
            "name":  dev["name"],
            "state": "on" if dev["state"] else "off",
        }
        for did, dev in DEVICES.items()
    }


# ════════════════════════════════════════════════════════
#  MAIN
# ════════════════════════════════════════════════════════
START_TIME = time.time()

if __name__ == "__main__":
    mode = "DEMO" if DEMO_MODE else f"LIVE → ESP32 @ {ESP32_IP}"
    add_log("info", f"Starting Flask server — mode: {mode}")
    app.run(host="0.0.0.0", port=PORT, debug=False, threaded=True)
