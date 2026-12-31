// ╔══════════════════════════════════════════════════════════════════╗
// ║  Slider.ino  — Camera Slider  (TMC2208 v2 standalone)            ║
// ║                                                                  ║
// ║  FIXES vs previous version:                                      ║
// ║  [1] DIR_PIN logic INVERTED — HIGH=forward, LOW=backward         ║
// ║      (hardware reality was opposite of original assumption)      ║
// ║  [2] homeToZero() direct DIR write corrected (LOW not HIGH)      ║
// ║  [3] calibrateRail() replaces simple homing on startup:          ║
// ║        Step 1 — drive FWD  to A5 (36cm),  back off              ║
// ║        Step 2 — drive BWD  to A4 (132cm), back off              ║
// ║        Step 3 — measure actual rail length, warn if off          ║
// ║        Step 4 — set currentCM = HOME_POSITION_CM                 ║
// ║  [4] Fixed physical coordinates: A5=36cm and A4=132cm          ║
// ║  [5] Belt span is diagnostic only; it cannot change rail limits ║
// ║  [6] Position is reported after the 0.5cm switch backoff        ║
// ║  [7] All WebSerial integration preserved                         ║
// ║                                                                  ║
// ║  COORDINATE SYSTEM                                               ║
// ║    A5 (LIMIT_MIN)  = 36 cm  ← forward/motor end                 ║
// ║    A4 (LIMIT_HOME) = 132 cm ← backward/home end                 ║
// ║    DIR HIGH = forward  → toward A5   (position DECREASES)       ║
// ║    DIR LOW  = backward → toward A4   (position INCREASES)       ║
// ╚══════════════════════════════════════════════════════════════════╝

#include <LiquidCrystal.h>
#include <EEPROM.h>
#include "calib.h"
#include "config.h"

#define WS_JOG_CM      0.05f   // 0.5mm web jog increment
#define WS_SOFT_MIN_CM MIN_RAIL_CM
#define WS_SOFT_MAX_CM MAX_RAIL_CM

#include "WebSerial.h"

