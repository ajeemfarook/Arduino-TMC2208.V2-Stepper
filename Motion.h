// motion.h: timer-driven step generation (Timer1, ATmega328P / Uno)
#pragma once
#ifndef __AVR__
  #error "motion.h uses AVR Timer1"
#endif

#define V_START   (START_SPEED_CM_S  * STEPS_PER_CM)
#define V_JOG     (JOG_SPEED_CM_S    * STEPS_PER_CM)
#define V_TAP     (TAP_SPEED_CM_S    * STEPS_PER_CM)
#define V_TRAVEL  (TRAVEL_SPEED_CM_S * STEPS_PER_CM)
#define RAMP_SHIFT     3      // one table entry per 8 steps

static uint16_t mTable[(RAMP_LEN >> RAMP_SHIFT) + 1];   // timer ticks per step
static volatile long mTaken, mLimit, mRamp;
static volatile bool mBusy = false, mForward;
static volatile long mRampLen = RAMP_LEN;
static volatile uint8_t mShift = RAMP_SHIFT;

// S-curve computed before the move, so the interrupt does no float maths
static void motionStart(bool forward, long limit, float vmax) {
  // Short ramp at low speed, so almost the whole move is at constant speed
  uint8_t shift = vmax <= 600 ? 0 : vmax <= 900 ? 1 : vmax <= 1200 ? 2 : 3;
  mShift = shift;
  mRampLen = 64L << shift;
  const float v0 = vmax < V_START ? vmax : V_START;
  for (int i = 0; i <= (RAMP_LEN >> RAMP_SHIFT); i++) {
    float x = (float)i / (RAMP_LEN >> RAMP_SHIFT);
    float v = v0 + (vmax - v0) * x * x * (3.0f - 2.0f * x);
    mTable[i] = (uint16_t)(F_CPU / 8 / v);
  }
  noInterrupts();
  mForward = forward; mLimit = limit; mTaken = 0; mRamp = 0; mBusy = true;
  TCCR1A = 0;
  TCCR1B = _BV(WGM12) | _BV(CS11);        // clear on compare, prescaler 8
  TCNT1  = 0;
  OCR1A  = mTable[0];
  TIFR1  = _BV(OCF1A);
  TIMSK1 |= _BV(OCIE1A);
  interrupts();
}

static void motionStop() {
  TIMSK1 &= ~_BV(OCIE1A);
  mBusy = false;
}

static void motionBrake() {
  noInterrupts();
  if (mTaken + mRamp < mLimit) mLimit = mTaken + mRamp;
  interrupts();
}

static long motionTaken() {
  noInterrupts();
  long t = mTaken;
  interrupts();
  return t;
}

ISR(TIMER1_COMPA_vect) {
  if (mTaken >= mLimit || (mForward ? limitMinHit() : limitHomeHit())) {
    motionStop();
    return;
  }
  digitalWrite(STEP_PIN, HIGH);
  delayMicroseconds(2);
  digitalWrite(STEP_PIN, LOW);
  mTaken++;
  long left = mLimit - mTaken;
  if (mRamp > left) mRamp = left;
  else if (mRamp < mRampLen && mRamp < left) mRamp++;
  OCR1A = mTable[mRamp >> mShift];
}
