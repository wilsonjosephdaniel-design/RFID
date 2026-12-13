/*
  RFID Panel Box firmware - Waveshare ESP32-S3-POE-ETH-8DI-8RO or -8DI-8DO
  (same pin map). Outputs go to the on-board relays / DOs AND, over RS485,
  to a Waveshare ESP32-S3-Relay-6CH running firmware/relay_6ch_slave.
  ---------------------------------------------------------------
  Board package : esp32 by Espressif Systems 3.x (W5500 Ethernet via ETH.h)
  Libraries     : none beyond the core
  Board         : ESP32S3 Dev Module, USB CDC On Boot = Enabled

  Stand-alone: the box reads its sensors and runs the stack light itself.
  No server, broker or reader is needed. The network is only used for a
  read-only status page (http://<ip>/) and JSON (http://<ip>/status) that
  the inventory app can show. See docs/STATUS_API.md.
  Settings (door name, buzzer on/off, timings) can be changed over the
  network with POST /config + API key; they're saved in flash (NVS).
  Nothing over the network can turn on a light or the reader.

  Light logic
    MAINT key on           -> amber blinking
    no truck               -> red
    truck docked           -> amber
    truck + beam broken    -> green (held GREEN_HOLD_MS after the beam clears)
    beam with no truck     -> stays red (+ alarm beep if enabled)
  Reader trigger: CH6 closes only while green -> pulls U1 GPI1- (pin 11)
  to 0 V; GPI1+ (pin 12) sits at +12 V. Reader reads only when green.

  Relays (TCA9554)          Inputs (opto, GPIO 4-11)
    CH1 red lamp              DI1 B1 truck present
    CH2 amber lamp            DI2 B2 forklift beam
    CH3 green lamp            DI3 S1 pushbutton (reported only)
    CH4 buzzer                DI4 S2 ACK / SILENCE pushbutton
    CH6 U1 GPI1 trigger       DI5 S3 MAINT keyswitch
    CH5, CH7-CH8 spare
                              DI6-DI8 spare (reported only)

  Safety
    - Exactly one lamp relay on at a time.
    - Red on boot until the truck sensor has been read steadily.
    - Cut truck-sensor wire reads "no truck" -> red.
    - Alarm beep stops by itself (alarm_max_ms, max 2 min).
*/

#include <Arduino.h>
#include <ETH.h>
#include <SPI.h>
#include <Wire.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
#include <time.h>
#include "config.h"

#define FW_VERSION "2.3.0"

// ================= Board pins =================
// Waveshare ESP32-S3-ETH-8DI-8RO wiki pin map. ETH_RST 39 still to confirm.
#define ETH_CS    16
#define ETH_INT   12
#define ETH_RST   39
#define ETH_SCK   15
#define ETH_MISO  14
#define ETH_MOSI  13

#define I2C_SDA   42
#define I2C_SCL   41
#define TCA9554_ADDR 0x20          // relay I/O expander

#define STATUS_LED_PIN 38          // on-board WS2812, for the technician

const uint8_t DI_PINS[8] = {4, 5, 6, 7, 8, 9, 10, 11};

#define RS485_TX   17
#define RS485_RX   18
#define RS485_DE   21              // driver enable (handled by the UART)
#define RS485_BAUD 9600
const uint32_t RS485_SEND_MS = 200;  // relay board goes red if it hears nothing for 2 s

// ================= Wiring map (0-based) =================
#define RELAY_RED     0   // CH1
#define RELAY_AMBER   1   // CH2
#define RELAY_GREEN   2   // CH3
#define RELAY_BUZZER  3   // CH4
#define RELAY_READER  5   // CH6  dry contact: C = 0 V, NO = U1 pin 11
#define DI_TRUCK      0   // DI1
#define DI_BEAM       1   // DI2
#define DI_BUTTON     2   // DI3
#define DI_ACK        3   // DI4
#define DI_MAINT      4   // DI5

// ================= Timing =================
const uint32_t DEBOUNCE_MS      = 50;
const uint32_t RELAY_REFRESH_MS = 1000;   // rewrite expander in case it reset
const uint32_t WDT_TIMEOUT_S    = 20;
const uint32_t BOOT_RED_MS      = 2000;   // red while sensors settle

enum Light { L_RED, L_YELLOW, L_GREEN };
enum State { S_BOOT, S_EMPTY, S_DOCKED, S_LOADING, S_MAINT, S_BEAM_ALARM };

// ================= Settings (NVS, defaults from config.h) =================
struct Settings {
  char door[16];
  bool chirp;            // chirp when a truck docks
  bool alarm;            // beep while beam broken at an empty door
  uint32_t truckOnMs, truckOffMs, greenHoldMs;
  uint32_t chirpMs, beepMs, alarmMaxMs, blinkMs;   // buzzer + maint blink
  uint32_t tripMinMs, tripGapMs, passesPerPallet;  // beam pass counting
};
Settings cfg;
uint32_t cfgRev = 0;     // bumps on every saved change
Preferences prefs;

// ================= State =================
WebServer http(HTTP_PORT);

uint8_t relayMask = 0, lastWrittenMask = 0xFF;
bool relayOk = false;

bool diRaw[8], diStable[8];
uint32_t diChangeMs[8];

