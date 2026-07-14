#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

const char *AP_SSID = "ESP32-PWM";
const char *AP_PASSWORD = "12345678"; // min 8 chars, or set to NULL for open network

const int NUM_CHANNELS = 3;
const int SERVO_PINS[NUM_CHANNELS] = {25, 26, 27};

const int PWM_FREQ_HZ = 50;    // standard servo frame rate (20 ms period)
const int PWM_RES_BITS = 16;   // 65536 steps per period -> ~0.3 us resolution

const int MIN_PULSE_US = 1000; // 0 degrees (adjust to your servo, often 500)
const int MAX_PULSE_US = 2000; // 180 degrees (often 2500)

WebServer server(80);
int currentAngle[NUM_CHANNELS] = {90, 90, 90};

const char INDEX_HTML[] PROGMEM = R"html(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32 PWM</title>
<style>
  body { font-family: sans-serif; max-width: 420px; margin: 40px auto; padding: 0 16px; text-align: center; }
  h1 { font-size: 1.3em; }
  .channel { margin: 28px 0; padding: 16px; border: 1px solid #ddd; border-radius: 12px; }
  .channel h2 { font-size: 1em; margin: 0 0 8px; color: #555; }
  input[type=range] { width: 100%; height: 40px; }
  .value { font-size: 2em; margin: 8px 0; }
  .us { color: #888; margin: 4px 0 0; }
</style>
</head>
<body>
<h1>Servo PWM</h1>
<div id="channels"></div>
<script>
const PINS = [25, 26, 27];
const state = PINS.map(() => ({ pending: false, lastSent: -1, value: 90 }));

const root = document.getElementById('channels');
PINS.forEach((pin, ch) => {
  const div = document.createElement('div');
  div.className = 'channel';
  div.innerHTML =
    '<h2>Channel ' + (ch + 1) + ' &mdash; GPIO ' + pin + '</h2>' +
    '<div class="value"><span id="angle' + ch + '">90</span>&deg;</div>' +
    '<input type="range" id="slider' + ch + '" min="0" max="180" value="90">' +
    '<p class="us"><span id="us' + ch + '">1500</span> &micro;s</p>';
  root.appendChild(div);

  const slider = div.querySelector('input');
  slider.addEventListener('input', () => {
    state[ch].value = slider.value;
    document.getElementById('angle' + ch).textContent = slider.value;
    document.getElementById('us' + ch).textContent = 1000 + Math.round(slider.value * 1000 / 180);
    send(ch);
  });
});

function send(ch) {
  const s = state[ch];
  if (s.value == s.lastSent || s.pending) return;
  s.pending = true;
  const v = s.value;
  fetch('/set?ch=' + ch + '&angle=' + v)
    .then(() => { s.lastSent = v; s.pending = false; send(ch); })
    .catch(() => { s.pending = false; });
}
</script>
</body>
</html>
)html";

// Convert a pulse width in microseconds to a LEDC duty value.
// Period at 50 Hz is 20000 us, full scale is (2^16 - 1).
uint32_t pulseUsToDuty(uint32_t us) {
  return (uint64_t)us * ((1 << PWM_RES_BITS) - 1) / 20000;
}

void writeServoAngle(int ch, int angle) {
  angle = constrain(angle, 0, 180);
  currentAngle[ch] = angle;
  uint32_t us = map(angle, 0, 180, MIN_PULSE_US, MAX_PULSE_US);
  ledcWrite(SERVO_PINS[ch], pulseUsToDuty(us));
}

void handleRoot() {
  server.send(200, "text/html", INDEX_HTML);
}

void handleSet() {
  if (!server.hasArg("ch") || !server.hasArg("angle")) {
    server.send(400, "text/plain", "missing ch or angle");
    return;
  }
  int ch = server.arg("ch").toInt();
  if (ch < 0 || ch >= NUM_CHANNELS) {
    server.send(400, "text/plain", "bad channel");
    return;
  }
  writeServoAngle(ch, server.arg("angle").toInt());
  Serial.printf("ch %d (GPIO %d) angle: %d\n", ch, SERVO_PINS[ch], currentAngle[ch]);
  server.send(200, "text/plain", String(currentAngle[ch]));
}

void setup() {
  Serial.begin(115200);

  for (int ch = 0; ch < NUM_CHANNELS; ch++) {
    ledcAttach(SERVO_PINS[ch], PWM_FREQ_HZ, PWM_RES_BITS);
    writeServoAngle(ch, 90); // start centered
  }

  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.printf("AP started: %s\n", AP_SSID);
  Serial.print("Open http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.begin();
}

void loop() {
  server.handleClient();
}