// ── LCD ──────────────────────────────────────────────────────────────
LiquidCrystal lcd(LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

// ── Derived constants ────────────────────────────────────────────────
static const int BACKOFF_STEPS = (int)(BACKOFF_CM      * STEPS_PER_CM);
static const int TAP_STEPS     = (int)(TAP_DISTANCE_CM * STEPS_PER_CM);

// ── Runtime rail limits (extern declared in calib.h) ─────────────────
//  Fixed to the manually measured physical coordinates.
//  Belt measurement is diagnostic only and never changes these limits.
float railMinCM  = NOMINAL_MIN_CM;
float railMaxCM  = NOMINAL_MAX_CM;
float railHomeCM = NOMINAL_MAX_CM;

// ── Rail limits set from the web console (persisted in EEPROM) ─────────
// The controller's Calibration panel sends "CAL <min>,<max>"; the values
// are stored here and survive power cycles. Without stored values the
// calib.h defaults apply.
struct RailCal { uint16_t magic; float mn, mx; };
static const uint16_t RAIL_CAL_MAGIC = 0xCA1B;
static void loadRailCal() {
  RailCal d;
  EEPROM.get(0, d);
  if (d.magic == RAIL_CAL_MAGIC && d.mn >= 10.0f && d.mx > d.mn + 5.0f && d.mx <= 250.0f) {
    railMinCM = d.mn; railMaxCM = d.mx; railHomeCM = d.mx;
  }
}
static void saveRailCal() {
  RailCal d = { RAIL_CAL_MAGIC, railMinCM, railMaxCM };
  EEPROM.put(0, d);
}

// ── State ────────────────────────────────────────────────────────────
// NOT static — WebSerial.h needs extern linkage
float    currentCM       = NOMINAL_MAX_CM;   // updated after calibrateRail()

static bool     motorEnabled    = false;
// Set true after calibrateRail() — causes the first homeToZero() call
// (which the web page fires on connect) to skip motion and just confirm
// position. Cleared after that first call so subsequent HOME commands
// work normally.
static uint32_t lastMoveTime    = 0;
static uint32_t lastDisplayTime = 0;

// Debounce state
static int      rawLcdBtn       = -1;
static int      debouncedBtn    = -1;
static uint32_t btnStableTime   = 0;
static bool     btnFired        = false;
static bool     lastRightState  = false;
static const uint16_t BTN_DEBOUNCE_MS = 60;

static bool     lastFwdState    = false;
static bool     lastBwdState    = false;
static uint16_t rampCounter     = 0;

// Smooth physical-button jog state

// currentDir: false = DIR LOW  = backward = toward A4 (132cm, position increases)
//             true  = DIR HIGH = forward  = toward A5 ( 36cm, position decreases)
static bool     currentDir      = false;

// ════════════════════════════════════════════════════════════════════
// ── Limit helpers ────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
inline bool limitMinHit()  { return digitalRead(LIMIT_MIN)  == LOW; }
inline bool limitHomeHit() { return digitalRead(LIMIT_HOME) == LOW; }

#include "motion.h"
#include "tmc.h"

// ════════════════════════════════════════════════════════════════════
// ── Motor enable / disable ───────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
void enableMotor() {
  if (!motorEnabled) {
    digitalWrite(EN_PIN, LOW);
    delayMicroseconds(200);
    motorEnabled = true;
    rampCounter  = 0;
    WS_DBG("MOTOR: ENABLED");
  }
  lastMoveTime = millis();
}

void disableMotor() {
  if (motorEnabled) {
    digitalWrite(EN_PIN, HIGH);
    motorEnabled = false;
    WS_DBG("MOTOR: DISABLED (idle)");
  }
}

// ════════════════════════════════════════════════════════════════════
// ── Direction ────────────────────────────────────────────────────────
//
//  *** BUG FIX ***
//  Original code:  forward ? LOW  : HIGH
//  Fixed code:     forward ? HIGH : LOW
//
//  Reason: on this board DIR_PIN HIGH drives the motor toward A5
//  (the forward/motor end).  The original assumption was inverted.
// ════════════════════════════════════════════════════════════════════
void setDir(bool forward) {
  if (forward != currentDir || !motorEnabled) {
    digitalWrite(DIR_PIN, forward ? HIGH : LOW);   // ← FIXED (was LOW : HIGH)
    delayMicroseconds(2000);
    rampCounter = 0;
    currentDir  = forward;
  }
}

// ════════════════════════════════════════════════════════════════════
// ── Soft-start ramp ──────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
// ════════════════════════════════════════════════════════════════════
// ── Step pulse ───────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
// ════════════════════════════════════════════════════════════════════
// ── Position clamp  (uses MIN_RAIL_CM, not 0) ────────────────────────
// ════════════════════════════════════════════════════════════════════
inline void clampPos() {
  if (currentCM < MIN_RAIL_CM) currentCM = MIN_RAIL_CM;
  if (currentCM > MAX_RAIL_CM) currentCM = MAX_RAIL_CM;
}

// ════════════════════════════════════════════════════════════════════
// ── Display ──────────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
void updateDisplay(const char* msg, bool force = false) {
  uint32_t now = millis();
  if (!force && (now - lastDisplayTime < DISPLAY_PERIOD_MS)) return;
  lastDisplayTime = now;

  int whole = (int)currentCM;
  int frac  = (int)((currentCM - whole) * 10.0f + 0.5f);
  if (frac >= 10) { whole++; frac = 0; }

  lcd.setCursor(0, 0);
  if (WS_ESTOP_ACTIVE) {
    lcd.print("** ESTOP ACTIVE *");
  } else {
    lcd.print("Pos:");
    lcd.print(whole); lcd.print("."); lcd.print(frac);
    lcd.print(" cm        ");
  }

  lcd.setCursor(0, 1);
  lcd.print(motorEnabled ? msg : "-- IDLE/OFF --");
  lcd.print("         ");
}

// ════════════════════════════════════════════════════════════════════
// ── LCD button reader  0=RIGHT 1=UP 2=DOWN 3=LEFT 4=SELECT -1=none ─
// ════════════════════════════════════════════════════════════════════
int readLcdButton() {
  int v = analogRead(LCD_BTN);
  if (v > BTN_SELECT_MAX + 50) return -1;
  if (v < BTN_RIGHT_MAX)       return 0;
  if (v < BTN_UP_MAX)          return 1;
  if (v < BTN_DOWN_MAX)        return 2;
  if (v < BTN_LEFT_MAX)        return 3;
  if (v < BTN_SELECT_MAX)      return 4;
  return -1;
}

// ════════════════════════════════════════════════════════════════════
// ── ESTOP helper (used inside blocking move loops) ───────────────────
// ════════════════════════════════════════════════════════════════════
static bool checkEstopSerial() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "ESTOP") {
      motionStop();
      _ws::_triggerEstop();
      return true;
    }
  }
  return false;
}