bool truck = false;               // filtered truck-present
uint32_t truckEdgeMs = 0;         // when raw truck last changed
uint32_t beamOffMs = 0;           // when the beam last cleared
bool beamSeen = false;

State state = S_BOOT;
uint32_t stateSinceMs = 0;
Light light = L_RED;
bool lightBlink = false;

uint32_t chirpUntilMs = 0;
uint32_t alarmStartMs = 0;
bool alarmSilenced = false;
bool buzzerOn = false;

uint32_t truckCount = 0, loadCount = 0, alarmCount = 0;

// ---- Load log: one record per truck visit (dock -> leave) ----
// A "pass" = one forklift trip through the beam. Breaks closer together
// than tripGapMs merge into one pass (mast, then pallet).
struct Load {
  uint32_t id;
  uint32_t startMs, endMs;      // endMs 0 = still docked
  uint32_t firstGreenMs;        // 0 = never went green
  uint32_t greenMs;             // total time green
  uint32_t greens;              // number of green periods
  uint32_t passes;
  uint32_t alarms;
  int32_t tMin, tMax, tSum;     // temp, tenths of deg F
  uint32_t tN;                  // temp samples (0 = none)
};
const int LOG_N = 32;
Load loadLog[LOG_N];
int logCount = 0;               // records in loadLog (oldest dropped)
Load cur;
bool curOpen = false;
uint32_t nextLoadId = 1;        // kept in NVS so ids don't repeat after reboot
uint32_t greenStartMs = 0;
uint32_t passStartMs = 0, lastClearMs = 0;
bool inPass = false, passCounted = false;
bool timeOk = false;

// ---- Temperature (Modbus RTU sensor on the same RS485 pair) ----
int16_t tempF10 = 0;            // last reading, tenths of deg F
bool tempOk = false;
uint8_t tempFails = 0;
bool mbWaiting = false;
uint32_t mbSentMs = 0, mbLastPollMs = 0;
uint8_t mbBuf[16];
uint8_t mbLen = 0;
uint32_t lastRefreshMs = 0;
bool netUp = false;

// ================= Names =================
const char* lightName(Light l) {
  switch (l) {
    case L_YELLOW: return "yellow";
    case L_GREEN:  return "green";
    default:       return "red";
  }
}

const char* stateName(State s) {
  switch (s) {
    case S_EMPTY:      return "empty";
    case S_DOCKED:     return "docked";
    case S_LOADING:    return "loading";
    case S_MAINT:      return "maint";
    case S_BEAM_ALARM: return "beam_no_truck";
    default:           return "boot";
  }
}

// ================= RS485 link to Relay-6CH =================
// Line: $RPB,<mask hex>,<seq>*<xor hex>\n   mask bit n = relay CHn+1
// Reply: $ACK,<mask hex>,<seq>*<xor hex>\n  (optional - status shows link)
uint32_t lastSendMs = 0, lastAckMs = 0, txSeq = 0;
uint8_t sentMask = 0xFF;
String rxLine;

uint8_t xorSum(const String& body) {
  uint8_t x = 0;
  for (char c : body) x ^= (uint8_t)c;
  return x;
}

void rs485Send(uint32_t now) {
  if (mbWaiting) return;                       // sensor is answering; max 150 ms
  if (relayMask == sentMask && now - lastSendMs < RS485_SEND_MS) return;
  String body = "RPB," + String(relayMask, HEX) + "," + String(++txSeq);
  char tail[6];
  snprintf(tail, sizeof(tail), "*%02X\n", xorSum(body));
  Serial1.print("$" + body + tail);
  sentMask = relayMask;
  lastSendMs = now;
}

