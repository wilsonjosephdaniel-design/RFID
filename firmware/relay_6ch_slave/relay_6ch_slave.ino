/*
  Relay-6CH slave - Waveshare ESP32-S3-Relay-6CH
  ------------------------------------------------
  Board package : esp32 by Espressif Systems 3.x
  Board         : ESP32S3 Dev Module, USB CDC On Boot = Enabled

  Does no logic. Copies the relay pattern the panel box (POE-ETH-8DI-8DO)
  sends over RS485 onto its six relays and answers each message.

    CH1 red lamp   CH2 amber lamp   CH3 green lamp
    CH4 buzzer     CH5 spare        CH6 U1 reader trigger (C = 0 V, NO = pin 11)

  Safety
    - Red only at power-up and whenever no valid message for 2 s.
    - Never two lamps: if a message asks for more than one, red only.
    - Reader trigger (CH6) only allowed together with green.
*/

#include <Arduino.h>
#include <esp_task_wdt.h>

#define FW_VERSION "1.0.0"

const uint8_t RELAY_PINS[6] = {1, 2, 41, 42, 45, 46};   // CH1-CH6, HIGH = on
#define RS485_TX   17
#define RS485_RX   18
#define RS485_BAUD 9600
#define LED_PIN    38          // on-board WS2812

const uint32_t LINK_TIMEOUT_MS = 2000;
const uint8_t  SAFE_MASK = 0x01;          // red only
const uint8_t  LAMP_BITS = 0x07, GREEN_BIT = 0x04, READER_BIT = 0x20;

uint8_t mask = SAFE_MASK;
uint32_t lastGoodMs = 0;
bool linkOk = false;
String line;

uint8_t xorSum(const String& body) {
  uint8_t x = 0;
  for (char c : body) x ^= (uint8_t)c;
  return x;
}

// Interlock before anything reaches a relay.
uint8_t sanitize(uint8_t m) {
  m &= 0x3F;
  uint8_t lamps = m & LAMP_BITS;
  if (lamps && (lamps & (lamps - 1))) m = (m & ~LAMP_BITS) | 0x01;   // >1 lamp -> red
  if (!(m & GREEN_BIT)) m &= ~READER_BIT;                           // reader only on green
  return m;
}

void apply(uint8_t m) {
  for (int i = 0; i < 6; i++) digitalWrite(RELAY_PINS[i], (m >> i) & 1);
}

void reply(uint8_t m, const String& seq) {
  String body = "ACK," + String(m, HEX) + "," + seq;
  char tail[6];
  snprintf(tail, sizeof(tail), "*%02X\n", xorSum(body));
  Serial1.print("$" + body + tail);
}

// $RPB,<mask hex>,<seq>*<xor hex>
void handleLine(const String& l) {
  int star = l.lastIndexOf('*');
  if (!l.startsWith("RPB,") || star < 0) return;
  String body = l.substring(0, star);
  if (strtoul(l.substring(star + 1).c_str(), nullptr, 16) != xorSum(body)) return;
  int c2 = body.indexOf(',', 4);
  if (c2 < 0) return;
  uint8_t m = sanitize((uint8_t)strtoul(body.substring(4, c2).c_str(), nullptr, 16));
  if (m != mask) Serial.printf("Relays -> %02X\n", m);
  mask = m;
  lastGoodMs = millis();
  if (!linkOk) Serial.println("Link OK");
  linkOk = true;
  apply(mask);
  reply(mask, body.substring(c2 + 1));
}

void setup() {
  for (int i = 0; i < 6; i++) { pinMode(RELAY_PINS[i], OUTPUT); }
  apply(SAFE_MASK);                       // red from power-up
  Serial.begin(115200);
  Serial1.begin(RS485_BAUD, SERIAL_8N1, RS485_RX, RS485_TX);
  delay(200);
  Serial.printf("\nRelay-6CH slave fw %s - red until the panel box talks\n", FW_VERSION);
  rgbLedWrite(LED_PIN, 24, 0, 0);

  esp_task_wdt_config_t wdt = { .timeout_ms = 10000, .idle_core_mask = 0, .trigger_panic = true };
  esp_task_wdt_reconfigure(&wdt);
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '$') { line = ""; continue; }
    if (c == '\r') continue;
    if (c == '\n') { handleLine(line); line = ""; continue; }
    if (line.length() < 40) line += c;
  }

  if (linkOk && millis() - lastGoodMs > LINK_TIMEOUT_MS) {
    linkOk = false;
    mask = SAFE_MASK;
    apply(mask);
    Serial.println("No message for 2 s -> red only");
  }

  static bool lastLed = !linkOk;
  if (linkOk != lastLed) {
    lastLed = linkOk;
    if (linkOk) rgbLedWrite(LED_PIN, 0, 24, 0); else rgbLedWrite(LED_PIN, 24, 0, 0);
  }

  static uint32_t lastRefresh = 0;          // re-drive pins once a second
  if (millis() - lastRefresh > 1000) { lastRefresh = millis(); apply(mask); }
}