// ════════════════════════════════════════════════════════════════════
// ── Smooth motion: constant acceleration and braking ─────────────────
//  Speeds in microsteps/s (400 = 1 cm/s). Longer RAMP_LEN = softer.
// ════════════════════════════════════════════════════════════════════
#define JOG_DEBOUNCE_MS   20
#define TAP_MAX_MS       250   // shorter press = one 5 mm tap

// Runs one move while the main loop watches inputs and updates the screen.
// holdPin >= 0: brake when released. abortable: LCD RIGHT brakes.
// Returns true if RIGHT aborted the move.
static float userCmS = 0;       // "SPEED <cm/s>" from the panel; 0 = calib.h defaults
static void setSpeed(const String &line) {
  float v = line.substring(6).toFloat();
  if (v >= 0.2f && v <= 4.0f) userCmS = v;
}
static float travelSteps() { return userCmS > 0 ? userCmS * STEPS_PER_CM : V_TRAVEL; }
static float jogSteps()    { return userCmS > 0 ? userCmS * STEPS_PER_CM : V_JOG; }

static bool smoothMove(bool forward, long limit, float vmax, int holdPin, bool abortable) {
  const float start = currentCM, sign = forward ? -1.0f : 1.0f;
  uint32_t lastRpt = millis(), releasedAt = 0;
  bool aborted = false;

  enableMotor();
  setDir(forward);
  Serial.println(F("STATE:MOVING"));
  PR_OUT(PR_EVT_MOVE_START);
  motionStart(forward, limit, vmax);

  while (mBusy) {
    if (checkEstopSerial()) break;
    if (holdPin >= 0) {
      if (digitalRead(holdPin) == LOW) releasedAt = 0;
      else if (!releasedAt) releasedAt = millis() | 1;
      else if (millis() - releasedAt >= JOG_DEBOUNCE_MS) motionBrake();
    }
    if (abortable && !aborted && readLcdButton() == 0) { aborted = true; motionBrake(); }
    lastMoveTime = millis();
    if (millis() - lastRpt >= 100) {
      currentCM = start + sign * motionTaken() / STEPS_PER_CM;
      clampPos();
      WS_POS(currentCM);
      updateDisplay("Moving...");       // safe: the timer keeps stepping
      lastRpt = millis();
    }
  }

  currentCM = start + sign * motionTaken() / STEPS_PER_CM;
  clampPos();
  WS_POS(currentCM);
  Serial.println(F("STATE:IDLE"));
  PR_OUT(PR_EVT_MOVE_END);
  return aborted;
}

static void handleJogButton(bool forward) {
  const int pin = forward ? BTN_FORWARD : BTN_BACKWARD;
  delay(JOG_DEBOUNCE_MS);
  if (digitalRead(pin) != LOW) return;               // contact noise

  long room = (long)((forward ? currentCM - MIN_RAIL_CM
                              : MAX_RAIL_CM - currentCM) * STEPS_PER_CM);
  if (room < 1) {
    updateDisplay(forward ? "Min limit!" : "Max limit!", true);
  } else {
    uint32_t t0 = millis();
    while (digitalRead(pin) == LOW && millis() - t0 < TAP_MAX_MS) {
      if (checkEstopSerial()) return;
    }
    enableMotor();
    updateDisplay(forward ? "Jog Fwd" : "Jog Bwd", true);
    if (digitalRead(pin) == LOW) smoothMove(forward, room, jogSteps(), pin, false);
    else smoothMove(forward, room < TAP_STEPS ? room : TAP_STEPS, V_TAP, -1, false);
    updateDisplay("Ready", true);
  }
  while (digitalRead(pin) == LOW) {                  // wait for release
    if (checkEstopSerial()) return;
  }
}

