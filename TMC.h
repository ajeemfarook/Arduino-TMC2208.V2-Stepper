// tmc.h: set TMC2208 current over UART
// Wiring: D2 -> PDN_UART, and D3 -> 1 kOhm resistor -> PDN_UART
// Library: "TMCStepper" (Arduino Library Manager)
#pragma once
#if TMC_UART
#include <SoftwareSerial.h>
#include <TMCStepper.h>

#define TMC_RX_PIN 2
#define TMC_TX_PIN 3

static TMC2208Stepper driver(TMC_RX_PIN, TMC_TX_PIN, TMC_R_SENSE);

static void tmcSetup() {
  driver.beginSerial(19200);
  driver.pdn_disable(true);          // PDN pin is now the UART
  driver.I_scale_analog(false);      // ignore the Vref potentiometer
  driver.mstep_reg_select(true);
  driver.microsteps(MICROSTEPS);     // must match STEPS_PER_CM
  driver.rms_current(MOTOR_CURRENT_MA, HOLD_FRACTION);
  driver.toff(4);
  driver.en_spreadCycle(false);      // StealthChop (quiet)
  driver.pwm_autoscale(true);

  if (driver.test_connection() != 0 || driver.microsteps() != MICROSTEPS)
    Serial.println(F("WARN:TMC2208 UART failed, check wiring"));
  else
    Serial.println(F("#TMC2208 current set"));
}
#else
static void tmcSetup() {}            // standalone: current set by the potentiometer
#endif
