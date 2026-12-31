# TMC2208 Camera Slider Controller 

Arduino-based motorised camera slider using a Creality 42-34 NEMA17 stepper motor and TMC2208 V2 driver. Version 2 introduces corrected motor direction logic, smoother motion control, improved homing, configurable rail limits, EEPROM calibration storage, and PowerRef 3 event integration.

## Hardware

| Component        | Specification                          |
| ---------------- | -------------------------------------- |
| MCU              | Arduino Uno (ATmega328P recommended)   |
| Motor Driver     | TMC2208 V2 – standalone STEP/DIR/EN    |
| Stepper Motor    | Creality 42-34 NEMA17 (0.8 A, 0.4 N·m) |
| Belt             | GT2, 20-tooth pulley                   |
| Microstepping    | 8× (MS1 = LOW, MS2 = LOW)              |
| Steps/cm         | 400 (automatically calculated)         |
| Rail coordinates | 36 cm (A5) → 132 cm (A4)               |
| LCD              | DFRobot LCD Keypad Shield (16×2)       |

## Wiring

### Arduino to TMC2208

| Arduino | TMC2208         |
| ------- | --------------- |
| D12     | STEP            |
| D13     | DIR             |
| D11     | EN (active LOW) |
| GND     | GND             |

MS1 and MS2 must both be connected LOW for 8× microstepping.

### Limit switches

| Arduino | Function   | Position          |
| ------- | ---------- | ----------------- |
| A5      | LIMIT_MIN  | 36 cm (motor end) |
| A4      | LIMIT_HOME | 132 cm (home end) |

Both limit switches use active-LOW logic with internal pull-up resistors.

### Physical jog buttons

| Arduino | Function                 |
| ------- | ------------------------ |
| A1      | BTN_FORWARD (toward A5)  |
| A2      | BTN_BACKWARD (toward A4) |

Connect each button between its Arduino input and GND.

### Optional participant match button

| Arduino | Function  |
| ------- | --------- |
| A3      | BTN_MATCH |

Connect a push button between A3 and GND. Pressing it reports `BTN:MATCH` over Serial and sends the PowerRef event `s03`.

### LCD Keypad Shield

| Arduino | LCD          |
| ------- | ------------ |
| D8      | RS           |
| D9      | EN           |
| D4      | D4           |
| D5      | D5           |
| D6      | D6           |
| D7      | D7           |
| A0      | Keypad input |

## File Structure

```text
Arduino-TMC2208.V2-Stepper/
├── Slider/
│   ├── Slider.ino       — Main firmware
│   ├── WebSerial.h      — Web Serial communication
│   ├── calib.h          — Mechanical calibration and motion parameters
│   ├── config.h         — Pin mapping and event configuration
│   ├── motion.h         — Timer1-based motion control
│   └── tmc.h            — Optional TMC2208 UART configuration
└── README.md
```

**Configuration:** Most mechanical and motion parameters can be adjusted in `calib.h`. Change `config.h` when modifying wiring or event configuration.

## Coordinate System

```text
[A5 / MOTOR END]                         [A4 / HOME END]
      36 cm                                  132 cm
   LIMIT_MIN                               LIMIT_HOME

   DIR HIGH  ─────── Forward ───────→
   Position decreases

   DIR LOW   ←────── Backward ───────
   Position increases
```

The direction logic has been corrected in Version 2 to match the actual motor wiring.

- DIR HIGH: movement toward A5 (36 cm).
- DIR LOW: movement toward A4 (132 cm).

## Version 2 Improvements

| Feature              | Description                                                    |
| -------------------- | -------------------------------------------------------------- |
| Direction correction | Corrected inverted DIR logic                                   |
| Homing               | Improved A4 homing with pull-off and slow second touch         |
| Position tracking    | Position updated using measured step movement                  |
| Motion control       | Timer1-based step generation                                   |
| Acceleration         | Smooth acceleration and braking                                |
| Physical jog         | Short tap and continuous hold-to-jog                           |
| Web jog              | Continuous movement with keepalive protection                  |
| Rail calibration     | Adjustable minimum and maximum coordinates                     |
| EEPROM storage       | Calibration limits survive power cycles                        |
| Safety               | Hardware limit switches and emergency stop                     |
| Motor protection     | Automatic motor disable after 60 seconds of inactivity         |
| PowerRef integration | External event triggers for movement, match and emergency stop |