// ════════════════════════════════════════════════════════════════════
// ── HOMING: the only calibration. Seeks A4 (132 cm), backs off. ──────
//  Runs on: LCD RIGHT, web HOME, or the first web command after boot.
// ════════════════════════════════════════════════════════════════════
#define V_HOME (HOME_SPEED_CM_S * STEPS_PER_CM)

bool calibrated = false;

static bool runUntilDone(bool forward, long limit, float v) {
  setDir(forward);
  motionStart(forward, limit, v);
  while (mBusy) {
    if (checkEstopSerial()) return false;
    lastMoveTime = millis();
  }
  return true;
}

static void runHoming() {
  calibrated = false;
  enableMotor();
  updateDisplay("Homing...", true);

  if (!runUntilDone(false, CAL_MAX_STEPS, V_HOME)) return;
  if (!limitHomeHit()) {
    Serial.println(F("WARN:Homing failed, A4 not found"));
    updateDisplay("A4 not found!", true);
    return;
  }
  delay(200);
  if (!runUntilDone(true, (long)(PULLOFF_CM * STEPS_PER_CM), V_TAP)) return;
  delay(200);
  if (!runUntilDone(false, (long)(2 * STEPS_PER_CM), TOUCH_SPEED_CM_S * STEPS_PER_CM)) return;   // slow touch
  if (!limitHomeHit()) {
    Serial.println(F("WARN:Homing failed on second touch"));
    updateDisplay("Home failed!", true);
    return;
  }
  delay(200);
  if (!runUntilDone(true, BACKOFF_STEPS, V_TAP)) return;
  if (limitHomeHit()) {
    Serial.println(F("WARN:Homing failed, A4 still pressed"));
    updateDisplay("A4 stuck!", true);
    return;
  }

  currentCM  = HOME_POSITION_CM - BACKOFF_CM;
  calibrated = true;
  WS_POS(currentCM);
  updateDisplay("Ready", true);
}

void homeToZero() {
  if (WS_ESTOP_ACTIVE) return;
  Serial.println(F("STATE:MOVING"));
  PR_OUT(PR_EVT_MOVE_START);
  runHoming();
  Serial.println(F("STATE:IDLE"));
  PR_OUT(PR_EVT_MOVE_END);
}

// Web jog: one continuous move while JOG commands keep arriving
#define JOG_KEEPALIVE_MS 500
#define MIN_JOG_STEPS     40L     // a single click moves 1 mm

static void webJog(bool forward) {
  long room = (long)((forward ? currentCM - MIN_RAIL_CM
                              : MAX_RAIL_CM - currentCM) * STEPS_PER_CM);
  if (room < 1) { Serial.println(F("WARN:At rail limit")); return; }
  const float start = currentCM, sign = forward ? -1.0f : 1.0f;
  uint32_t lastCmd = millis(), lastRpt = millis();
  bool braking = false;

  enableMotor();
  setDir(forward);
  Serial.println(F("STATE:MOVING"));
  PR_OUT(PR_EVT_MOVE_START);
  motionStart(forward, room, jogSteps());

  while (mBusy) {
    bool brake = millis() - lastCmd > JOG_KEEPALIVE_MS;   // link lost
    if (Serial.available()) {
      String in = Serial.readStringUntil('\n');
      in.trim();
      if (in == F("ESTOP")) { motionStop(); _ws::_triggerEstop(); break; }
      if (in == (forward ? F("JOG_FWD") : F("JOG_BWD"))) lastCmd = millis();
      else if (in.startsWith(F("SPEED "))) setSpeed(in);   // does not stop the jog
      else if (in.length()) brake = true;                 // JOG_STOP etc.
    }
    if (brake && !braking) {
      braking = true;
      noInterrupts();
      long stopAt = mTaken + mRamp;
      if (stopAt < MIN_JOG_STEPS) stopAt = MIN_JOG_STEPS;
      if (stopAt < mLimit) mLimit = stopAt;
      interrupts();
    }
    lastMoveTime = millis();
    if (millis() - lastRpt >= 100) {
      WS_POS(start + sign * motionTaken() / STEPS_PER_CM);
      lastRpt = millis();
    }
  }
  currentCM = start + sign * motionTaken() / STEPS_PER_CM;
  clampPos();
  WS_POS(currentCM);
  Serial.println(F("STATE:IDLE"));
  PR_OUT(PR_EVT_MOVE_END);
}

