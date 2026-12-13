# Status + settings API - panel box (fw 2.3.0)

The box runs its own lights. Over the network you can look at it and change a few settings.
Nothing here can turn on a light or the reader.

| URL | Returns |
|---|---|
| `http://<box-ip>/` | Simple status page, refreshes every 2 s (phone or PC browser) |
| `http://<box-ip>/status` | JSON below. `Access-Control-Allow-Origin: *`, no caching |
| `GET /config` | Current settings (JSON) |
| `POST /config` | Change settings - needs the API key (see below) |
| `POST /config/reset` | Back to the `config.h` defaults - needs the API key |

Find `<box-ip>` in the router's DHCP list (MAC starts with an Espressif prefix), on the Serial log
(`ETH IP ...`), or set `USE_STATIC_IP` in `config.h`.

## /status JSON
```json
{
  "door": "door04", "fw": "2.3.0", "mac": "F4:12:FA:00:00:00", "ip": "192.168.1.104", "uptime_s": 5321,
  "state": "loading", "state_s": 42, "light": "green", "blink": false, "buzzer": false, "reader": true,
  "truck": true, "beam": true, "button": false, "ack": false, "maint": false,
  "di": [1,1,0,0,0,0,0,0], "relays": [0,0,1,0,0,1,0,0], "relay_ok": true,
  "trucks": 7, "loads": 19, "alarms": 0, "cfg_rev": 3, "epoch": 1797163200,
  "load_id": 142, "load_passes": 12, "load_pallets_est": 6, "last_load_id": 141,
  "temp_f": 38.5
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
| `cfg_rev` | Settings revision; goes up on every saved change (0 = factory defaults) |
| `epoch` | Box clock, UTC seconds (NTP). 0 = clock not set - use your own clock |
| `load_id` / `load_passes` / `load_pallets_est` | The truck docked now (0 = none) |
| `temp_f` | Door / trailer temperature, deg F. `null` = no sensor or not answering |
| `last_load_id` | Newest finished load - if it's higher than what you have, fetch `/loads` |

## /loads - one record per truck (for trips vs RFID reads)
A load starts when the truck is seen (amber) and ends when it leaves (red).
A **pass** is one forklift trip through the beam. Breaks less than `trip_gap_ms` apart count as
one pass (mast, then pallet). With one beam a pallet is usually 2 passes (in loaded, out empty),
so `pallets_est = passes / passes_per_pallet`.

`GET /loads?since=141` returns finished loads with id > 141 (box keeps the last 32, in RAM -
lost on reboot, so poll at least every few minutes), plus the open one:
```json
{"door":"door04","uptime_s":86400,"epoch":1797163200,"passes_per_pallet":2,
 "loads":[{"id":142,"open":false,"start_up_s":80000,"end_up_s":82410,
   "start_epoch":1797156800,"end_epoch":1797159210,"dwell_s":2410,"wait_s":180,
   "green_s":1325,"greens":36,"passes":36,"pallets_est":18,"alarms":0,
   "temp_min_f":36.1,"temp_max_f":41.9,"temp_avg_f":38.4,"temp_samples":241}],
 "current":null}
```

| Field | Meaning |
|---|---|
| `id` | Load number, unique per box (kept across reboots) |
| `start_epoch` / `end_epoch` | UTC; 0 if the box has no clock - then use `start_up_s` / `end_up_s` with `uptime_s` |
| `dwell_s` | Truck at the door (detention / dwell) |
| `wait_s` | Docked to first green (waiting for a forklift); -1 = never went green |
| `green_s` / `greens` | Total green time / number of green periods (reader on) |
| `passes` / `pallets_est` | Forklift passes / estimated pallets |
| `temp_min_f` / `temp_max_f` / `temp_avg_f` | Temperature while the truck was docked (read every 10 s); `null` if no sensor |

**Trips vs RFID reads (GielowONE):** take the RFID service's moves for this door's reader between
`start_epoch` and `end_epoch` (or during green), count pallets, and compare with `pallets_est`.
Flag the load when they differ - e.g. 18 pallets through the door, 16 read = 2 tags missed.
A second beam later can give direction (in vs out) and make the count exact.

## Light logic (in the firmware)
| Condition | Light | Reader (CH6) |
|---|---|---|
| Power-up, first 2 s | red | off |
| No truck (beam or not) | red | off |
| Truck docked, beam clear | amber | off |
| Truck + beam broken | green, held 2 s after the beam clears | on |
| MAINT key on (DI5) | amber blinking | off |

Buzzer: chirp when a truck docks; beep (stops after `alarm_max_ms`, ACK silences) while the beam is broken with no truck.
Turn off with `CHIRP_ON_TRUCK` / `ALARM_BEAM_NO_TRUCK` in `config.h`.

## Polling from the inventory app
- Poll each box's `/status` every 1-2 s from the app's **backend** and pass the result to the page.
  A browser page served over https cannot fetch `http://` box addresses (mixed content).