## Boot and Homing Sequence

1. Power on the Arduino.
2. The LCD displays `CameraSlider` followed by `RIGHT = home` / `or connect web`.
3. The motor remains disabled.
4. Press LCD RIGHT or connect the web controller and send the first command.
5. The firmware starts homing toward the A4 limit switch (132 cm).
6. Once A4 is detected, the carriage pulls off the switch.
7. The firmware approaches A4 again at a slower speed for more accurate detection.
8. The carriage backs off by 0.2 cm.
9. The position is set to the configured home coordinate minus the backoff distance.
10. The controller becomes ready for movement.

Homing is required to establish the rail position after startup. The motor does not move automatically at power-on.

## LCD Keypad Controls

| Button | Action                    |
| ------ | ------------------------- |
| RIGHT  | Home to A4 (132 cm)       |
| UP     | Move to preset A (45 cm)  |
| DOWN   | Move to preset B (58 cm)  |
| LEFT   | Move to preset C (81 cm)  |
| SELECT | Move to preset D (130 cm) |

### Physical Jog Buttons

| Button | Action         |
| ------ | -------------- |
| A1     | Move toward A5 |
| A2     | Move toward A4 |

- Short press: approximately 0.5 cm tap movement.
- Hold: continuous movement with smooth acceleration and braking.
- Releasing the button initiates braking.

## Web Serial Commands

Communication uses USB Serial at **115200 baud**. Commands are newline-terminated.

| Command           | Description                         |
| ----------------- | ----------------------------------- |
| `HOME`            | Home to A4 limit switch             |
| `GOTO <cm>`       | Move to the specified rail position |
| `JOG_FWD`         | Jog toward A5                       |
| `JOG_BWD`         | Jog toward A4                       |
| `JOG_STOP`        | Stop the active web jog             |
| `SPEED <cm/s>`    | Set movement speed (0.2–4.0 cm/s)   |
| `STATUS`          | Request rail configuration          |
| `CAL <min>,<max>` | Set and save rail limits to EEPROM  |
| `ESTOP`           | Trigger emergency stop              |
| `ESTOP_CLEAR`     | Clear emergency stop                |
| `EVENT <code>`    | Send a PowerRef external event code |

Example:

```text
GOTO 75.5
SPEED 2.5
JOG_FWD
JOG_STOP
STATUS
```

### Serial Responses

| Response          | Meaning                          |
| ----------------- | -------------------------------- |
| `POS:<cm>`        | Current rail position            |
| `READY`           | Controller ready                 |
| `STATE:MOVING`    | Motor movement started           |
| `STATE:IDLE`      | Motor movement finished          |
| `CFG:<min>,<max>` | Active rail limits               |
| `BTN:MATCH`       | Participant match button pressed |
| `ESTOP`           | Emergency stop triggered         |
| `WARN:<text>`     | Warning or rejected command      |
| `#<text>`         | Debug information                |

## Calibration and Motion Tuning (`calib.h`)

### Mechanical Configuration

Steps per centimetre are calculated automatically:

```cpp
#define MOTOR_STEPS_PER_REV   200
#define BELT_TEETH            20
#define BELT_PITCH_MM         2.0f
#define MICROSTEPS            8
```

Calculation:

[
\text{Steps/cm} =
\frac{200 \times 8}{(20 \times 2)/10}
\= 400
]

If the pulley or microstepping configuration changes, update these values.

### Rail Coordinates

```cpp
#define NOMINAL_MIN_CM   36.0f
#define NOMINAL_MAX_CM  132.0f
```

These are the manually measured physical reference coordinates.

### Switch Backoff and Homing

```cpp
#define BACKOFF_CM       0.2f
#define PULLOFF_CM       0.3f
#define TAP_DISTANCE_CM  0.5f
#define HOME_NEAR_CM     0.5f
```