// Until homed, any web command except Stop just starts homing
static void serialTick() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  if (line.startsWith(F("SPEED "))) { setSpeed(line); return; }
  if (line.startsWith(F("EVENT "))) {          // PowerRef trigger passthrough: EVENT 07 → s07
    Serial.print(F("s")); Serial.println(line.substring(6));
    return;
  }
  if (line.startsWith(F("CAL "))) {            // rail limits from the console → EEPROM
    int c = line.indexOf(',');
    float mn = c > 4 ? line.substring(4, c).toFloat() : 0.0f;
    float mx = c > 4 ? line.substring(c + 1).toFloat() : 0.0f;
    if (mn >= 10.0f && mx > mn + 5.0f && mx <= 250.0f) {
      railMinCM = mn; railMaxCM = mx; railHomeCM = mx;
      saveRailCal();
      Serial.print(F("CFG:")); Serial.print(railMinCM, 1);
      Serial.print(',');       Serial.println(railMaxCM, 1);
    } else {
      Serial.println(F("WARN:Bad CAL values (need: CAL min,max)"));
    }
    return;
  }
  if (line == F("STATUS")) {              // the rail limits live here
    Serial.print(F("CFG:")); Serial.print(MIN_RAIL_CM, 1);
    Serial.print(',');       Serial.println(MAX_RAIL_CM, 1);
  }
  if (calibrated && !WS_ESTOP_ACTIVE && (line == F("JOG_FWD") || line == F("JOG_BWD")))
    webJog(line == F("JOG_FWD"));
  else if (calibrated || line.startsWith("ESTOP")) _ws::dispatch(line);
  else if (WS_ESTOP_ACTIVE) Serial.println(F("WARN:Clear the stop before homing"));
  else homeToZero();
}

// ════════════════════════════════════════════════════════════════════
// ── Preset move ──────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
void moveToPreset(float targetCM, const char* label) {
  if (targetCM < MIN_RAIL_CM) targetCM = MIN_RAIL_CM;
  if (targetCM > MAX_RAIL_CM) targetCM = MAX_RAIL_CM;

  if (fabsf(targetCM - currentCM) < 0.3f) {
    updateDisplay("Already there", true);
    WS_POS(currentCM);
    delay(400);
    updateDisplay("Ready", true);
    return;
  }

  lcd.setCursor(0, 0);
  lcd.print("Go: "); lcd.print(label);
  if (label[strlen(label)-1] != 'm') lcd.print("cm");
  lcd.print("    ");
  lcd.setCursor(0, 1);
  lcd.print("RIGHT=Abort     ");

  bool  forward = (targetCM < currentCM);
  long  total   = (long)(fabsf(targetCM - currentCM) * STEPS_PER_CM + 0.5f);

  lastFwdState = false;
  lastBwdState = false;

  if (smoothMove(forward, total, travelSteps(), -1, true)) {   // RIGHT = abort
    WS_DBG("PRESET: ABORTED");
    updateDisplay("Stopped", true);
    delay(400);
    lastRightState = true;
    btnFired       = true;
  }
  updateDisplay("Ready", true);
}

