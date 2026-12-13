// Per-door settings. Edit this file only when flashing a new box.
#pragma once

// ---- Door ----
#define DOOR_ID        "door04"        // shows on the status page / JSON

// ---- Network (status page only - lights work without it) ----
#define USE_STATIC_IP  false
#define STATIC_IP      192, 168, 1, 104
#define GATEWAY_IP     192, 168, 1, 1
#define SUBNET_MASK    255, 255, 255, 0
#define DNS_IP         192, 168, 1, 1
#define HTTP_PORT      80              // http://<box-ip>/  and  /status

// ---- Light timing (ms) ----
#define TRUCK_ON_MS    2000   // truck must be seen this long before amber
#define TRUCK_OFF_MS   3000   // truck must be gone this long before red
#define GREEN_HOLD_MS  2000   // stay green this long after the beam clears

// ---- Buzzer ----
#define CHIRP_ON_TRUCK       false  // short chirp when a trailer docks
#define ALARM_BEAM_NO_TRUCK  false  // beep while beam is broken at an empty door

// ---- Inputs ----
// Opto inputs read LOW when the input is driven (NPN sinking / contact closed).
// Flip if a bench test reads backwards.
#define INPUT_ACTIVE_LOW true
