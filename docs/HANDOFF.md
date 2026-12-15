# Panel box handoff - Dec 15, 2026

Read this first if you are a new session picking up the dock-door panel box work.
Then read `CLAUDE.md` (hard rules), `docs/STATUS_API.md` (network API) and
`firmware/rfid_panel_box/rfid_panel_box.ino`.

## What the box does (stand-alone)
The box runs the stack light by itself from two sensors. It does **not** talk to the reader over
the network, to MQTT, or to the MERP/RFID service. GielowONE only **reads** it (`/status`, `/loads`)
and may change settings (`POST /config` with an API key). No network command may turn on a light
or the reader.

| Truck sensor (DI1) | Forklift beam (DI2) | Light | Relay CH6 (reader trigger) |
|---|---|---|---|
| clear | any | RED only | open |
| tripped 2 s | clear | YELLOW, one chirp | open |
| tripped | broken (green holds 2 s after clear) | GREEN | **closed - reader reads** |
| clear | broken | RED + beeps (Ack button silences, 30 s max) | open |
| Maint key (DI5) | - | YELLOW blinking | open |

Exactly one lamp on at a time. Red at power-up. Truck gone 3 s → red. All times are settings.

## Hardware actually on the bench (differs from the original plan)
Original plan / rev 9 sheets W1-W5: one **ESP32-S3-POE-ETH-8DI-8RO**. The bench uses **two boards**:

| | Board | Role | Firmware |
|---|---|---|---|
| K1 | Waveshare **ESP32-S3-POE-ETH-8DI-8DO** | Brain: sensors, logic, web page. PoE powered. | `firmware/rfid_panel_box` |
| K2 | Waveshare **ESP32-S3-Relay-6CH** | Drives lamps/buzzer/reader trigger. Powered from 12 V (DC 7-36V terminal, top edge). | `firmware/relay_6ch_slave` |

- **Link:** RS485 9600 baud, A-A / B-B. K1 sends `$RPB,<mask hex>,<seq>*<xor>` every 200 ms or on change,
  K2 answers `$ACK,...`. K2 shows red only if it hears nothing for 2 s, and never two lamps or the
  reader without green (`sanitize()`).
- **Relay channels:** CH1 red, CH2 amber, CH3 green, CH4 buzzer, CH5 spare, CH6 reader trigger.
- **Relay terminals:** with the board as in Waveshare's photo (screws along the bottom, CH1 at the right),
  each channel is **NO / COM / NC left to right**. The bench board sits sideways with CH1 at the bottom,
  so each channel reads **top NO, middle COM, bottom NC**. Lamps: color wire → NO, COM → +12 V
  (CH1-CH4 COMs jumpered), tower common (black) → 0 V. NC empty.
- **K1 Digital Inputs row** (left → right): COM, GND, 8, 7, 6, 5, 4, 3, 2, 1. DI1 is next to the 7-36V
  block. **COM → +12 V** for NPN sensors (PNP would need COM → 0 V). GND and 7-36V stay empty.
- **Truck sensor B1:** DIHOOL M16 laser, NPN NO. BN +12 V, BU 0 V, BK → DI1. Working on the bench.
- **Forklift beam B2:** JUTAI IRR-7M. RD +12 V, BK 0 V, WH (COM) 0 V, GN (NO) → DI2, YE taped.
  Swap GN/YE if it reads backwards. Not confirmed on the bench yet.
- **Bench network:** K1 IP 192.168.1.218 (DHCP), MAC A2:CB:8F:C2:63:F1. USB: COM18 = K1, COM17 = K2
  (on the Windows tablet).

## Firmware status
| File (`firmware/bin/`) | Flashed? | Notes |
|---|---|---|
| `RELAY_6CH_slave_v1.0.0_FLASH_AT_0x0.bin` | Yes, K2 | Verified: answering over RS485 |
| K1 fw **2.1.0** | Yes, K1 | Verified: red, truck → yellow, status page, Relay-6CH "answering". Red and yellow lamps light. |
| `POE_8DI8DO_panel_box_v2.3.0_FLASH_AT_0x0.bin` | **No** | Built, compiles clean, untested. Adds `/loads` (per-truck load log: dwell, wait, green time, beam passes, pallets_est) and an optional Modbus temperature sensor on the RS485 pair. |

Owner said "don't do this yet" for forklift tags / GielowONE / more features - **ask before building
anything new or flashing 2.3.0**.

**Flashing:** Edge → https://espressif.github.io/esptool-js/ → 115200 baud → Connect → address **0x0**
(not the default 0x1000) → Program → press RESET. If Connect hangs: hold BOOT, tap RESET, release BOOT.
Close the esptool **Console** and unplug USB afterwards: an open console resets the board over and over
(`rst:0x15 USB_UART_CHIP_RESET`) and Ethernet never comes up.

