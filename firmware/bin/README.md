# Ready-to-flash images (no Arduino IDE needed)

| File | Board | Flash at |
|---|---|---|
| `POE_8DI8DO_panel_box_v2.2.0_FLASH_AT_0x0.bin` | ESP32-S3-POE-ETH-8DI-8DO (or -8DI-8RO) - the brain | `0x0` |
| `RELAY_6CH_slave_v1.0.0_FLASH_AT_0x0.bin` | ESP32-S3-Relay-6CH - drives the lights over RS485 | `0x0` |

Flash from Edge or Chrome: https://espressif.github.io/esptool-js/
1. Baudrate **115200** (slow but reliable on these boards). Connect, pick the board's COM port.
   No port / won't connect: hold BOOT, tap RESET, let go of BOOT, then Connect again.
2. Flash Address `0x0`, choose the file, Program. Wait for "Leaving...", then press RESET.

Built from `firmware/rfid_panel_box` and `firmware/relay_6ch_slave` (esp32 core 3.3.12, ESP32S3 Dev Module,
USB CDC On Boot enabled). Each image = bootloader + partition table + program; it wipes saved settings.
RS485: POE A/B → Relay-6CH A/B (A to A, B to B), 9600 baud. Relay board goes red-only if it hears
nothing for 2 s.
