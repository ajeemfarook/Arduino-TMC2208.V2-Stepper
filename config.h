// ╔══════════════════════════════════════════════════════════════════╗
// ║              config.h — PIN MAP                                 ║
// ╚══════════════════════════════════════════════════════════════════╝
#pragma once

// ── STEP / DIR / EN ─────────────────────────────────────────────────
#define STEP_PIN      12
#define DIR_PIN       13
#define EN_PIN        11    // TMC2208 standalone: active-LOW enable

// ── DIR LOGIC ───────────────────────────────────────────────────────
// DIR HIGH = forward toward A5 / motor end / position decreases
// DIR LOW  = backward toward A4 / home end / position increases

// ── JOG BUTTONS ─────────────────────────────────────────────────────
#define BTN_FORWARD   A1
#define BTN_BACKWARD  A2

// ── LIMIT SWITCHES (active-LOW, internal pull-up) ────────────────────
#define LIMIT_MIN     A5    // A5 physical reference: 36 cm
#define LIMIT_HOME    A4    // A4 physical reference: 132 cm

// ── OPTIONAL: participant confirm button (depth-match task) ──────────
// Wire a button between BTN_MATCH and GND (same wiring style as the jog
// buttons). Pressing it reports BTN:MATCH over serial; the operator
// console logs a "match" event with the rail position at that instant.
// Only registers while the rail is at rest — the firmware blocks during moves.
#define BTN_MATCH     A3

// ── OPTIONAL: PowerRef 3 event triggers ──────────────────────────────
// The PowerRef 3 "Logging external events" option (Plusoptix; manual §8)
// marks events in its log file when it receives "sXX" commands, 115200 8N1,
// through an FTDI USB-TTL converter plugged into the PowerRef's USB port.
// Wiring: FTDI converter RX → Arduino pin 1 (TX), GND ↔ GND (5 V TTL,
// no null modem). The PowerRef sees all rail serial traffic and ignores
// anything that is not a lowercase "sXX" command.
// Event codes: 01 move start · 02 move end · 03 match · 04 marker · 05 estop
#define PR_EVT_MOVE_START "s01"
#define PR_EVT_MOVE_END   "s02"
#define PR_EVT_MATCH      "s03"
#define PR_EVT_MARKER     "s04"
#define PR_EVT_ESTOP      "s05"
#define PR_ENABLED 1
#if PR_ENABLED
  #define PR_OUT(evt) do { Serial.println(F(evt)); } while (0)
#else
  #define PR_OUT(evt) do {} while (0)
#endif

// ── LCD KEYPAD SHIELD ────────────────────────────────────────────────
#define LCD_RS   8
#define LCD_EN   9
#define LCD_D4   4
#define LCD_D5   5
#define LCD_D6   6
#define LCD_D7   7
#define LCD_BTN  A0

// LCD button ADC thresholds
#define BTN_RIGHT_MAX    50
#define BTN_UP_MAX      195
#define BTN_DOWN_MAX    380
#define BTN_LEFT_MAX    555
#define BTN_SELECT_MAX  790
// 0=RIGHT 1=UP 2=DOWN 3=LEFT 4=SELECT -1=none

// ── DISPLAY ──────────────────────────────────────────────────────────
#define DISPLAY_PERIOD_MS  200
