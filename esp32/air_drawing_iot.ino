/*
 * Air Drawing IoT Control — ESP32 Firmware
 * ──────────────────────────────────────────
 * Connects to WiFi, starts an HTTP server, and controls GPIO pins
 * (LED, fan relay, buzzer) in response to commands from the Flask backend.
 *
 * Board:   ESP32 Dev Module (any variant with WiFi)
 * IDE:     Arduino IDE 2.x  or  PlatformIO
 * Library: Built-in WiFi.h + WebServer.h (no extra installs needed)
 *
 * Wiring:
 *   GPIO 26  →  LED anode (via 220Ω resistor to GND)          — Device 1: Light
 *   GPIO 27  →  Relay IN  (relay drives fan motor / LED strip)  — Device 2: Fan
 *   GPIO 25  →  Buzzer +  (passive buzzer to GND)               — Feedback
 *   3.3V/GND → power all modules
 */

#include <WiFi.h>
#include <WebServer.h>

// ════════════════════════════════════════════════════════
//  CONFIG  — edit these
// ════════════════════════════════════════════════════════
const char* SSID     = "YOUR_WIFI_SSID";
const char* PASSWORD = "YOUR_WIFI_PASSWORD";

// ── GPIO pin assignments ──────────────────────────────────
#define PIN_LED    26   // Device 1 — Light (LED or relay)
#define PIN_FAN    27   // Device 2 — Fan   (relay module)
#define PIN_BUZZER 25   // Passive buzzer for feedback tones

// ════════════════════════════════════════════════════════
//  DEVICE REGISTRY
//  Add new devices by adding entries to this struct array
// ════════════════════════════════════════════════════════
struct Device {
  int         id;
  const char* name;
  int         pin;
  bool        state;
};

Device devices[] = {
  { 1, "Light", PIN_LED, false },
  { 2, "Fan",   PIN_FAN, false },
  // { 3, "AC",  PIN_AC,  false },   // add more here
};
const int DEVICE_COUNT = sizeof(devices) / sizeof(devices[0]);

// ════════════════════════════════════════════════════════
//  HTTP SERVER
// ════════════════════════════════════════════════════════
WebServer server(80);

// ════════════════════════════════════════════════════════
//  BUZZER HELPERS
// ════════════════════════════════════════════════════════
void beep(int freq, int durationMs) {
  tone(PIN_BUZZER, freq, durationMs);
  delay(durationMs + 30);
  noTone(PIN_BUZZER);
}

void beepOn()  { beep(880, 120); }   // high pitch = ON
void beepOff() { beep(440, 120); }   // low  pitch = OFF
void beepBoot() {
  beep(440, 80); delay(40);
  beep(660, 80); delay(40);
  beep(880, 120);
}

// ════════════════════════════════════════════════════════
//  DEVICE CONTROL
// ════════════════════════════════════════════════════════
Device* findDevice(int id) {
  for (int i = 0; i < DEVICE_COUNT; i++)
    if (devices[i].id == id) return &devices[i];
  return nullptr;
}

void setDevice(int id, bool on) {
  Device* d = findDevice(id);
  if (!d) return;
  d->state = on;
  digitalWrite(d->pin, on ? HIGH : LOW);
  Serial.printf("[GPIO] Device %d (%s) → %s (pin %d)\n",
                id, d->name, on ? "ON" : "OFF", d->pin);
  on ? beepOn() : beepOff();
}

// ════════════════════════════════════════════════════════
//  JSON HELPERS
// ════════════════════════════════════════════════════════
String deviceStatusJson() {
  String j = "{";
  for (int i = 0; i < DEVICE_COUNT; i++) {
    if (i) j += ",";
    j += "\"" + String(devices[i].id) + "\":{"
         "\"name\":\"" + devices[i].name + "\","
         "\"state\":\"" + (devices[i].state ? "on" : "off") + "\","
         "\"pin\":"     + devices[i].pin + "}";
  }
  j += "}";
  return j;
}

void sendJson(int code, const String& body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "application/json", body);
}

// ════════════════════════════════════════════════════════
//  ROUTE REGISTRATION HELPER
//  ─── Register ON/OFF for any device in one call ───────
// ════════════════════════════════════════════════════════
void registerDeviceRoutes(int id) {
  // /device/<id>/on
  String pathOn  = "/device/" + String(id) + "/on";
  String pathOff = "/device/" + String(id) + "/off";

  server.on(pathOn.c_str(),  HTTP_GET, [id]() {
    setDevice(id, true);
    sendJson(200, "{\"device\":" + String(id) + ",\"state\":\"on\"}");
  });

  server.on(pathOff.c_str(), HTTP_GET, [id]() {
    setDevice(id, false);
    sendJson(200, "{\"device\":" + String(id) + ",\"state\":\"off\"}");
  });
}

// ════════════════════════════════════════════════════════
//  SETUP
// ════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  Serial.println("\n[BOOT] Air Drawing IoT — ESP32 Firmware");

  // Init all device pins
  for (int i = 0; i < DEVICE_COUNT; i++) {
    pinMode(devices[i].pin, OUTPUT);
    digitalWrite(devices[i].pin, LOW);
    Serial.printf("[INIT] Device %d pin %d → OUTPUT LOW\n",
                  devices[i].id, devices[i].pin);
  }
  pinMode(PIN_BUZZER, OUTPUT);

  // Connect WiFi
  WiFi.begin(SSID, PASSWORD);
  Serial.print("[WiFi] Connecting");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500); Serial.print("."); attempts++;
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\n[ERROR] WiFi failed — restarting");
    delay(2000); ESP.restart();
  }
  Serial.printf("\n[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());

  // Register device ON/OFF routes for all devices
  for (int i = 0; i < DEVICE_COUNT; i++) {
    registerDeviceRoutes(devices[i].id);
  }

  // /status — returns all device states
  server.on("/status", HTTP_GET, []() {
    String body = "{\"ip\":\"" + WiFi.localIP().toString() + "\","
                  "\"rssi\":" + WiFi.RSSI() + ","
                  "\"devices\":" + deviceStatusJson() + "}";
    sendJson(200, body);
  });

  // /reset — turn everything off
  server.on("/reset", HTTP_GET, []() {
    for (int i = 0; i < DEVICE_COUNT; i++) setDevice(devices[i].id, false);
    sendJson(200, "{\"status\":\"all off\"}");
  });

  // CORS preflight
  server.on("/", HTTP_OPTIONS, []() {
    server.sendHeader("Access-Control-Allow-Origin",  "*");
    server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    server.send(204);
  });

  // 404 fallback
  server.onNotFound([]() {
    sendJson(404, "{\"error\":\"not found\",\"path\":\"" +
             server.uri() + "\"}");
  });

  server.begin();
  Serial.println("[HTTP] Server started on port 80");
  Serial.printf("[HTTP] Routes: /device/<id>/on|off, /status, /reset\n");

  beepBoot();
}

// ════════════════════════════════════════════════════════
//  LOOP
// ════════════════════════════════════════════════════════
void loop() {
  server.handleClient();

  // Reconnect WiFi if dropped
  static unsigned long lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 10000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[WiFi] Reconnecting…");
      WiFi.reconnect();
    }
  }
}