// ════════════════════════════════════════════════════════════════════
// ── Setup ────────────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  loadRailCal();     // limits from the web console, if stored

  lcd.begin(16, 2);
  lcd.clear();
  lcd.print("CameraSlider");
  lcd.setCursor(0, 1);
  lcd.print("Waiting serial..");

  pinMode(EN_PIN,       OUTPUT);
  pinMode(STEP_PIN,     OUTPUT);
  pinMode(DIR_PIN,      OUTPUT);
  pinMode(BTN_FORWARD,  INPUT_PULLUP);
  pinMode(BTN_BACKWARD, INPUT_PULLUP);
  pinMode(LIMIT_MIN,    INPUT_PULLUP);
  pinMode(LIMIT_HOME,   INPUT_PULLUP);
  pinMode(BTN_MATCH,    INPUT_PULLUP);   // optional participant confirm button

  // Motor OFF, direction set backward (toward A4 = DIR LOW on this board)
  digitalWrite(EN_PIN,   HIGH);
  digitalWrite(STEP_PIN, LOW);
  digitalWrite(DIR_PIN,  LOW);
  motorEnabled = false;
  currentDir   = false;

  lcd.clear();
  lcd.print("RIGHT = home");
  lcd.setCursor(0, 1);
  lcd.print("or connect web");
  tmcSetup();
  Serial.println(F("#BOOT"));
}

// ════════════════════════════════════════════════════════════════════
// ── Loop ─────────────────────────────────────────────────────────────
// ════════════════════════════════════════════════════════════════════
void loop() {
  serialTick();

  // ── Optional participant confirm button (config.h: BTN_MATCH) ───────
  // Reports BTN:MATCH on a rising press. Only seen while the rail is at
  // rest — the move routines block loop() while the motor runs.
  static bool     lastMatchBtn   = false;
  static uint32_t matchLockUntil = 0;
  const bool      matchNow       = (digitalRead(BTN_MATCH) == LOW);
  if (matchNow && !lastMatchBtn && millis() >= matchLockUntil) {
    Serial.println(F("BTN:MATCH"));
    PR_OUT(PR_EVT_MATCH);
    matchLockUntil = millis() + 100;    // bounce guard
  }
  lastMatchBtn = matchNow;

  // ── Auto-disable after idle ──────────────────────────────────────
  if (motorEnabled && (millis() - lastMoveTime >= IDLE_TIMEOUT_MS)) {
    disableMotor();
    updateDisplay("-- IDLE/OFF --", true);
  }

  bool fwd = (digitalRead(BTN_FORWARD)  == LOW);
  bool bwd = (digitalRead(BTN_BACKWARD) == LOW);

  // ── Debounced LCD button ─────────────────────────────────────────
  int nowBtn = readLcdButton();

  if (nowBtn != rawLcdBtn) {
    rawLcdBtn     = nowBtn;
    btnStableTime = millis();
    if (nowBtn == -1) btnFired = false;
  }

  bool btnPressed = (!btnFired
                  && rawLcdBtn != -1
                  && (millis() - btnStableTime) >= BTN_DEBOUNCE_MS);

  if (btnPressed) {
    btnFired     = true;
    debouncedBtn = rawLcdBtn;
  }

  // ── RIGHT: go home ───────────────────────────────────────────────
  bool rightNow = (debouncedBtn == 0 && btnPressed);
  if (rightNow) {
    debouncedBtn = -1;
    homeToZero();
    lastFwdState = (digitalRead(BTN_FORWARD)  == LOW);
    lastBwdState = (digitalRead(BTN_BACKWARD) == LOW);
  }

  // ── Preset buttons ───────────────────────────────────────────────
  if (calibrated && !WS_ESTOP_ACTIVE && btnPressed && debouncedBtn > 0) {
    int firedBtn = debouncedBtn;
    debouncedBtn = -1;
    switch (firedBtn) {
      case 1: moveToPreset(PRESET_A, "45cm");  break;  // UP
      case 2: moveToPreset(PRESET_B, "58cm");  break;  // DOWN
      case 3: moveToPreset(PRESET_C, "81cm");  break;  // LEFT
      case 4: moveToPreset(PRESET_D, "130cm"); break;  // SELECT
    }
    fwd = (digitalRead(BTN_FORWARD)  == LOW);
    bwd = (digitalRead(BTN_BACKWARD) == LOW);
    lastFwdState = fwd;
    lastBwdState = bwd;
    rawLcdBtn     = readLcdButton();
    btnStableTime = millis();
    btnFired      = true;
  }

  // ── Physical jog buttons: tap = 5 mm, hold = smooth jog ───────────
  if (calibrated && !WS_ESTOP_ACTIVE && fwd != bwd) handleJogButton(fwd);

  delay(5);
}