uint16_t crc16(const uint8_t* d, int n) {
  uint16_t c = 0xFFFF;
  for (int i = 0; i < n; i++) {
    c ^= d[i];
    for (int b = 0; b < 8; b++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1;
  }
  return c;
}

void tempSample(int16_t f10) {
  tempF10 = f10;
  tempOk = true;
  tempFails = 0;
  if (curOpen) {
    if (!cur.tN || f10 < cur.tMin) cur.tMin = f10;
    if (!cur.tN || f10 > cur.tMax) cur.tMax = f10;
    cur.tSum += f10;
    cur.tN++;
  }
}

void tempFail() {
  if (++tempFails >= 3 && tempOk) { tempOk = false; Serial.println("Temp sensor not answering"); }
}

// Poll in the quiet gap after a relay frame + ACK.
void tempPoll(uint32_t now) {
  if (!TEMP_SENSOR) return;
  if (mbWaiting) {
    // Find a valid reply anywhere in the buffer (skips an echo of our request)
    for (int o = 0; o + 7 <= mbLen; o++) {
      const uint8_t* f = mbBuf + o;
      if (f[0] == TEMP_ADDR && f[1] == TEMP_FUNC && f[2] == 2 &&
          crc16(f, 5) == (uint16_t)(f[5] | (f[6] << 8))) {
        int16_t raw = (int16_t)((f[3] << 8) | f[4]);              // signed, tenths of deg C
        tempSample((int16_t)(raw * 9 / 5 + 320));
        mbWaiting = false;
        return;
      }
    }
    if (now - mbSentMs > 150) { mbWaiting = false; tempFail(); }
    return;
  }
  if (now - mbLastPollMs < TEMP_POLL_MS) return;
  if (now - lastSendMs < 60 || now - lastSendMs > 150) return;  // ACK done, next frame not due
  uint8_t q[8] = {TEMP_ADDR, TEMP_FUNC, (uint8_t)(TEMP_REG >> 8), (uint8_t)TEMP_REG, 0, 1, 0, 0};
  uint16_t c = crc16(q, 6);
  q[6] = c & 0xFF; q[7] = c >> 8;
  while (Serial1.available()) Serial1.read();
  Serial1.write(q, 8);
  mbLen = 0;
  mbWaiting = true;
  mbSentMs = mbLastPollMs = now;
}

void rs485Read(uint32_t now) {
  while (Serial1.available()) {
    char c = Serial1.read();
    if (mbWaiting) { if (mbLen < sizeof(mbBuf)) mbBuf[mbLen++] = (uint8_t)c; continue; }
    if (c == '$') { rxLine = ""; continue; }
    if (c == '\r') continue;
    if (c != '\n') { if (rxLine.length() < 40) rxLine += c; continue; }
    int star = rxLine.lastIndexOf('*');
    if (rxLine.startsWith("ACK,") && star > 0 &&
        strtoul(rxLine.substring(star + 1).c_str(), nullptr, 16) == xorSum(rxLine.substring(0, star)))
      lastAckMs = now;
    rxLine = "";
  }
}

bool relayLink() { return lastAckMs && millis() - lastAckMs < 3000; }

// ================= Relays (TCA9554) =================
bool tcaWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(TCA9554_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

// Output register first, then direction, so pins never glitch on.
void writeRelays(bool force = false) {
  if (!force && relayMask == lastWrittenMask) return;
  bool ok = tcaWrite(0x01, relayMask) && tcaWrite(0x03, 0x00);
  if (ok != relayOk) Serial.printf("Relay expander %s\n", ok ? "ok" : "NOT RESPONDING");
  relayOk = ok;
  lastWrittenMask = ok ? relayMask : 0xFF;
}

inline void setBit(uint8_t ch, bool on) {
  if (on) relayMask |= (1 << ch); else relayMask &= ~(1 << ch);
}

// ================= Inputs =================
// ================= Load log =================
void countPass() {
  if (!curOpen) return;
  cur.passes++;
  Serial.printf("Load %lu pass %lu\n", (unsigned long)cur.id, (unsigned long)cur.passes);
}

// Beam edges -> passes. Only counted while a truck is docked.
void beamEdge(bool on, uint32_t now) {
  if (on) {
    if (!inPass || now - lastClearMs >= cfg.tripGapMs) {
      inPass = true; passCounted = false; passStartMs = now;
    }
  } else {
    lastClearMs = now;
    if (inPass && !passCounted && now - passStartMs >= cfg.tripMinMs) {
      passCounted = true;
      countPass();
    }
  }
}

void startLoad(uint32_t now) {
  memset(&cur, 0, sizeof(cur));
  cur.id = nextLoadId++;
  cur.startMs = now;
  curOpen = true;
  prefs.begin("rpb", false); prefs.putUInt("load_id", nextLoadId); prefs.end();
  Serial.printf("Load %lu start\n", (unsigned long)cur.id);
}

void endLoad(uint32_t now) {
  if (!curOpen) return;
  cur.endMs = now ? now : 1;
  if (logCount == LOG_N) { memmove(loadLog, loadLog + 1, sizeof(Load) * (LOG_N - 1)); logCount--; }
  loadLog[logCount++] = cur;
  curOpen = false;
  Serial.printf("Load %lu end: %lu passes, ~%lu pallets\n", (unsigned long)cur.id,
                (unsigned long)cur.passes, (unsigned long)(cur.passes / cfg.passesPerPallet));
}

// Wall clock from NTP if the network has it; 0 if unknown.
uint32_t epochAt(uint32_t ms) {
  if (!timeOk || !ms) return 0;
  return (uint32_t)time(nullptr) - (millis() - ms) / 1000;
}

// tenths -> "38.5" (or null)
String f10s(bool ok, int32_t v) {
  if (!ok) return "null";
  char b[16];
  snprintf(b, sizeof(b), "%s%ld.%ld", v < 0 ? "-" : "", labs(v) / 10, labs(v) % 10);
  return String(b);
}

void appendLoadJson(String& out, const Load& l, uint32_t now) {
  uint32_t green = l.greenMs + ((&l == &cur && state == S_LOADING) ? now - greenStartMs : 0);
  uint32_t end = l.endMs ? l.endMs : now;
  char b[360];
  snprintf(b, sizeof(b),
    "{\"id\":%lu,\"open\":%s,\"start_up_s\":%lu,\"end_up_s\":%lu,\"start_epoch\":%lu,\"end_epoch\":%lu,"
    "\"dwell_s\":%lu,\"wait_s\":%ld,\"green_s\":%lu,\"greens\":%lu,"
    "\"passes\":%lu,\"pallets_est\":%lu,\"alarms\":%lu,",
    (unsigned long)l.id, l.endMs ? "false" : "true",
    (unsigned long)(l.startMs / 1000), (unsigned long)(l.endMs / 1000),
    (unsigned long)epochAt(l.startMs), (unsigned long)epochAt(l.endMs),
    (unsigned long)((end - l.startMs) / 1000),
    l.firstGreenMs ? (long)((l.firstGreenMs - l.startMs) / 1000) : -1L,
    (unsigned long)(green / 1000), (unsigned long)l.greens,
    (unsigned long)l.passes, (unsigned long)(l.passes / cfg.passesPerPallet), (unsigned long)l.alarms);
  out += b;
  out += "\"temp_min_f\":" + f10s(l.tN, l.tMin) + ",\"temp_max_f\":" + f10s(l.tN, l.tMax) +
         ",\"temp_avg_f\":" + f10s(l.tN, l.tN ? l.tSum / (int32_t)l.tN : 0) +
         ",\"temp_samples\":" + String(l.tN) + "}";
}

bool readActive(uint8_t pin) {
  bool level = digitalRead(pin);
  return INPUT_ACTIVE_LOW ? (level == LOW) : (level == HIGH);
}

void readInputs(uint32_t now) {
  for (int i = 0; i < 8; i++) {
    bool a = readActive(DI_PINS[i]);
    if (a != diRaw[i]) {
      diRaw[i] = a;
      diChangeMs[i] = now;
    } else if (a != diStable[i] && now - diChangeMs[i] >= DEBOUNCE_MS) {
      diStable[i] = a;
      Serial.printf("DI%d -> %d\n", i + 1, a);
      if (i == DI_TRUCK) truckEdgeMs = now;
      if (i == DI_BEAM && !a) { beamOffMs = now; beamEdge(false, now); }
      if (i == DI_BEAM && a)  { beamSeen = true; beamEdge(true, now); }
      if (i == DI_ACK && a) alarmSilenced = true;
    }
  }
}

// ================= Door logic =================
void setState(State s, uint32_t now) {
  if (s == state) return;
  Serial.printf("State %s -> %s\n", stateName(state), stateName(s));
  if (state == S_LOADING && curOpen) cur.greenMs += now - greenStartMs;
  if (s == S_LOADING && curOpen) {
    greenStartMs = now;
    cur.greens++;
    if (!cur.firstGreenMs) cur.firstGreenMs = now;
  }
  if (s == S_DOCKED && state == S_EMPTY) {
    truckCount++;
    if (cfg.chirp) chirpUntilMs = now + cfg.chirpMs;
  }
  if (s == S_LOADING && state != S_LOADING) loadCount++;
  if (s == S_BEAM_ALARM) { alarmCount++; if (curOpen) cur.alarms++; alarmStartMs = now; alarmSilenced = false; }
  state = s;
  stateSinceMs = now;
}

void runLogic(uint32_t now) {
  // Truck filter: on after truckOnMs steady, off after truckOffMs steady
  bool raw = diStable[DI_TRUCK];
  uint32_t held = now - truckEdgeMs;
  if (raw && !truck && held >= cfg.truckOnMs)  truck = true;
  if (!raw && truck && held >= cfg.truckOffMs) truck = false;
  if (truck && !curOpen) startLoad(now);
  if (!truck && curOpen) {
    if (state == S_LOADING) { cur.greenMs += now - greenStartMs; greenStartMs = now; }
    endLoad(now);
  }

  bool beam = diStable[DI_BEAM];
  bool beamHeld = beam || (beamSeen && now - beamOffMs < cfg.greenHoldMs);

  State s;
  if (diStable[DI_MAINT])     s = S_MAINT;
  else if (now < BOOT_RED_MS) s = S_BOOT;          // red while sensors settle
  else if (!truck)            s = (beam && cfg.alarm) ? S_BEAM_ALARM : S_EMPTY;
  else if (beamHeld)          s = S_LOADING;
  else                        s = S_DOCKED;
  setState(s, now);

  switch (state) {
    case S_MAINT:   light = L_YELLOW; lightBlink = true;  break;
    case S_DOCKED:  light = L_YELLOW; lightBlink = false; break;
    case S_LOADING: light = L_GREEN;  lightBlink = false; break;
    default:        light = L_RED;    lightBlink = false; break;   // boot, empty, alarm
  }

  bool alarm = state == S_BEAM_ALARM && !alarmSilenced &&
               now - alarmStartMs < cfg.alarmMaxMs &&
               ((now - alarmStartMs) / cfg.beepMs) % 2 == 0;
  bool chirp = (int32_t)(chirpUntilMs - now) > 0 && state != S_MAINT;
  buzzerOn = alarm || chirp;
}

// Interlock: the three lamp bits are only ever set here, one at a time.
void updateOutputs(uint32_t now) {
  bool lampOn = !lightBlink || (now / cfg.blinkMs) % 2 == 0;
  setBit(RELAY_RED,    lampOn && light == L_RED);
  setBit(RELAY_AMBER,  lampOn && light == L_YELLOW);
  setBit(RELAY_GREEN,  lampOn && light == L_GREEN);
  setBit(RELAY_BUZZER, buzzerOn);
  setBit(RELAY_READER, light == L_GREEN && relayOk);   // reader reads only on green

  bool refresh = now - lastRefreshMs >= RELAY_REFRESH_MS;
  if (refresh) lastRefreshMs = now;
  writeRelays(refresh);
}

// On-board LED: red = no Ethernet, green = Ethernet up,
// amber = relay expander not answering.
void updateStatusLed() {
  static uint8_t last = 0xFF;
  uint8_t s = !relayOk ? 2 : netUp ? 1 : 0;
  if (s == last) return;
  last = s;
  switch (s) {
    case 0: rgbLedWrite(STATUS_LED_PIN, 24, 0, 0); break;
    case 1: rgbLedWrite(STATUS_LED_PIN, 0, 24, 0); break;
    case 2: rgbLedWrite(STATUS_LED_PIN, 24, 10, 0); break;
  }
}

// ================= Status page =================
String statusJson() {
  uint32_t now = millis();
  char buf[760];
  snprintf(buf, sizeof(buf),
    "{\"door\":\"%s\",\"fw\":\"%s\",\"mac\":\"%s\",\"ip\":\"%s\",\"uptime_s\":%lu,"
    "\"state\":\"%s\",\"state_s\":%lu,\"light\":\"%s\",\"blink\":%s,\"buzzer\":%s,\"reader\":%s,"
    "\"truck\":%s,\"beam\":%s,\"button\":%s,\"ack\":%s,\"maint\":%s,"
    "\"di\":[%d,%d,%d,%d,%d,%d,%d,%d],"
    "\"relays\":[%d,%d,%d,%d,%d,%d,%d,%d],\"relay_ok\":%s,\"relay6_link\":%s,"
    "\"trucks\":%lu,\"loads\":%lu,\"alarms\":%lu,\"cfg_rev\":%lu,\"epoch\":%lu,"
    "\"load_id\":%lu,\"load_passes\":%lu,\"load_pallets_est\":%lu,\"last_load_id\":%lu,"
    "\"temp_f\":%s}",
    cfg.door, FW_VERSION, ETH.macAddress().c_str(), ETH.localIP().toString().c_str(),
    (unsigned long)(now / 1000), stateName(state), (unsigned long)((now - stateSinceMs) / 1000),
    lightName(light), lightBlink ? "true" : "false", buzzerOn ? "true" : "false",
    ((relayMask >> RELAY_READER) & 1) ? "true" : "false",
    truck ? "true" : "false", diStable[DI_BEAM] ? "true" : "false",
    diStable[DI_BUTTON] ? "true" : "false", diStable[DI_ACK] ? "true" : "false",
    diStable[DI_MAINT] ? "true" : "false",
    diStable[0], diStable[1], diStable[2], diStable[3],
    diStable[4], diStable[5], diStable[6], diStable[7],
    relayMask & 1, (relayMask >> 1) & 1, (relayMask >> 2) & 1, (relayMask >> 3) & 1,
    (relayMask >> 4) & 1, (relayMask >> 5) & 1, (relayMask >> 6) & 1, (relayMask >> 7) & 1,
    relayOk ? "true" : "false", relayLink() ? "true" : "false",
    (unsigned long)truckCount, (unsigned long)loadCount, (unsigned long)alarmCount,
    (unsigned long)cfgRev, (unsigned long)epochAt(now),
    (unsigned long)(curOpen ? cur.id : 0), (unsigned long)(curOpen ? cur.passes : 0),
    (unsigned long)(curOpen ? cur.passes / cfg.passesPerPallet : 0),
    (unsigned long)(logCount ? loadLog[logCount - 1].id : 0),
    f10s(tempOk, tempF10).c_str());
  return String(buf);
}

// GET /loads[?since=<id>] -> finished loads with id > since, plus the open one.
void handleLoads() {
  uint32_t since = http.hasArg("since") ? (uint32_t)http.arg("since").toInt() : 0;
  uint32_t now = millis();
  String out = "{\"door\":\"";
  out += cfg.door;
  out += "\",\"uptime_s\":"; out += now / 1000;
  out += ",\"epoch\":"; out += epochAt(now);
  out += ",\"passes_per_pallet\":"; out += cfg.passesPerPallet;
  out += ",\"loads\":[";
  bool first = true;
  for (int i = 0; i < logCount; i++) {
    if (loadLog[i].id <= since) continue;
    if (!first) out += ",";
    appendLoadJson(out, loadLog[i], now);
    first = false;
  }
  out += "],\"current\":";
  if (curOpen) appendLoadJson(out, cur, now); else out += "null";
  out += "}";
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Cache-Control", "no-store");
  http.send(200, "application/json", out);
}

void handleStatus() {
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Cache-Control", "no-store");
  http.send(200, "application/json", statusJson());
}

void handleRoot() {
  const char* col = light == L_GREEN ? "#1a9e3a" : light == L_YELLOW ? "#e0a000" : "#c62828";
  char loadLine[96] = "no truck";
  if (curOpen) snprintf(loadLine, sizeof(loadLine), "load #%lu - %lu passes (~%lu pallets), docked %lus",
    (unsigned long)cur.id, (unsigned long)cur.passes, (unsigned long)(cur.passes / cfg.passesPerPallet),
    (unsigned long)((millis() - cur.startMs) / 1000));
  char tempLine[40] = "no sensor";
  if (TEMP_SENSOR && tempOk) snprintf(tempLine, sizeof(tempLine), "%s &deg;F", f10s(true, tempF10).c_str());
  else if (TEMP_SENSOR) strlcpy(tempLine, "sensor not answering", sizeof(tempLine));
  char buf[1900];
  snprintf(buf, sizeof(buf),
    "<!doctype html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<meta http-equiv=refresh content=2><title>%s</title>"
    "<style>body{font-family:sans-serif;margin:16px;background:#f4f5f7;color:#222}"
    ".l{width:120px;height:120px;border-radius:50%%;background:%s;margin:12px 0%s}"
    "td{padding:3px 10px 3px 0}</style></head><body>"
    "<h2>%s</h2><div class=l></div><b>%s</b> - %s for %lus"
    "<table><tr><td>Truck</td><td>%s</td></tr><tr><td>Beam</td><td>%s</td></tr>"
    "<tr><td>Reader trigger</td><td>%s</td></tr><tr><td>Maint key</td><td>%s</td></tr><tr><td>Buzzer</td><td>%s</td></tr>"
    "<tr><td>On-board outputs</td><td>%s</td></tr><tr><td>Relay-6CH (RS485)</td><td>%s</td></tr>"
    "<tr><td>Trucks / loads / alarms</td><td>%lu / %lu / %lu</td></tr>"
    "<tr><td>This truck</td><td>%s</td></tr><tr><td>Temperature</td><td>%s</td></tr>"
    "<tr><td>Firmware</td><td>%s</td></tr><tr><td>MAC</td><td>%s</td></tr>"
    "<tr><td>Uptime</td><td>%lus</td></tr></table>"
    "<p><a href=/status>JSON</a> &middot; <a href=/loads>Loads</a></p></body></html>",
    cfg.door, col, lightBlink ? ";opacity:.6" : "", cfg.door,
    lightName(light), stateName(state), (unsigned long)((millis() - stateSinceMs) / 1000),
    truck ? "yes" : "no", diStable[DI_BEAM] ? "broken" : "clear",
    ((relayMask >> RELAY_READER) & 1) ? "ON (reading)" : "off",
    diStable[DI_MAINT] ? "ON" : "off", buzzerOn ? "on" : "off",
    relayOk ? "ok" : "NOT RESPONDING", relayLink() ? "answering" : "no reply",
    (unsigned long)truckCount, (unsigned long)loadCount, (unsigned long)alarmCount,
    loadLine, tempLine, FW_VERSION, ETH.macAddress().c_str(), (unsigned long)(millis() / 1000));
  http.sendHeader("Cache-Control", "no-store");
  http.send(200, "text/html", buf);
}

// ================= Remote settings =================
void defaultSettings() {
  strlcpy(cfg.door, DOOR_ID, sizeof(cfg.door));
  cfg.chirp = CHIRP_ON_TRUCK;
  cfg.alarm = ALARM_BEAM_NO_TRUCK;
  cfg.truckOnMs = TRUCK_ON_MS;
  cfg.truckOffMs = TRUCK_OFF_MS;
  cfg.greenHoldMs = GREEN_HOLD_MS;
  cfg.chirpMs = CHIRP_MS;
  cfg.beepMs = BEEP_MS;
  cfg.alarmMaxMs = ALARM_MAX_MS;
  cfg.blinkMs = BLINK_MS;
  cfg.tripMinMs = TRIP_MIN_MS;
  cfg.tripGapMs = TRIP_GAP_MS;
  cfg.passesPerPallet = PASSES_PER_PALLET;
}

void loadSettings() {
  defaultSettings();
  if (!prefs.begin("rpb", true)) return;      // nothing saved yet
  if (prefs.isKey("rev")) {
    prefs.getString("door", cfg.door, sizeof(cfg.door));
    cfg.chirp       = prefs.getBool("chirp", cfg.chirp);
    cfg.alarm       = prefs.getBool("alarm", cfg.alarm);
    cfg.truckOnMs   = prefs.getUInt("t_on", cfg.truckOnMs);
    cfg.truckOffMs  = prefs.getUInt("t_off", cfg.truckOffMs);
    cfg.greenHoldMs = prefs.getUInt("g_hold", cfg.greenHoldMs);
    cfg.chirpMs     = prefs.getUInt("chirp_ms", cfg.chirpMs);
    cfg.beepMs      = prefs.getUInt("beep_ms", cfg.beepMs);
    cfg.alarmMaxMs  = prefs.getUInt("alarm_max", cfg.alarmMaxMs);
    cfg.blinkMs     = prefs.getUInt("blink_ms", cfg.blinkMs);
    cfg.tripMinMs   = prefs.getUInt("trip_min", cfg.tripMinMs);
    cfg.tripGapMs   = prefs.getUInt("trip_gap", cfg.tripGapMs);
    cfg.passesPerPallet = prefs.getUInt("ppp", cfg.passesPerPallet);
    cfgRev          = prefs.getUInt("rev", 0);
  }
  nextLoadId = prefs.getUInt("load_id", 1);
  prefs.end();
}

void saveSettings() {
  prefs.begin("rpb", false);
  prefs.putString("door", cfg.door);
  prefs.putBool("chirp", cfg.chirp);
  prefs.putBool("alarm", cfg.alarm);
  prefs.putUInt("t_on", cfg.truckOnMs);
  prefs.putUInt("t_off", cfg.truckOffMs);
  prefs.putUInt("g_hold", cfg.greenHoldMs);
  prefs.putUInt("chirp_ms", cfg.chirpMs);
  prefs.putUInt("beep_ms", cfg.beepMs);
  prefs.putUInt("alarm_max", cfg.alarmMaxMs);
  prefs.putUInt("blink_ms", cfg.blinkMs);
  prefs.putUInt("trip_min", cfg.tripMinMs);
  prefs.putUInt("trip_gap", cfg.tripGapMs);
  prefs.putUInt("ppp", cfg.passesPerPallet);
  prefs.putUInt("rev", ++cfgRev);
  prefs.end();
}

String configJson() {
  char buf[520];
  snprintf(buf, sizeof(buf),
    "{\"door\":\"%s\",\"chirp_on_truck\":%s,\"alarm_beam_no_truck\":%s,"
    "\"truck_on_ms\":%lu,\"truck_off_ms\":%lu,\"green_hold_ms\":%lu,"
    "\"chirp_ms\":%lu,\"beep_ms\":%lu,\"alarm_max_ms\":%lu,\"blink_ms\":%lu,"
    "\"trip_min_ms\":%lu,\"trip_gap_ms\":%lu,\"passes_per_pallet\":%lu,"
    "\"rev\":%lu,\"writable\":%s}",
    cfg.door, cfg.chirp ? "true" : "false", cfg.alarm ? "true" : "false",
    (unsigned long)cfg.truckOnMs, (unsigned long)cfg.truckOffMs, (unsigned long)cfg.greenHoldMs,
    (unsigned long)cfg.chirpMs, (unsigned long)cfg.beepMs, (unsigned long)cfg.alarmMaxMs, (unsigned long)cfg.blinkMs,
    (unsigned long)cfg.tripMinMs, (unsigned long)cfg.tripGapMs, (unsigned long)cfg.passesPerPallet,
    (unsigned long)cfgRev, strlen(CONFIG_KEY) ? "true" : "false");
  return String(buf);
}

// Key must match; optional lock to the company server's IP.
bool authorized() {
  if (!strlen(CONFIG_KEY)) { http.send(403, "text/plain", "config writes disabled (no CONFIG_KEY)"); return false; }
  if (strlen(CONFIG_SERVER_IP) && http.client().remoteIP().toString() != CONFIG_SERVER_IP) {
    http.send(403, "text/plain", "not allowed from this address"); return false;
  }
  if (http.header("X-Api-Key") != CONFIG_KEY) { http.send(401, "text/plain", "bad key"); return false; }
  return true;
}

bool parseBool(const String& v, bool& out) {
  String t = v; t.toLowerCase();
  if (t == "1" || t == "true" || t == "on")   { out = true;  return true; }
  if (t == "0" || t == "false" || t == "off") { out = false; return true; }
  return false;
}

bool parseMs(const String& v, uint32_t lo, uint32_t hi, uint32_t& out) {
  if (!v.length() || v.length() > 6) return false;
  for (char c : v) if (!isdigit((unsigned char)c)) return false;
  uint32_t n = v.toInt();
  if (n < lo || n > hi) return false;
  out = n;
  return true;
}

void handleConfigGet() {
  http.sendHeader("Access-Control-Allow-Origin", "*");
  http.sendHeader("Cache-Control", "no-store");
  http.send(200, "application/json", configJson());
}

// POST form fields (any subset): door, chirp_on_truck, alarm_beam_no_truck,
// truck_on_ms, truck_off_ms, green_hold_ms, chirp_ms, beep_ms, alarm_max_ms, blink_ms,
// trip_min_ms, trip_gap_ms, passes_per_pallet. All checked before any are applied.
void handleConfigPost() {
  if (!authorized()) return;
  Settings n = cfg;
  String err;
  if (http.hasArg("door")) {
    String d = http.arg("door");
    bool ok = d.length() >= 1 && d.length() < sizeof(n.door);
    for (char c : d) if (!isalnum((unsigned char)c) && c != '-' && c != '_') ok = false;
    if (ok) strlcpy(n.door, d.c_str(), sizeof(n.door)); else err += "door ";
  }
  if (http.hasArg("chirp_on_truck") && !parseBool(http.arg("chirp_on_truck"), n.chirp)) err += "chirp_on_truck ";
  if (http.hasArg("alarm_beam_no_truck") && !parseBool(http.arg("alarm_beam_no_truck"), n.alarm)) err += "alarm_beam_no_truck ";
  if (http.hasArg("truck_on_ms") && !parseMs(http.arg("truck_on_ms"), 500, 30000, n.truckOnMs)) err += "truck_on_ms(500-30000) ";
  if (http.hasArg("truck_off_ms") && !parseMs(http.arg("truck_off_ms"), 500, 60000, n.truckOffMs)) err += "truck_off_ms(500-60000) ";
  if (http.hasArg("green_hold_ms") && !parseMs(http.arg("green_hold_ms"), 0, 10000, n.greenHoldMs)) err += "green_hold_ms(0-10000) ";
  if (http.hasArg("chirp_ms") && !parseMs(http.arg("chirp_ms"), 50, 2000, n.chirpMs)) err += "chirp_ms(50-2000) ";
  if (http.hasArg("beep_ms") && !parseMs(http.arg("beep_ms"), 100, 2000, n.beepMs)) err += "beep_ms(100-2000) ";
  if (http.hasArg("alarm_max_ms") && !parseMs(http.arg("alarm_max_ms"), 1000, 120000, n.alarmMaxMs)) err += "alarm_max_ms(1000-120000) ";
  if (http.hasArg("blink_ms") && !parseMs(http.arg("blink_ms"), 200, 2000, n.blinkMs)) err += "blink_ms(200-2000) ";
  if (http.hasArg("trip_min_ms") && !parseMs(http.arg("trip_min_ms"), 0, 5000, n.tripMinMs)) err += "trip_min_ms(0-5000) ";
  if (http.hasArg("trip_gap_ms") && !parseMs(http.arg("trip_gap_ms"), 0, 10000, n.tripGapMs)) err += "trip_gap_ms(0-10000) ";
  if (http.hasArg("passes_per_pallet") && !parseMs(http.arg("passes_per_pallet"), 1, 2, n.passesPerPallet)) err += "passes_per_pallet(1-2) ";
  if (err.length()) { http.send(400, "text/plain", "bad value: " + err); return; }
  cfg = n;
  saveSettings();
  Serial.printf("Config rev %lu from %s\n", (unsigned long)cfgRev, http.client().remoteIP().toString().c_str());
  http.send(200, "application/json", configJson());
}

void handleConfigReset() {
  if (!authorized()) return;
  prefs.begin("rpb", false);
  prefs.clear();
  prefs.putUInt("load_id", nextLoadId);   // keep load ids unique
  prefs.end();
  defaultSettings();
  cfgRev = 0;
  Serial.println("Config reset to config.h defaults");
  http.send(200, "application/json", configJson());
}

void onNetEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_CONNECTED:    Serial.println("ETH link up"); break;
    case ARDUINO_EVENT_ETH_GOT_IP:       Serial.printf("ETH IP %s\n", ETH.localIP().toString().c_str()); break;
    case ARDUINO_EVENT_ETH_DISCONNECTED: Serial.println("ETH link down"); break;
    default: break;
  }
}

