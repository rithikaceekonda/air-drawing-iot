# Air Drawing Based Smart Device Control System

Touchless IoT control using hand gestures and air-drawn shapes.
Draw a circle → light ON. Draw a line → light OFF. Fist → fan OFF. Two fingers → fan ON.

---

## Project Structure

```
air-drawing-iot/
├── frontend/
│   └── index.html          ← Open in browser (no build step needed)
├── backend/
│   ├── app.py              ← Flask server (Python 3.9+)
│   └── requirements.txt
├── esp32/
│   └── air_drawing_iot.ino ← Flash to ESP32 via Arduino IDE
└── README.md
```

---

## Quick Start

### 1 — Flash the ESP32

1. Open `esp32/air_drawing_iot.ino` in Arduino IDE 2.x
2. Edit the two lines at the top:
   ```cpp
   const char* SSID     = "YOUR_WIFI_SSID";
   const char* PASSWORD = "YOUR_WIFI_PASSWORD";
   ```
3. Select board: **ESP32 Dev Module**
4. Upload. Open Serial Monitor (115200 baud) and note the printed IP address.

Wiring:
| ESP32 GPIO | Component |
|---|---|
| 26 | LED anode (+ 220Ω resistor to GND) |
| 27 | Relay IN (drives fan motor) |
| 25 | Passive buzzer (+) |
| GND | All negatives |

---

### 2 — Start the Flask backend

```bash
cd backend
pip install -r requirements.txt

# Set the ESP32 IP you noted above
export ESP32_IP=192.168.1.42   # Linux/macOS
set    ESP32_IP=192.168.1.42   # Windows CMD

python app.py
```

The server starts on `http://localhost:5000`.

**Demo mode** (no ESP32 needed — commands are simulated):
```bash
DEMO_MODE=1 python app.py
```

---

### 3 — Open the frontend

Open `frontend/index.html` directly in Chrome or Edge (not Firefox — MediaPipe requires it).

> If you see CORS errors, serve it with:
> ```bash
> cd frontend
> python -m http.server 8080
> # then open http://localhost:8080
> ```

Allow camera access when prompted.

---

## Gesture / Shape Reference

| What you do | Command sent | Device | Action |
|---|---|---|---|
| Draw ⭕ circle with index finger | `light_on`  | LED (Device 1) | ON  |
| Draw ➡ straight line             | `light_off` | LED (Device 1) | OFF |
| Hold ✌ two fingers up (1 sec)   | `fan_on`    | Fan (Device 2) | ON  |
| Hold ✊ fist (1 sec)             | `fan_off`   | Fan (Device 2) | OFF |

**Drawing tip:** Use only your **index finger** extended, all other fingers curled. Move your hand slowly and deliberately. Withdraw your hand from the camera frame to trigger recognition.

---

## Adding a New Device

**Step 1 — ESP32 firmware** (`air_drawing_iot.ino`):
```cpp
// Add a pin define
#define PIN_AC 14

// Add to devices array
Device devices[] = {
  { 1, "Light", PIN_LED, false },
  { 2, "Fan",   PIN_FAN, false },
  { 3, "AC",    PIN_AC,  false },  // ← new
};
```

**Step 2 — Flask backend** (`app.py`):
```python
DEVICES[3] = {"name": "AC", "pin": 14, "state": False}

COMMAND_MAP["ac_on"]  = {"device_id": 3, "action": "on",  "esp32_path": "/device/3/on"}
COMMAND_MAP["ac_off"] = {"device_id": 3, "action": "off", "esp32_path": "/device/3/off"}
```

**Step 3 — Frontend JS** (`index.html`, CONFIG section):
```js
CMD_MAP['three-finger'] = { command:'ac_on',  label:'AC ON',  color:'#22c55e', device:3 };
// then in classifyGesture(): add 'three-finger' detection logic
```

That's it. No other code changes needed.

---

## Backend API Reference

| Method | Path | Description |
|---|---|---|
| POST | `/command` | Send a command `{"command":"light_on"}` |
| GET  | `/status`  | Get all device states |
| GET  | `/devices` | List registered devices + their commands |
| GET  | `/log`     | Last 50 log entries |
| POST | `/reset`   | Turn all devices OFF |

---

## Troubleshooting

| Problem | Fix |
|---|---|
| Camera not starting | Use Chrome/Edge; allow camera permission in browser settings |
| No hand detected | Ensure good lighting; keep hand 40–80 cm from camera |
| Shape not recognized | Draw slowly; make circle fully closed; line should be straight |
| Backend unreachable | Check Flask is running; check CORS; status panel shows "offline" |
| ESP32 not responding | Confirm IP via Serial Monitor; both devices on same WiFi network |
| Buzzer makes no sound | Check GPIO 25 wiring; passive buzzer needs `tone()` (not `analogWrite`) |

---

## System Requirements

- **Browser:** Chrome 90+ or Edge 90+ (WebRTC + WebAssembly required)
- **Python:** 3.9+
- **Hardware:** ESP32 (any variant with WiFi), LEDs, relay module, passive buzzer
- **Network:** All devices on the same WiFi LAN

---

## Real-World Applications

- **Hospitals / Labs** — touchless control in sterile environments
- **Smart home** — gesture panel mounted near entrance
- **Accessibility** — hands-free room control for limited mobility
- **Industrial** — machine control without physical contact
