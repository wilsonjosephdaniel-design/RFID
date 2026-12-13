// Per-door settings. Edit this file only when flashing a new box.
#pragma once

// ---- Door ----
#define DOOR_ID        "door04"        // default; can be changed remotely (POST /config)

// ---- Network (status page only - lights work without it) ----
#define USE_STATIC_IP  false
#define STATIC_IP      192, 168, 1, 104
#define GATEWAY_IP     192, 168, 1, 1
#define SUBNET_MASK    255, 255, 255, 0
#define DNS_IP         192, 168, 1, 1
#define HTTP_PORT      80              // http://<box-ip>/  and  /status

// ---- Defaults below can be changed remotely and are then kept in flash ----

// ---- Light timing (ms) ----
#define TRUCK_ON_MS    2000   // truck must be seen this long before amber
#define TRUCK_OFF_MS   3000   // truck must be gone this long before red
#define GREEN_HOLD_MS  2000   // stay green this long after the beam clears

// ---- Buzzer ----
#define CHIRP_ON_TRUCK       true   // short chirp when a trailer docks
#define ALARM_BEAM_NO_TRUCK  true   // beep while beam is broken at an empty door
#define CHIRP_MS       200    // chirp length
#define BEEP_MS        250    // alarm beep: on this long, off this long
#define ALARM_MAX_MS   30000  // alarm stops by itself after this
#define BLINK_MS       500    // maint amber blink: on / off time

// Load log: forklift passes through the beam per truck
#define TRIP_MIN_MS        100     // a break shorter than this is ignored
#define TRIP_GAP_MS        1000    // breaks closer than this = same pass
#define PASSES_PER_PALLET  2       // one beam: in loaded + out empty = 2

// Clock for load times (UTC). "" = no clock, uptime only.
#define NTP_SERVER         "pool.ntp.org"

// ---- Inputs ----
// Opto inputs read LOW when the input is driven (NPN sinking / contact closed).
// Flip if a bench test reads backwards.
#define INPUT_ACTIVE_LOW true

// ---- Remote settings (POST /config) ----
// Key and server IP live in secrets.h (not in git). Copy secrets.h.example.
// No key = settings are read-only over the network.
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef CONFIG_KEY
#define CONFIG_KEY       ""
#endif
#ifndef CONFIG_SERVER_IP
#define CONFIG_SERVER_IP ""   // e.g. "192.168.1.50" = only the company server may change settings
#endif
