// ╔══════════════════════════════════════════════════════════════════╗
// ║              calib.h — CALIBRATION FILE                         ║
// ║  Creality 42-34 + TMC2208 v2 standalone                         ║
// ║  MS1=0 MS2=0 → 8x microstep | 20-tooth GT2 belt                 ║
// ╚══════════════════════════════════════════════════════════════════╝
#pragma once

// ── MECHANICAL ──────────────────────────────────────────────────────
// 1.8° motor = 200 full steps/revolution
// 20-tooth GT2 pulley × 2 mm pitch = 40 mm/revolution
// 8x microstepping: 200 × 8 = 1600 microsteps/revolution
// Travel/revolution = 40 mm = 4 cm
// Steps/cm = 1600 / 4 = 400
#define MOTOR_STEPS_PER_REV   200
#define BELT_TEETH            20
#define BELT_PITCH_MM         2.0f
#define MICROSTEPS            8

#define STEPS_PER_CM \
  ((float)(MOTOR_STEPS_PER_REV * MICROSTEPS) / \
   ((float)(BELT_TEETH) * BELT_PITCH_MM / 10.0f))

// ── MANUALLY MEASURED PHYSICAL RAIL COORDINATES ─────────────────────
// A5 / motor end = 36 cm
// A4 / home end  = 132 cm (verified against plate: +1 cm)
// Effective travel = 95 cm
#define NOMINAL_MIN_CM       36.0f
#define NOMINAL_MAX_CM      132.0f
#define NOMINAL_SPAN_CM     (NOMINAL_MAX_CM - NOMINAL_MIN_CM)

// ── RUNTIME LIMITS ──────────────────────────────────────────────────
extern float railMinCM;
extern float railMaxCM;
extern float railHomeCM;

#define MIN_RAIL_CM          railMinCM
#define MAX_RAIL_CM          railMaxCM
#define HOME_POSITION_CM     railHomeCM

// ── A5 SWITCH OFFSET ────────────────────────────────────────────────
#define MIN_SWITCH_OFFSET_CM 0.0f

// ── SWITCH BACKOFF / TAP ────────────────────────────────────────────
#define BACKOFF_CM           0.2f
#define PULLOFF_CM           0.3f    // gap before the slow second touch
#define TAP_DISTANCE_CM      0.5f
#define HOME_NEAR_CM         0.5f

// ── CALIBRATION SANITY TOLERANCE ────────────────────────────────────
#define CAL_TOLERANCE_CM     0.5f

// ── CALIBRATION SAFETY TIMEOUT ──────────────────────────────────────
#define CAL_MAX_STEPS \
  ((long)((NOMINAL_SPAN_CM * 1.3f) * STEPS_PER_CM))

// ── MOTION: tune here (Creality 42-34, TMC2208, 8x, 400 steps/cm) ──
#define START_SPEED_CM_S     0.5f
#define JOG_SPEED_CM_S       3.0f    // held button and web jog
#define TAP_SPEED_CM_S       1.5f    // short press, homing pull-off
#define TRAVEL_SPEED_CM_S    3.75f   // presets and GOTO
#define HOME_SPEED_CM_S      2.25f   // first approach to A4
#define TOUCH_SPEED_CM_S     0.75f   // slow second touch
#define RAMP_LEN             512     // steps to speed up or brake; longer = softer

// ── IDLE AUTO-DISABLE ───────────────────────────────────────────────
#define IDLE_TIMEOUT_MS      60000

// ── PRESET POSITIONS (cm) ───────────────────────────────────────────
#define PRESET_A             45.0f
#define PRESET_B             58.0f
#define PRESET_C             81.0f
#define PRESET_D            130.0f

// ── MOTOR CURRENT OVER UART (needs extra wiring, see tmc.h) ─────────
#define TMC_UART             0       // 1 after wiring PDN_UART and installing TMCStepper
#define MOTOR_CURRENT_MA     580     // RMS. Cautious: suits a 0.8 A rated motor
#define HOLD_FRACTION        0.5f    // standstill current as a fraction of run current
#define TMC_R_SENSE          0.11f   // check the resistor value on your driver board