### Motion Speeds

```cpp
#define START_SPEED_CM_S    0.5f
#define JOG_SPEED_CM_S      3.0f
#define TAP_SPEED_CM_S      1.5f
#define TRAVEL_SPEED_CM_S   3.75f
#define HOME_SPEED_CM_S     2.25f
#define TOUCH_SPEED_CM_S    0.75f

#define RAMP_LEN            512
```

Speeds are expressed in centimetres per second. The ramp controls acceleration and braking behaviour.

### Preset Positions

```cpp
#define PRESET_A   45.0f
#define PRESET_B   58.0f
#define PRESET_C   81.0f
#define PRESET_D  130.0f
```

### Idle Motor Disable

```cpp
#define IDLE_TIMEOUT_MS  60000
```

The motor automatically disables after 60 seconds without movement.

## EEPROM Rail Calibration

Version 2 supports configurable rail limits through the web controller.

Send:

```text
CAL 36,132
```

The Arduino stores the minimum and maximum coordinates in EEPROM.

The saved values:

- Survive power cycles.
- Are loaded automatically during startup.
- Are returned through the `STATUS` command.
- Can be updated through the web controller's Calibration panel.

The default coordinates in `calib.h` are used when no valid saved calibration is available.

## PowerRef 3 Integration

Version 2 supports external event logging through the Plusoptix PowerRef 3.

### Wiring

Use an FTDI USB-to-TTL converter.

| FTDI | Arduino |
| ---- | ------- |
| RX   | D1 (TX) |
| GND  | GND     |

Use 5 V TTL-compatible signalling and 115200 baud, 8N1.

### Event Codes

| Event          | Code  | Description                     |
| -------------- | ----- | ------------------------------- |
| Movement start | `s01` | Rail starts moving              |
| Movement end   | `s02` | Rail stops moving               |
| Match          | `s03` | Participant confirms a position |
| Marker         | `s04` | External marker event           |
| Emergency stop | `s05` | Emergency stop triggered        |

The Arduino sends these events through its TX line. The PowerRef listens for the lowercase `sXX` commands.

**Important:** Verify the external event logging with a pilot recording before using it for experimental data collection.

## Optional TMC2208 UART Configuration

The default configuration uses standalone STEP/DIR/EN mode. Motor current is controlled using the driver's potentiometer.

UART current control can be enabled in `calib.h`:

```cpp
#define TMC_UART         1
#define MOTOR_CURRENT_MA 580
#define HOLD_FRACTION    0.5f
#define TMC_R_SENSE      0.11f
```

Additional wiring and the `TMCStepper` Arduino library are required.

Refer to `Slider/tmc.h` for the UART configuration and wiring details.

## Libraries and Requirements

- Arduino IDE
- Arduino AVR core
- Built-in `LiquidCrystal` library
- `TMCStepper` and `SoftwareSerial` only if optional UART current control is enabled

The firmware uses AVR Timer1 for step generation. The supplied `motion.h` is designed for AVR-based boards and is not directly compatible with non-AVR microcontrollers.

## Safety and Testing

Before using the slider for measurements:

1. Verify both limit switches independently.
2. Check motor direction before running long movements.
3. Test homing with the carriage positioned safely between the switches.
4. Verify emergency stop operation.
5. Test physical and web jog controls.
6. Confirm rail coordinates using an external measuring reference.
7. Check the participant match button and PowerRef event triggers if used.

Keep an accessible physical power cutoff within reach during testing.

## Known Limitations

- Rail position is calculated from motor steps. Manually moving the carriage is not tracked.
- Physical homing, motor movement, limit switches, and motion control have been tested and are working correctly on the experimental rig.
- PowerRef event integration should be validated with a test recording.
- UART current control is disabled by default.

---

**Version:** 2.0
**Platform:** Arduino + TMC2208 V2
**Motor:** Creality 42-34 NEMA17
**Communication:** USB Serial – 115200 baud
**Control:** LCD Keypad + Web Serial
