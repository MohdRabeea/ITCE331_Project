#include "Comm.h"
#include <Network.h>   // Arduino-ESP32 3.x: WiFi depends on the Network library
#include <WiFi.h>
#include <WebServer.h>
#include <ctype.h>
#include <string.h>
#include "Events.h"
#include "Motion.h"     // motionSetManual(), motionStateName(), DEBUG
#include "LineSensor.h" // readPattern() for the test page
#include "Safety.h"     // obstacle flag, lastDistanceCm
#include "Delivery.h"   // deliveryPost(), deliveryGetStatus()
#include "RobotLog.h"

// Wi-Fi access point and web server: the website API, the test page and the log (see Comm.h).

// Demo access point credentials (open-source default: change them before using the robot anywhere else)
const char *AP_SSID = "Mecanum_Robot";
const char *AP_PASSWORD = "12345678";

// ---------- Task configuration ----------
const UBaseType_t COMM_PRIORITY = 1;
const BaseType_t COMM_CORE = 0;
const uint32_t COMM_STACK = 8192;
TaskHandle_t commTaskHandle;

static WebServer server(80);
static char logCopy[LOG_BUF_BYTES + 1];  // only the Comm task uses it
static WebLists listCopy;                // only the Comm task uses it

// ---------- Built-in test page (from the Final sketch, plus "At station") ----------
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Robot test</title>
<style>
  body { font-family: Arial, sans-serif; background: #121212; color: #eee; margin: 10px; }
  .row { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 8px; }
  button { flex: 1; min-width: 60px; padding: 14px 6px; font-size: 18px; font-weight: bold; border: none; border-radius: 8px; color: #fff; background: #37474f; }
  .run { background: #2e7d32; } .test { background: #1565c0; } .stop { background: #c62828; font-size: 22px; }
  #st { background: #1e1e1e; padding: 8px; border-radius: 8px; font-size: 14px; margin-bottom: 8px; }
  .joy { display: flex; justify-content: space-around; align-items: center; margin-bottom: 8px; }
  .stick { position: relative; width: 150px; height: 150px; border-radius: 50%; background: #263238; touch-action: none; user-select: none; }
  .knob { position: absolute; width: 56px; height: 56px; margin: -28px 0 0 -28px; left: 50%; top: 50%; border-radius: 50%; background: #90a4ae; pointer-events: none; }
  .lbl { text-align: center; font-size: 12px; color: #aaa; }
  #log { background: #000; color: #9f9; font-size: 11px; height: 55vh; overflow-y: scroll; white-space: pre-wrap; padding: 6px; border-radius: 8px; margin: 0; }
</style>
</head>
<body>
  <div class="row"><button class="stop" onclick="c('X')">STOP (X)</button></div>
  <div class="row">
    <button onclick="c('P')">Pause</button><button onclick="c('Q')">Resume</button>
    <button onclick="c('K')">Cancel</button><button onclick="c('O')">Unlock</button>
    <button class="run" onclick="c('H')">At station</button>
  </div>
  <div class="row">
    <button class="run" onclick="d('A')">A</button><button class="run" onclick="d('B')">B</button>
    <button class="run" onclick="d('C')">C</button><button class="test" onclick="c('F')">F</button>
    <input id="pin" size="5" maxlength="4" placeholder="PIN" inputmode="numeric" title="Receiver PIN for A/B/C (empty = no keypad step)">
  </div>
  <div class="row">
    <button class="test" onclick="c('L')">L</button><button class="test" onclick="c('R')">R</button>
    <button class="test" onclick="c('U')">U</button><button onclick="c('W')">W</button>
    <button onclick="c('D')">D</button><button onclick="clr()">Clear</button><button onclick="save()">Save</button>
    <button onclick="if (confirm('Restart the robot?')) { fetch('/reset').catch(() => {}); since = 0; clr(); }">Reset</button>
  </div>
  <div class="joy">
    <div><div class="stick" id="mv"><div class="knob"></div></div><div class="lbl">move (W A S D)</div></div>
    <div class="lbl">speed <span id="spv">110</span><br><input type="range" id="spd" min="60" max="200" value="110"></div>
    <div><div class="stick" id="rt"><div class="knob"></div></div><div class="lbl">rotate (Q E)</div></div>
  </div>
  <div id="st">connecting...</div>
  <pre id="log"></pre>
<script>
let since = 0;
const logEl = document.getElementById('log'), st = document.getElementById('st');
function c(x) { fetch('/cmd?c=' + x).catch(() => {}); }
function d(x) { const p = document.getElementById('pin').value.trim(); fetch('/cmd?c=' + x + (p ? '&pin=' + p : '')).catch(() => {}); }
function clr() { logEl.textContent = ''; }
function save() {  // download everything this page has received (more than the robot's buffer keeps)
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([logEl.textContent], { type: 'text/plain' }));
  a.download = 'robot-log-' + new Date().toISOString().slice(11, 19).replace(/:/g, '') + '.txt';
  a.click();
}
async function poll() {
  try {
    const s = await (await fetch('/status?peek=1', { cache: 'no-store' })).json();
    st.textContent = `website: ${s.state} | room ${s.room ?? '-'} | junction ${s.lastJunction} | ` +
      `${s.locked ? 'locked' : 'unlocked'} | item ${s.item ? 'inside' : 'empty'} || ` +
      `${s.obstacle ? 'OBSTACLE' : 'path clear'} (${s.distanceCm} cm) || ` +
      `delivery: ${s.detail}${s.paused ? ' (paused)' : ''} | motion: ${s.motion} | event ${s.event}/${s.routeLen} | sensors ${s.pattern} | debug ${s.debug ? 'on' : 'off'}`;
    const t = await (await fetch('/log?since=' + since, { cache: 'no-store' })).text();
    const nl = t.indexOf('\n');
    since = parseInt(t.substring(5, nl));
    const body = t.substring(nl + 1);
    if (body.length) {
      const atBottom = logEl.scrollTop + logEl.clientHeight >= logEl.scrollHeight - 20;
      logEl.textContent += body;
      if (logEl.textContent.length > 200000) logEl.textContent = logEl.textContent.slice(-100000);
      if (atBottom) logEl.scrollTop = logEl.scrollHeight;
    }
  } catch (e) { st.textContent = 'no connection to the robot'; }
  setTimeout(poll, 300);
}
poll();

// ---------- Joystick (manual drive). Space = stop (X). ----------
const spd = document.getElementById('spd');
spd.oninput = () => { document.getElementById('spv').textContent = spd.value; };
const mv = { f: 0, s: 0, t: 0 }, keys = {};
function stick(id, cb) {
  const el = document.getElementById(id), knob = el.firstElementChild;
  let pid = null;
  function set(e) {
    const r = el.getBoundingClientRect();
    let x = (e.clientX - r.left) / r.width * 2 - 1, y = (e.clientY - r.top) / r.height * 2 - 1;
    const m = Math.hypot(x, y);
    if (m > 1) { x /= m; y /= m; }
    knob.style.left = (50 + x * 50) + '%'; knob.style.top = (50 + y * 50) + '%';
    cb(x, -y);
  }
  el.addEventListener('pointerdown', e => { pid = e.pointerId; el.setPointerCapture(pid); set(e); });
  el.addEventListener('pointermove', e => { if (e.pointerId === pid) set(e); });
  const up = e => { if (e.pointerId !== pid) return; pid = null; knob.style.left = '50%'; knob.style.top = '50%'; cb(0, 0); };
  el.addEventListener('pointerup', up); el.addEventListener('pointercancel', up);
}
stick('mv', (x, y) => { mv.s = x; mv.f = y; });
stick('rt', (x, y) => { mv.t = x; });
window.addEventListener('keydown', e => {
  if (e.key === ' ') { c('X'); e.preventDefault(); return; }
  keys[e.key.toLowerCase()] = true;
});
window.addEventListener('keyup', e => { keys[e.key.toLowerCase()] = false; });
let busy = false, zeroSent = 3;
setInterval(() => {
  let f = mv.f, s = mv.s, t = mv.t;
  if (keys.w) f = 1; if (keys.s) f = -1; if (keys.a) s = -1; if (keys.d) s = 1; if (keys.q) t = -1; if (keys.e) t = 1;
  const sp = +spd.value;
  const F = Math.round(f * sp), S = Math.round(s * sp), T = Math.round(t * sp * 0.8);
  if (!F && !S && !T) { if (zeroSent >= 3) return; zeroSent++; } else zeroSent = 0;
  if (busy) return;
  busy = true;
  fetch(`/drive?f=${F}&s=${S}&t=${T}`).catch(() => {}).finally(() => { busy = false; });
}, 100);
</script>
</body>
</html>
)rawliteral";

// ---------- Helpers ----------
static bool validLetter(char c) {
  return c != 0 && strchr("ABCFRLUWDXPQKOMH", c) != NULL;
}

// A receiver PIN: empty (no keypad step) or exactly 4 digits
static bool validPin(const String &p) {
  if (p.length() == 0) return true;
  if (p.length() != 4) return false;
  for (int i = 0; i < 4; i++) if (!isdigit((unsigned char)p[i])) return false;
  return true;
}

static void replyCommand(char c, const String &pin) {
  c = toupper(c);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (!validPin(pin)) {
    server.send(400, "text/plain", "ERROR: PIN must be 4 digits");
    return;
  }
  if (validLetter(c) && deliveryPost(c, pin.c_str())) {
    server.send(200, "text/plain", String("OK ") + c);
  } else {
    server.send(400, "text/plain", "ERROR: unknown command or queue full (use A B C F R L U W D X P Q K O H)");
  }
}

static void sendJson(const String &j) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// Value of a string field in a flat JSON object, e.g. jsonField(body, "type") -> "dispatch"
static String jsonField(const String &body, const char *key) {
  String k = String("\"") + key + "\"";
  int i = body.indexOf(k);
  if (i < 0) return "";
  i = body.indexOf(':', i + k.length());
  if (i < 0) return "";
  i++;
  while (i < (int)body.length() && body[i] == ' ') i++;
  if (i >= (int)body.length()) return "";
  if (body[i] != '"') {                        // unquoted value (e.g. a PIN sent as a number)
    int e = i;
    while (e < (int)body.length() && body[e] != ',' && body[e] != '}' && body[e] != ' ') e++;
    return body.substring(i, e);
  }
  int e = body.indexOf('"', i + 1);
  if (e < 0) return "";
  return body.substring(i + 1, e);
}

// ---------- Handlers ----------
static void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

// Talal's website: POST /cmd {"type": "...", ...} -> {"ok":true} / {"ok":false,"error":"..."}
static void handleWebsiteCmd() {
  String body = server.arg("plain");
  String type = jsonField(body, "type");
  DeliveryStatus st;
  deliveryGetStatus(&st);
  const char *err = NULL;
  char c = 0;
  String pin;

  if (type == "dispatch") {
    String r = jsonField(body, "room");
    char rc = r.length() == 1 ? toupper(r[0]) : 0;
    pin = jsonField(body, "pin");             // receiver's PIN: checked on the robot's keypad
    if (!st.idle) err = "BUSY";
    else if (rc != 'A' && rc != 'B' && rc != 'C') err = "BAD_REQUEST";
    else if (!validPin(pin)) err = "BAD_PIN";
    else c = rc;
  } else if (type == "unlock") {
    if (!st.canUnlock) err = "BUSY";          // only while the robot stands still (NFR-08)
    else c = 'O';
  } else if (type == "stop") {
    c = 'P';
  } else if (type == "resume") {
    if (!st.paused && !st.fault) err = "NOT_STOPPED";
    else c = 'Q';
  } else if (type == "at_station") {       // robot carried back to the station (no return trip)
    if (strcmp(st.webState, "DELIVERING") == 0) err = "BUSY";   // not while it is driving
    else c = 'H';
  } else if (type == "cancel") {
    c = 'K';
  } else {
    err = "UNKNOWN_COMMAND";
  }

  if (err == NULL && !deliveryPost(c, pin.c_str())) err = "QUEUE_FULL";
  // the PIN is not written to the log
  logPrintf("[website] POST /cmd type=%s room=%s -> %s\r\n", type.c_str(), jsonField(body, "room").c_str(),
            err ? err : "ok");
  sendJson(err ? String("{\"ok\":false,\"error\":\"") + err + "\"}" : String("{\"ok\":true}"));
}

static void handleCmd() {
  if (server.method() == HTTP_POST) {
    handleWebsiteCmd();
    return;
  }
  String a = server.arg("c");  // GET /cmd?c=A[&pin=1234] (test page)
  replyCommand(a.length() > 0 ? a[0] : 0, server.arg("pin"));
}

// GET /status: the website's bridge polls this every second. events/alerts are handed over once,
// except with ?peek=1 (test page), which leaves them for the bridge.
static void handleStatus() {
  bool peek = server.hasArg("peek");
  webListsCopy(&listCopy, !peek);
  DeliveryStatus st;
  deliveryGetStatus(&st);
  uint8_t p = readPattern();

  String j;
  j.reserve(1024 + listCopy.eventCount * 90 + listCopy.alertCount * 110);
  j += "{\"state\":\"";
  j += st.webState;
  j += "\",\"room\":";
  j += st.room ? String("\"") + st.room + "\"" : String("null");
  j += ",\"lastJunction\":" + String(st.lastJunction);
  j += ",\"battery\":null";
  j += ",\"locked\":";      j += st.locked ? "true" : "false";
  j += ",\"item\":";        j += st.item ? "true" : "false";
  j += ",\"obstacle\":";    j += obstacle ? "true" : "false";
  j += ",\"alerts\":[";
  for (int i = 0; i < listCopy.alertCount; i++) {
    if (i) j += ",";
    j += String("{\"code\":\"") + listCopy.alertCodes[i] + "\",\"detail\":\"" + listCopy.alertDetails[i] + "\"}";
  }
  j += "],\"events\":[";
  for (int i = 0; i < listCopy.eventCount; i++) {
    if (i) j += ",";
    j += String("\"") + listCopy.events[i] + "\"";
  }
  j += "]";
  // Extra fields for the test page (the website ignores them)
  j += String(",\"detail\":\"") + st.detail + "\"";
  j += String(",\"motion\":\"") + motionStateName() + "\"";
  j += ",\"paused\":";      j += st.paused ? "true" : "false";
  j += ",\"idle\":";        j += st.idle ? "true" : "false";
  j += ",\"canUnlock\":";   j += st.canUnlock ? "true" : "false";
  j += ",\"event\":" + String(st.eventIndex) + ",\"routeLen\":" + String(st.routeLen);
  j += String(",\"pattern\":\"") + ((p >> 2) & 1) + ((p >> 1) & 1) + (p & 1) + "\"";
  j += ",\"distanceCm\":" + String((long)lastDistanceCm);
  j += ",\"debug\":";       j += DEBUG ? "true" : "false";
  j += ",\"uptimeMs\":" + String(millis());
  j += "}";
  sendJson(j);
}

static void handleLog() {
  bool incremental = server.hasArg("since");
  uint32_t since = incremental ? strtoul(server.arg("since").c_str(), NULL, 10) : 0;
  uint32_t lost = 0;
  uint32_t head = logCopySince(since, incremental, logCopy, &lost);

  String out;
  out.reserve(strlen(logCopy) + 64);
  if (incremental) {
    out += "next=" + String(head) + "\n";
    if (lost > 0) out += "[log: " + String(lost) + " bytes overwritten]\n";
  }
  out += logCopy;
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", out);
}

// GET /drive?f=..&s=..&t=..: joystick (forward, slide right, rotate clockwise). The page sends it every
// 100 ms while a stick is held. A non-zero value switches the robot to manual drive.
static void handleDrive() {
  int f = (int)server.arg("f").toInt();
  int s = (int)server.arg("s").toInt();
  int t = (int)server.arg("t").toInt();
  motionSetManual(f, s, t);
  if (f || s || t) {
    DeliveryStatus st;
    deliveryGetStatus(&st);
    if (!st.manual) deliveryPost('M');
  }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/plain", "OK");
}

// GET /reset: stop the motors, then restart the ESP32 (same as pressing EN). Wi-Fi drops for ~3 s.
static void handleReset() {
  deliveryPost('X');
  logPrint("[web] RESET requested: restarting...\r\n");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/plain", "Restarting. Reconnect to Mecanum_Robot in a few seconds.");
  vTaskDelay(pdMS_TO_TICKS(300)); // let the reply go out and the motors stop
  ESP.restart();
}

// ---------- Setup ----------
void commBegin() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  server.on("/", handleRoot);
  server.on("/cmd", handleCmd);
  server.on("/status", handleStatus);
  server.on("/log", handleLog);
  server.on("/reset", handleReset);
  server.on("/drive", handleDrive);
  server.begin();
  logPrintf("Wi-Fi AP \"%s\" (password %s): open http://%s\r\n",
            AP_SSID, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

// ---------- Comm task ----------
void commTask(void *param) {
  (void) param;
  while (1) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
