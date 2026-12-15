# RFID Panel Box — Claude Code handoff

You are picking up firmware work for Gielow Pickles' dock-door RFID panel boxes.
Latest state (two-board bench, R700 trigger, what is flashed): `docs/HANDOFF.md`.
Read `README.md` first, then `docs/STATUS_API.md`, then `firmware/rfid_panel_box/rfid_panel_box.ino`.

## What to do (in order)

1. **Toolchain.** Arduino IDE 2.x (or arduino-cli). Install:
   - Board package: `esp32` by Espressif Systems, **3.x** (the W5500 Ethernet path in `ETH.h`
     needs 3.x; the 2.0.12 core from Waveshare's older docs will NOT compile this sketch).
   - No extra libraries (fw 2.0.0 dropped MQTT).
   - Board: ESP32S3 Dev Module. Enable `USB CDC On Boot` so Serial works over the USB-C port.
2. **Verify pins against the real board.** The sketch uses the pin map from the Waveshare wiki
   (https://www.waveshare.com/wiki/ESP32-S3-ETH-8DI-8RO): W5500 on MOSI 13 / MISO 14 / SCLK 15 / CS 16 / INT 12,
   relays via TCA9554 on I2C SDA 42 / SCL 41 (addr 0x20), DI1-DI8 on GPIO 4-11. Compare with Waveshare's own
   demo sketch for this board and fix anything that differs. ETH_RST (39) is a guess - confirm.
3. **Compile, flash, bench test** (README "Bench test"). Fix whatever doesn't work. Keep the fail-safe
   behaviour (red on boot, cut truck wire = red) - that is a safety feature, not a bug.
4. **Per-door config** lives in `config.h`: `DOOR_ID`, optional static IP, timings. Don't add Wi-Fi; the boxes are wired (Ethernet + PoE).
5. Status page `/` and `/status` JSON (fw version, MAC, inputs, light). OTA is not required.

## Hard rules
- Stand-alone (owner's decision, Dec 2026): the box runs the light logic itself. It does not talk to the
  reader, MQTT or the MERP/RFID service. GielowONE reads `/status` and may change settings via
  `POST /config` (API key). Never add a network command that turns on a light or the reader.
- Exactly one light on at a time (red / yellow / green) - never two.
- Green only while a truck is docked and the beam is (or was within 2 s) broken. Red is the default.
- The board is PoE-powered. Leave the 7-36 V input alone in docs and wiring.
- US units in notes; short comments.