- No answer for ~5 s = show the door as **offline**. The light still works without the network.
- `relay_ok: false` = show as **fault**.
- The app is read-only. There are no commands.

## Settings (GielowONE → box)
Saved in the board's flash, so they survive power loss. Take effect immediately, no reboot.

| Field | Default | Allowed | What it does |
|---|---|---|---|
| `door` | `door04` | 1-15 chars, A-Z a-z 0-9 - _ | Door name on the page / JSON |
| `chirp_on_truck` | true | true/false | Chirp when a truck docks |
| `alarm_beam_no_truck` | true | true/false | Beep while the beam is broken at an empty door |
| `truck_on_ms` | 2000 | 500-30000 | Truck seen this long → amber |
| `truck_off_ms` | 3000 | 500-60000 | Truck gone this long → red |
| `green_hold_ms` | 2000 | 0-10000 | Green (and reader) held after the beam clears |
| `chirp_ms` | 200 | 50-2000 | Length of the truck-docked chirp |
| `beep_ms` | 250 | 100-2000 | Alarm beep on time = off time (smaller = faster beeping) |
| `alarm_max_ms` | 30000 | 1000-120000 | Alarm stops by itself after this (ACK stops it sooner) |
| `blink_ms` | 500 | 200-2000 | Maint amber blink on time = off time |
| `trip_min_ms` | 100 | 0-5000 | Beam breaks shorter than this are ignored |
| `trip_gap_ms` | 1000 | 0-10000 | Breaks closer together than this = one pass |
| `passes_per_pallet` | 2 | 1-2 | 2 with one beam (in + out); 1 if only loaded trips break it |

`GET /config`:
```json
{"door":"door04","chirp_on_truck":true,"alarm_beam_no_truck":true,"truck_on_ms":2000,
 "truck_off_ms":3000,"green_hold_ms":2000,"chirp_ms":200,"beep_ms":250,"alarm_max_ms":30000,
 "blink_ms":500,"trip_min_ms":100,"trip_gap_ms":1000,"passes_per_pallet":2,
 "rev":3,"writable":true}
```

`POST /config` - form-encoded, send only the fields you change. Every value is checked first; one bad value
rejects the whole request (400) and nothing changes. Reply = the new settings JSON.
```
POST http://192.168.1.104/config
X-Api-Key: <CONFIG_KEY>
Content-Type: application/x-www-form-urlencoded

chirp_on_truck=false&green_hold_ms=3000
```
```bash
curl -H "X-Api-Key: $KEY" -d "chirp_on_truck=false&green_hold_ms=3000" http://192.168.1.104/config
```
C# (GielowONE server):
```csharp
var req = new HttpRequestMessage(HttpMethod.Post, $"http://{boxIp}/config") {
    Content = new FormUrlEncodedContent(new Dictionary<string, string> {
        ["chirp_on_truck"] = "false", ["green_hold_ms"] = "3000" })
};
req.Headers.Add("X-Api-Key", boxKey);                 // from server config, never in the browser
var resp = await http.SendAsync(req);                 // 200 = saved, 400 = bad value, 401/403 = key/IP
```

Security
- The key is set at flash time in `firmware/rfid_panel_box/secrets.h` (copy `secrets.h.example`; not in git).
  No key = settings are read-only.
- `CONFIG_SERVER_IP` in `secrets.h` locks changes to the company server's address.
- Plain HTTP: keep the boxes on the plant VLAN and only let the server reach port 80.
- Only GielowONE's **server** calls `POST /config`. Its web page talks to the server, never to the box,
  so the key never reaches a browser. Log who changed what (the box only logs the IP on Serial).

Suggested GielowONE screen: one row per door (from `/status`), an Edit button that opens the ten settings
(from `/config`), Save → server POSTs to that box → show the returned `rev`. A box that was replaced
comes up on the `config.h` defaults (`rev` 0): the server can re-send its saved settings when it sees that.

## Temperature sensor (optional, fw 2.3.0)
A Modbus RTU sensor shares the RS485 pair with the relay board (A to A, B to B, 12 V power).
The POE board reads it every 10 s in the gap between relay frames. Defaults in `config.h`
match the common XY-MD02 / SHT20 type: 9600 8N1, address 1, function 4, register 1, temp as
signed tenths of deg C (the box converts to deg F). A cable-probe Modbus sensor works too if
its address/function/register are set in `config.h`. Leave the sensor's address off 36.