**Building:** arduino-cli 1.3.1 + esp32 core 3.3.12, board `esp32:esp32:esp32s3:CDCOnBoot=cdc`,
`--warnings all`. Merged image = `*.ino.merged.bin`, trailing 0xFF trimmed. Never commit `secrets.h`
(repo is public; it holds `CONFIG_KEY`).

## Reader trigger wiring (relay CH6)
**WYUAN (current reader), 12-pin GPIO:** pin 12 GPI1+ → +12 V always (fused); pin 11 GPI1− → CH6 NO;
CH6 COM → 0 V. CH6 closes on green → pin 11 drops to 0 V → reader reads (trigger mode).

**Impinj R700 (planned for some production lines / doors), 9-pin Phoenix 3.81 mm GPIO** -
diagram `docs/wiring/r700/r700_trigger.png`:

| R700 pin | To |
|---|---|
| 3 IN 0 | CH6 NO |
| 8 V MINUS | 0 V |
| 9 V PLUS | +12 V via F2 0.5 A |
| 1 +5V out | **never connect** |
| 2, 4, 6, 7 | empty |
| CH6 COM | +12 V via F1 0.5 A |

- Opposite of the WYUAN: IN 0 sits at 0 V and goes to 12 V to read (input high 3-30 V, low 0-0.8 V).
- R700 is powered by **PoE+ (802.3at)**, not the 12 V supply.
- R700 settings: IN 0 rising → start inventory, falling → stop (or 2 s timeout).
- **R700 output → box** (e.g. a future wrong-door alarm): R700 outputs *source* V PLUS − 0.5 V, but box
  inputs need 0 V (COM is +12 V for the NPN sensors). Use a 12 V interposing relay K3:
  OUT 0 → coil A1, A2 → 0 V, contact 14 → box DI6, 11 → 0 V. Don't move box COM to 0 V (breaks B1).
- Production lines have no truck, so the dock logic doesn't fit there; it would need a separate
  "line mode" in the firmware. Not built.
- Pinout is from Impinj's R700 datasheets; check the GPIO table for the exact R700 revision.

## Docs and drawings
| Path | What |
|---|---|
| `docs/wiring/bench/bench_wiring.png/.pdf` | **Current two-board bench wiring** (K1, K2, sensors, tower, WYUAN trigger) |
| `docs/wiring/r700/r700_trigger.png/.pdf` | Impinj R700 trigger from CH6, optional K3 |
| `docs/wiring/RFID_Panel_Box_Wiring_rev9.pdf` (W1-W5) | Production box, **single 8DI-8RO board** - not yet redrawn for two boards |
| `docs/STATUS_API.md` | `/status`, `/loads`, `/config` fields and examples |
| `firmware/bin/README.md` | Flashing steps |
| `tablet/forklift_capture.html` | Edge page for the forklift tablet: polls `/status`, takes a camera picture every N s while green |
| `docs/controls/png/` | Concept images (door view, operator station, storyboard, dashboard) |

Diagrams are generated: `python3 <name>.py && node render.js` (Playwright, already installed).

## Parked ideas (not started - ask first)
- **Trips vs RFID reads:** box counts beam passes per truck (in 2.3.0); GielowONE compares with the MERP
  service's moves for that door/time. One beam = ~2 passes per pallet; a second beam (DI6) would give direction.
- **Wrong-door alert to the loader:** MERP already detects wrong-door pallets (RFID Health Report) but
  nobody at the door is told. Options that keep the box stand-alone: MERP pulses the reader's output →
  box input → strobe on CH5 + distinct buzzer; and/or a message on the forklift tablet. Alert once per
  pallet per load (the report shows repeats).
- **Forklift RFID tags:** on-metal UHF tag per forklift; MERP ignores them for moves and logs them;
  GielowONE ties pallets to forklift/driver. No box change.
- **Temperature:** Modbus RS485 sensor (2.3.0 supports XY-MD02 type) or an RS485 IR sensor, 20:1 optics,
  aimed into the trailer at the floor/load (not bare aluminum).
- **GielowONE / MERP code is not on GitHub** (owner's PC, `C:\dev\ERP`). Repos reachable: `RFID`,
  `CartInventory` (WinForms, unrelated), `RFIDScaleMiddleware` (early scale-reader stub).

## Open checks
- Green: wire CH3 + JUTAI on DI2, test truck + beam → green and CH6 click.
- Meter the stack-light common (drawn as −; if +, swap the bus wires on COM 1-4 and the common).
- DIHOOL NPN vs PNP (listing says NPN; owner thought PNP) - bench behaviour says NPN wiring works.
- Waveshare docs (waveshare.com) are blocked in the cloud session's network; owner declined allowing it.
