# Obstacle Avoidance Robot – Arduino & Qt 6

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square)
![Qt 6](https://img.shields.io/badge/Qt-6%20Widgets%20%26%20SerialPort-41CD52?style=flat-square)
![Arduino Uno](https://img.shields.io/badge/Arduino-Uno%20%28AVR%29-00979D?style=flat-square)
![CMake](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-064F8C?style=flat-square)

A dual-mode four-wheel ultrasonic obstacle-avoidance robot combining **Arduino Uno** embedded firmware (`firmware/ObstacleAvoidanceRobot/ObstacleAvoidanceRobot.ino`) with a **Qt 6 (C++17)** desktop control application (`src/`). Built and demonstrated on physical hardware, the system operates reliably in both USB-tethered manual driving and untethered battery-powered autonomous navigation.

<p align="center">
  <img src="docs/images/robot-prototype.png" alt="Four-Wheel Ultrasonic Obstacle Avoidance Robot Prototype" width="600">
</p>

## Key Features

- **Dual-Mode Embedded State Machine:** Unified Arduino firmware defaulting safely to `IDLE`, transitioning cleanly between USB keyboard driving (`MANUAL`) and untethered obstacle avoidance (`AUTONOMOUS`).
- **Guided Four-Screen Qt 6 Desktop UI:** Redesigned from an initial single-screen prototype into a structured workflow (`Connect` → `Select Mode` → `Keyboard Control` / `Autonomous Setup`) applying **Jakob Nielsen's 10 Usability Heuristics** and **HMI (ISA-101)** principles.
- **One-Shot EEPROM Autonomous Launch:** Persists launch token `0xA71C` at EEPROM address `16` across USB disconnect and power cycling, clearing it immediately on boot (`checkSavedAutoMode()`) before a `5 s` startup delay.
- **Safety & Watchdog Interlocks:** `65 ms` command repetition with a `250 ms` firmware command-loss watchdog (`COMMAND_TIMEOUT_MS`), `75 ms` direction-change settle, staggered forward ramp-up (`M2` → `M1`/`M4` → `M3`), focus-loss stop, fail-closed `QSettings` persistence (with legacy path compatibility), and stale `PIN_READY` rejection.
- **Offline Simulation & Automated Testing:** Built-in `--offline` mode exercises all four UI screens without hardware; portable **Qt Test / CTest** suite (`tests/`) validates protocol safety and failure recovery via a mock Serial transport.

---

## Desktop Interface

Screenshots captured live from `ObstacleAvoidanceRobotQt --offline` (`1000 × 680`). Moving from the original single-form prototype to four focused views reduced visual clutter, separated safety-critical preparation steps, and added a prominent `104 px` Emergency Stop control.

| 1. Connect Robot (`ConnectPage`) | 2. Select Operating Mode (`ModePage`) |
|---|---|
| <img src="docs/images/ui-1-connect.png" alt="Screen 1 – Connect Robot" width="440"> | <img src="docs/images/ui-2-mode.png" alt="Screen 2 – Select Operating Mode" width="440"> |
| Prioritizes Arduino/CH340 ports, verifies firmware via `?` / `ROBOT_DUAL_V3` with handshake timeout protection, and supports manual port selection. | Presents clear mode cards and locks Manual driving whenever a prior autonomous EEPROM state requires operator safety verification. |

| 3. Keyboard Control (`DrivePage`) | 4. Autonomous Mode Setup (`AutoPage`) |
|---|---|
| <img src="docs/images/ui-3-drive.png" alt="Screen 3 – Keyboard Control" width="440"> | <img src="docs/images/ui-4-auto.png" alt="Screen 4 – Autonomous Mode Setup" width="440"> |
| Displays the active command, directional key highlights, send timestamp, and a `Spacebar` Emergency Stop button. | Guides 5 sequential preparation steps, disconnects cleanly without emitting `'X'` prior to USB removal, and handles cancellations fail-safe. |

---

## System Architecture

```mermaid
flowchart LR
    Operator["Operator (Keyboard / Mouse)"] --> Qt["Qt 6 Desktop App (RobotControlWindow)"]
    Qt <-->|"USB Serial 115200 baud"| Uno["Arduino Uno (ObstacleAvoidanceRobot.ino)"]
    Uno -->|"TRIG A0 / ECHO D2"| Sonar["HC-SR04 Ultrasonic Sensor"]
    Uno -->|"PWM D10"| Servo["SG90 Micro Servo"]
    Uno -->|"74HC595 + PWM D3,D5,D6,D11"| Shield["L293D Motor Shield"]
    Shield -->|"M1,M2 Left / M3,M4 Right"| Motors["4x TT DC Gear Motors"]
    Uno <-->|"Address 16 (0xA71C)"| EEPROM["Internal EEPROM"]
```

---

## Hardware & Wiring Reference

```mermaid
flowchart TB
    subgraph Sensors["Sensors & Actuator (5 V Logic Rail)"]
        HC["HC-SR04 · TRIG -> A0, ECHO -> D2, VCC -> 5V, GND -> GND"]
        SG["SG90 Servo · Signal -> D10, VCC -> 5V, GND -> GND"]
    end

    subgraph Controller["Arduino Uno + L293D Motor Shield"]
        UNO["Arduino Uno Logic (USB or Battery Power Rail)"]
        SH["L293D Shield · M1/M2 Left, M3/M4 Right, EXT_PWR Motor Supply"]
    end

    subgraph Drive["4x TT DC Motors (Reversible H-Bridge Outputs)"]
        L["Left Side: M1 (Front-Left), M2 (Rear-Left)"]
        R["Right Side: M4 (Front-Right), M3 (Rear-Right)"]
    end

    Sensors --- Controller
    SH --- L
    SH --- R
    PC["PC running Qt 6"] -.->|"USB Serial (Logic + Data)"| UNO
    BAT["External Battery Pack"] ==>|"Motor Supply (EXT_PWR)"| SH
```

| Component | Qty | Pin / Channel | Function & Firmware Reference |
|---|---:|---|---|
| Arduino Uno R3 (compatible) | 1 | USB / `115200` baud | Runs `ObstacleAvoidanceRobot.ino` and Serial protocol |
| L293D Motor Shield (V1-compatible) | 1 | `D7` (`/OE`), `D11/D3/D6/D5` | Disables outputs (`D7` HIGH, PWM LOW) before motor init in `setup()` |
| HC-SR04 Ultrasonic Sensor | 1 | `TRIG` → `A0`, `ECHO` → `D2` | Distance sensing up to `400 cm` (`NewPing sonar(A0, 2, 400)`) |
| SG90 Micro Servo | 1 | Signal → `D10` (`5V` / `GND`) | Scans left (`170°`), center (`90°`), right (`10°`) (`SERVO_PIN = 10`) |
| TT Geared DC Motors + Wheels | 4 | `M1`/`M2` (L), `M4`/`M3` (R) | Reversible H-bridge outputs (`setMotorSpeed(1..4, ...)`) |

**Power Safety:** Keep external battery power **OFF** while flashing firmware or connecting over USB. Verify the shield power-jumper configuration for your board so the battery pack powers both the Arduino and motors when running Autonomous mode untethered.

---

## Autonomous Navigation Algorithm

```mermaid
flowchart TD
    Start["Attach servo on D10 (if needed), center 90° (300 ms)"] --> Front["Measure front distance (no echo = 200 cm)"]
    Front --> Clear{"Front >= 30 cm?"}
    Clear -->|"Yes"| GoFwd["Reset consecutiveTurns · Drive forward · Wait 70 ms"]
    GoFwd --> Front
    Clear -->|"No"| Stop["Stop motors"]
    Stop --> Stuck{"consecutiveTurns >= 3?"}
    Stuck -->|"Yes"| Halt["Switch to IDLE"]
    Stuck -->|"No"| Rev["Wait 80 ms · Reverse 800 ms · Stop"]
    Rev --> Scan["Scan Left (170°, 600 ms) & Right (10°, 600 ms)"]
    Scan --> Blocked{"Left < 30 cm AND Right < 30 cm?"}
    Blocked -->|"Yes"| Halt
    Blocked -->|"No"| Pick["Increment consecutiveTurns · Pick wider side (tie -> Left)"]
    Pick --> Turn["Re-verify side; if >= 30 cm, pivot up to 400 ms (wait 70 ms then measure)"]
    Turn --> Center["Stop motors · Center servo 90° (300 ms)"]
    Center --> Front
```

- **In-Turn Safety Check (`turnTowardClearSide()`):** Re-measures the selected direction before pivoting and aborts if `< 30 cm`. During the `400 ms` turn (`TURN_DURATION_MS`), while `> 100 ms` remain, it polls Serial for `70 ms` (`waitInAutonomous(70)`) and re-measures (`measureDistance()`), stopping early if `< 30 cm` or interrupted; the final `<= 100 ms` finishes without an extra ping.
- **Manual Driving (`handleManualDriving()`):** Uses calibrated PWM values (`LEFT_PWM = 60`, `RIGHT_PWM = 106`, `TURN_LEFT_PWM = TURN_RIGHT_PWM = 95`), `75 ms` direction-change settle, staggered forward ramp-up, and fail-safe lockout on `Spacebar`, window focus loss, or `IDLE`.

---

## Serial Communication Protocol

USB Serial at **`115200` baud (`8N1`)**, processing up to `32` queued bytes per `processSerialCommands()` cycle with `'X'` prioritized over `'M'` and `'B'`.

| Direction | Token | Action / Meaning |
|---|---|---|
| Qt → Arduino | `?` | Handshake probe; stops `AUTONOMOUS` if active |
| Qt → Arduino | `M` / `B` | Enter `MANUAL` (no ACK) / Save `0xA71C` at EEPROM address `16` when `IDLE` |
| Qt → Arduino | `U` / `D` / `L` / `R` | Forward / Reverse / Turn Left / Turn Right (repeated every `65 ms`) |
| Qt → Arduino | `S` / `X` | Stop motion in `MANUAL` / Stop motors, detach servo, enter `IDLE`, clear EEPROM |
| Arduino → Qt | `ROBOT_DUAL_V3` / `PIN_READY` / `IDLE` | Handshake response (accepted by Qt only during `HandshakeWait`) / EEPROM token saved / Entered `IDLE` (emitted before `EEPROM.put`) |

Because this single-byte protocol has no transaction IDs or EEPROM readback, `RobotControlWindow` persists fail-safe state via `QSettings` before sending `'B'` (checking current `AppDataLocation`, legacy `RobotTichHopQt` `AppDataLocation`, and intermediate `GenericDataLocation` paths, preserving any unverified warning conservatively, and failing closed on unreadable, invalid, or internally contradictory files), advances Step 2 only on `PIN_READY` during an active `SavePending` request, and requires explicit operator confirmation before unlocking Manual control after an unresolved Auto state.

---

## Quick Start & Installation

### 1. Clone the Repository

```powershell
git clone https://github.com/tranduclong24102005-dot/Obstacle-Avoidance-Robot-Arduino-Qt.git
cd Obstacle-Avoidance-Robot-Arduino-Qt
```

### 2. Build & Run the Qt 6 Desktop Application (Windows)

Tested with **Qt 6.12.0 (MinGW 64-bit, `Widgets` + `SerialPort`)**, **MinGW-w64 GCC 13.1.0**, **CMake 3.30.5** (`CMakeLists.txt` requires `>= 3.16`; **Qt 6.12 requires CMake `>= 3.25`**), and **Ninja 1.12.1**:

```powershell
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build/release

.\build\release\ObstacleAvoidanceRobotQt.exe           # Hardware mode (USB Serial)
.\build\release\ObstacleAvoidanceRobotQt.exe --offline # Offline simulation mode
```

*(You can also open `CMakeLists.txt` directly in Qt Creator with a Qt 6 MinGW kit.)*

### 3. Run Automated Regression Tests (Optional, Requires `Qt6::Test`)

```powershell
cmake -S . -B build/test -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

### 4. Compile & Upload Arduino Uno Firmware

Tested with **`arduino-cli` 1.6.0**, **Arduino AVR Boards 1.8.8** (`arduino:avr:uno`), **[Adafruit Motor Shield R4 Compatible 1.0.0](https://github.com/PhoenixSmaug/AFMotor-Shield-R4-Compatible)**, **[NewPing 1.9.7](https://bitbucket.org/teckel12/arduino-new-ping/wiki/Home)**, **[Servo 1.3.0](https://www.arduino.cc/reference/en/libraries/servo/)**, and **EEPROM 2.0** (bundled with AVR core). Open `firmware/ObstacleAvoidanceRobot/ObstacleAvoidanceRobot.ino` in Arduino IDE with battery power OFF to upload, or install dependencies and verify compilation via CLI:

```powershell
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.8
arduino-cli lib install "Adafruit Motor Shield R4 Compatible@1.0.0" "NewPing@1.9.7" "Servo@1.3.0"
arduino-cli compile --fqbn arduino:avr:uno firmware/ObstacleAvoidanceRobot
```

---

## Operating Instructions

- **Manual Mode (USB Tethered):** Connect Arduino via USB (battery OFF for handshake, then power motors as wired), click **Connect Robot** → **Start Driving**, and hold arrow keys (or on-screen direction buttons) to drive. Release to send `'S'`, or press **Spacebar** for immediate Emergency Stop (`'X'`).
- **Autonomous Mode (Untethered Battery):** Click **Setup Autonomous** and follow the 5-step checklist: confirm battery OFF → click **Save Auto Mode** (waits for `PIN_READY`) → click **Disconnect USB** and unplug the cable → verify battery wiring for Arduino and motors → switch battery power ON on an open floor (`5 s` startup delay before navigation begins).

---

## Validation & Operating Limitations

- **Physical Demonstration & Automated Regression:** The physical 4WD robot running the equivalent firmware logic was successfully demonstrated and operated reliably in both manual and autonomous modes. Recent software updates (full English internationalization, `QSettings` fail-closed handling and legacy path compatibility, handshake timeout, `IDLE` lockout, and stale `PIN_READY` rejection) were validated via `--offline` UI testing, bit-for-bit Arduino Uno `.hex` binary comparison (`6,146 B` flash / `311 B` SRAM), and the automated Qt Test suite in `tests/test_regression.cpp` (**17 functional test methods**; **19 QtTest `PASS` entries** including `initTestCase` and `cleanupTestCase`) rather than re-tested on physical hardware.
- **Operating Limitations:** No rear ultrasonic sensor (`800 ms` reverse assumes rear clearance); `sonar.ping_cm() == 0` maps to `200 cm` clear; reverse/pivot maneuvers are open-loop without wheel encoders or IMU; pressing two arrow keys simultaneously sends `'S'`; once USB is unplugged for autonomous runs, halt the robot via the battery power switch.

---

## Project Lead & Contributions

**Trần Đức Long — Project Lead & Primary Developer**
- **System Architecture & Leadership:** Defined the dual-mode embedded/desktop architecture, Serial command protocol, and safety interlocks.
- **Embedded Firmware (`firmware/ObstacleAvoidanceRobot/`):** Implemented motor control, command-loss watchdog, one-shot EEPROM launch token, and ultrasonic obstacle-avoidance navigation.
- **Qt 6 Desktop Controller (`src/`):** Designed and built the four-screen C++17 / Qt Widgets UI, `QSerialPort` state machine, fail-closed `QSettings` persistence, and offline simulation mode.
- **Hardware Integration, Testing & Documentation:** Assembled and calibrated the 4WD chassis, demonstrated physical operation, built the portable mock-transport Qt Test suite (`tests/`), and authored technical documentation.

**Acknowledgments:** Originally developed with Group 2 for *Programming Techniques* at Hanoi University of Science and Technology (HUST), with contributions from **Nguyễn Trọng Nhật Minh**, **Đinh Bảo Sơn**, and **Lê Minh Hiển**.

---

## Third-Party Notices

No repository-wide source license has been assigned. Third-party assets and external libraries retain their original licenses: **Be Vietnam Pro** ([fonts/OFL.txt](fonts/OFL.txt), SIL OFL 1.1), **Adafruit Motor Shield R4 Compatible** (BSD 3-Clause), **NewPing** (Tim Eckel custom non-fork license, external), **Servo** & **EEPROM** (LGPL-2.1), and **Qt 6** (`Widgets`, `SerialPort`, `Test`, linked dynamically).