// ================= Setup / loop =================
void setup() {
  Serial.begin(115200);
  delay(200);
  loadSettings();
  Serial.printf("\nRFID panel box %s fw %s (stand-alone) cfg rev %lu\n", cfg.door, FW_VERSION, (unsigned long)cfgRev);

  // Relays first: red only, so the door is safe from power-up
  Wire.begin(I2C_SDA, I2C_SCL);
  relayMask = 1 << RELAY_RED;
  writeRelays(true);

  uint32_t now = millis();
  for (int i = 0; i < 8; i++) {
    pinMode(DI_PINS[i], INPUT_PULLUP);
    diRaw[i] = diStable[i] = readActive(DI_PINS[i]);
    diChangeMs[i] = now;
  }
  truckEdgeMs = now;
  stateSinceMs = now;

  Serial1.begin(RS485_BAUD, SERIAL_8N1, RS485_RX, RS485_TX);
  Serial1.setPins(RS485_RX, RS485_TX, -1, RS485_DE);
  Serial1.setMode(UART_MODE_RS485_HALF_DUPLEX);

  Network.onEvent(onNetEvent);
  ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI2_HOST,
            ETH_SCK, ETH_MISO, ETH_MOSI);
  if (USE_STATIC_IP) {
    ETH.config(IPAddress(STATIC_IP), IPAddress(GATEWAY_IP),
               IPAddress(SUBNET_MASK), IPAddress(DNS_IP));
  }

  http.on("/", handleRoot);
  http.on("/status", handleStatus);
  http.on("/loads", handleLoads);
  http.on("/config", HTTP_GET, handleConfigGet);
  http.on("/config", HTTP_POST, handleConfigPost);
  http.on("/config/reset", HTTP_POST, handleConfigReset);
  const char* hdrs[] = {"X-Api-Key"};
  http.collectHeaders(hdrs, 1);
  http.onNotFound([]() { http.send(404, "text/plain", "not found"); });
  http.begin();

  // Reboot if the loop ever hangs
  esp_task_wdt_config_t wdt = {
    .timeout_ms = WDT_TIMEOUT_S * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true,
  };
  esp_task_wdt_reconfigure(&wdt);
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();
  uint32_t now = millis();
  readInputs(now);
  runLogic(now);
  updateOutputs(now);
  rs485Send(now);
  rs485Read(now);
  tempPoll(now);

  netUp = ETH.linkUp() && ETH.localIP() != IPAddress(0, 0, 0, 0);
  static bool ntpStarted = false;
  if (netUp && !ntpStarted && strlen(NTP_SERVER)) { configTime(0, 0, NTP_SERVER); ntpStarted = true; }
  if (!timeOk && time(nullptr) > 1700000000) { timeOk = true; Serial.println("Clock set (NTP)"); }
  http.handleClient();
  updateStatusLed();
}
