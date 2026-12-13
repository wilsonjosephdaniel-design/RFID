# Status API - panel box (fw 2.0.0)

The box runs its own lights. The network is only for looking at it. Nothing here can change a light.

| URL | Returns |
|---|---|
| `http://<box-ip>/` | Simple status page, refreshes every 2 s (phone or PC browser) |
| `http://<box-ip>/status` | JSON below. `Access-Control-Allow-Origin: *`, no caching |

Find `<box-ip>` in the router's DHCP list (MAC starts with an Espressif prefix), on the Serial log
(`ETH IP ...`), or set `USE_STATIC_IP` in `config.h`.

## /status JSON
```json
{
  "door": "door04", "fw": "2.0.0", "mac": "F4:12:FA:00:00:00", "ip": "192.168.1.104", "uptime_s": 5321,
  "state": "loading", "state_s": 42, "light": "green", "blink": false, "buzzer": false, "reader": true,
  "truck": true, "beam": true, "button": false, "ack": false, "maint": false,
  "di": [1,1,0,0,0,0,0,0], "relays": [0,0,1,0,0,1,0,0], "relay_ok": true,
  "trucks": 7, "loads": 19, "alarms": 0
}
```

| Field | Meaning |
|---|---|
| `state` | `boot` (first 2 s), `empty`, `docked`, `loading`, `maint`, `beam_no_truck` |
| `state_s` | Seconds in the current state |
| `light` / `blink` | `red` / `yellow` / `green`; `blink` true in maint |
| `reader` | CH6 closed = reader GPI1 triggered (only while green) |
| `truck` | Filtered truck present (2 s on, 3 s off). `di[0]` is the raw input |
| `beam` | Forklift beam broken right now |
| `relay_ok` | false = relay board not answering - lights are NOT being driven. Treat as a fault |
| `trucks` / `loads` / `alarms` | Counts since power-up (reset on reboot) |

## Light logic (in the firmware)
| Condition | Light | Reader (CH6) |
|---|---|---|
| Power-up, first 2 s | red | off |
| No truck (beam or not) | red | off |
| Truck docked, beam clear | amber | off |
| Truck + beam broken | green, held 2 s after the beam clears | on |
| MAINT key on (DI5) | amber blinking | off |

Buzzer: chirp when a truck docks; beep (max 30 s, ACK silences) while the beam is broken with no truck.
Turn off with `CHIRP_ON_TRUCK` / `ALARM_BEAM_NO_TRUCK` in `config.h`.

## Polling from the inventory app
- Poll each box's `/status` every 1-2 s from the app's **backend** and pass the result to the page.
  A browser page served over https cannot fetch `http://` box addresses (mixed content).
- No answer for ~5 s = show the door as **offline**. The light still works without the network.
- `relay_ok: false` = show as **fault**.
- The app is read-only. There are no commands.
