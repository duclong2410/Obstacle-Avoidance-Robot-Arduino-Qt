# Obstacle Avoidance Robot – Arduino & Qt 6

A dual-mode four-wheel ultrasonic obstacle-avoidance robot combining **Arduino Uno** embedded firmware (`firmware/RobotTichHop/RobotTichHop.ino`) with a **Qt 6 (C++17)** desktop control application (`src/`). Built and demonstrated as a completed course project for **Programming Techniques** at **Hanoi University of Science and Technology (HUST)** by **Group 2**.

<p align="center">
  <img src="docs/images/robot-prototype.png" alt="Four-Wheel Ultrasonic Obstacle Avoidance Robot Prototype" width="640">
</p>

---

## Quick Start

### Launch the Desktop App in Offline Simulation Mode (Windows)

With **Qt 6.12.0 (MinGW 64-bit)**, **CMake** (`>= 3.25` for Qt 6.12), and **Ninja** installed:

```powershell
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build/release
.\build\release\RobotTichHopQt.exe --offline
```

*(Update `C:\Qt\...` to match your local Qt installation directory. See [Installation and Usage](#installation-and-usage) for full Qt and Arduino firmware setup.)*

---

## UI/UX Redesign – Before and After

After initial prototype review, the desktop controller was redesigned from a single vertical form into a guided four-screen workflow grounded in **Jakob Nielsen's 10 Usability Heuristics** and **HMI (ISA-101)** design principles, while keeping the Arduino Serial protocol unchanged.

| Initial 1-Screen Prototype | Redesigned 4-Screen Interface (Manual Drive View) |
|---|---|
| <img src="docs/images/ui-before.png" alt="Initial single-screen Qt interface before redesign" width="320"> | <img src="docs/images/ui-after-3-drive.png" alt="Redesigned Qt interface showing the keyboard driving screen in offline simulation" width="460"> |

*The desktop application displays Vietnamese labels rendered with the bundled Be Vietnam Pro typeface. Screenshots above and below were captured from the live Qt 6 application running in `--offline` simulation mode.*

| Aspect | Before (1 Screen) | After (4 Screens) |
|---|---|---|
| **Workflow Structure** | All controls stacked in one column; operators had to remember a 5-step sequence | `QStackedWidget` wizard (`Connect` → `Mode` → `Drive` / `Auto`) with one primary task per screen |
| **Status Feedback** | Plain gray text; held arrow keys gave no visual highlight | 3-step top progress indicator, color-coded connection pill, highlighted active keys, command display, and timestamp |
| **Error Prevention** | Overloaded permission checkbox and condensed autonomous instructions | Clear mode cards, bounded handshake timeout, sequential 5-step autonomous checklist, and fail-safe state tracking |
| **Safety Controls** | Red `STOP · Space` button and focus-loss auto-stop | Preserved focus-loss auto-stop and enlarged `104 px` Emergency Stop button (`Space`) |

---

## Project Overview & Key Features

- **Dual-Mode Operation:** Supports USB-tethered manual driving (`MANUAL`) and untethered battery-powered obstacle avoidance (`AUTO_BANG_PIN`) managed by a central Arduino state machine that starts safely in `DANG_DUNG` (`IDLE`).
- **Four-Screen Qt 6 Desktop Interface:** Built programmatically in C++17 using `QStackedWidget`, `QSerialPort`, `QTimer`, Signals & Slots, `Qt Style Sheet` (`kStyle`), and embedded **Be Vietnam Pro** fonts.
- **One-Shot EEPROM Autonomous Launch:** Stores a launch token (`0xA71C` at EEPROM address `16`) so the robot retains an autonomous run request across USB disconnection and power-cycling, then immediately clears it on boot in `kiemTraAutoDaLuu()`.
- **Command-Loss Auto-Stop Watchdog:** In manual mode, Qt repeats active directional commands every `65 ms`; if Arduino receives no directional byte for `250 ms` (`MAT_LENH_MS`), receives `'S'` or `'X'`, or the Qt window loses focus, the motors stop automatically.
- **Motor Startup & Direction-Change Protection:** Disables the L293D shift-register output (`D7` HIGH) and pulls PWM pins `{11, 3, 6, 5}` LOW before motor initialization; enforces a `75 ms` settle pause between direction changes and staggered forward startup (`M2` → `M1`/`M4` → `M3`).
- **Offline Simulation (`--offline`):** Enables demonstrating and testing all four screens, keyboard controls, and fail-safe transitions without physical hardware.

---

## System Architecture

The desktop client manages port discovery, handshake verification, operator input, and guided state transitions. The Arduino Uno directly reads the ultrasonic sensor, actuates the servo and DC motors, and enforces real-time safety stops.

```mermaid
flowchart LR
    Operator["Operator (Keyboard / Mouse)"] --> Qt["Qt 6 Desktop App (ManualWindow)"]
    Qt <-->|"USB Serial 115200 baud"| Uno["Arduino Uno (RobotTichHop.ino)"]
    Uno -->|"TRIG A0 / ECHO D2"| Sonar["HC-SR04 Ultrasonic Sensor"]
    Uno -->|"PWM D10"| Servo["SG90 Micro Servo"]
    Uno -->|"74HC595 + PWM D3,D5,D6,D11"| Shield["L293D Motor Shield"]
    Shield -->|"M1,M2 Left / M3,M4 Right"| Motors["4x TT DC Gear Motors"]
    Uno <-->|"Address 16 (0xA71C)"| EEPROM["Internal EEPROM"]
```

---

## Hardware Components

| Component | Qty | Role |
|---|---:|---|
| Arduino Uno R3 (compatible) | 1 | Main controller running `RobotTichHop.ino` and Serial protocol |
| L293D Motor Shield (V1-compatible) | 1 | Four-channel H-bridge motor driver (`M1`–`M4`) and servo header (`D10`) |
| HC-SR04 Ultrasonic Sensor | 1 | Forward and side obstacle distance sensing (up to `400 cm`) |
| SG90 Micro Servo | 1 | Pans the ultrasonic sensor to left (`170°`), center (`90°`), and right (`10°`) |
| TT Geared DC Motors + Wheels | 4 | Four-wheel differential drive (`M1`/`M2` left, `M3`/`M4` right) |
| Chassis & Power Accessories | – | 4WD acrylic chassis, external battery pack, jumper wires, USB cable |

---

## Wiring & Power Reference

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

### Pinout Mapping

| Subsystem | Pin / Channel | Function | Firmware Reference |
|---|---|---|---|
| **HC-SR04** | `TRIG` → `A0`, `ECHO` → `D2` | Ultrasonic distance measurement (`max 400 cm`) | `NewPing sonar(A0, 2, 400);` |
| **HC-SR04 / SG90** | `5V`, `GND` | Regulated `5 V` supply and common ground | Shield `5V` / `GND` |
| **SG90 Servo** | Signal → `D10` | Sensor pan angle (`170°` / `90°` / `10°`) | `CHAN_SERVO = 10` |
| **Left Motors** | `M1` (front), `M2` (rear) | Bidirectional H-bridge motor pair (polarity reverses with direction) | `chayMotBanh(1/2, ...)` |
| **Right Motors** | `M4` (front), `M3` (rear) | Bidirectional H-bridge motor pair (polarity reverses with direction) | `chayMotBanh(3/4, ...)` |
| **L293D Startup** | `D7` (`/OE`), `D11/D3/D6/D5` | `D7` pulled `HIGH` and PWM pins `LOW` at boot | `setup()` |

### Power Architecture

- **Logic vs. Motor Power:** USB supplies logic power and Serial communication to the Arduino Uno, while `EXT_PWR` delivers external battery power to the four DC motors. USB and external rails share a common ground and are not electrically isolated.
- **Manual vs. Autonomous Supply:** Keep battery power switched OFF while connecting or flashing over USB, and match your motor-shield power jumper setup to your specific board revision and battery pack. When operating untethered in Autonomous mode (USB disconnected), the battery supply must power both the Arduino logic rail and the motor rail.

---

## Manual Control

- **Port Discovery & Handshake:** Qt scans available Serial ports, prioritizes descriptions containing `Arduino` or `CH340`, opens the port at `115200` baud, waits `2000 ms` (`BootWait`, ignoring early boot bytes), sends `'?'`, and accepts `ROBOT_DUAL_V3` only during `HandshakeWait` within `1500 ms`.
- **Driving & Watchdog:** Entering Manual sends `'M'`. Holding an arrow key or on-screen directional button sends `'U'` / `'D'` / `'L'` / `'R'` every `65 ms`; releasing sends `'S'`. If no directional byte arrives within `250 ms` (`MAT_LENH_MS`), Arduino stops the motors.
- **Direction Settle & Staggered Start:** Direction changes insert a non-blocking `75 ms` stop pause. Forward motion (`'U'`) ramps motors sequentially (`M2` at `0 ms`, `M1`/`M4` at `>= 50 ms`, `M3` at `>= 100 ms`) using calibrated PWM values (`PWM_TRAI = 60`, `PWM_PHAI = 106`, `PWM_RE_TRAI = 95`, `PWM_RE_PHAI = 95`).
- **Fail-Safe Cutoffs:** Pressing `Space`, clicking Emergency Stop, closing the app, losing window focus, or receiving `IDLE` immediately locks Manual mode, stops the repeat timer, and blocks any currently held key until released and deliberately re-enabled.
- **Overlapping Keys:** Pressing a second arrow key while holding one sends `'S'` (`release()`) rather than blending directions; release the active key before choosing the next direction.

---

## Autonomous Obstacle Avoidance

### One-Shot EEPROM Launch

1. In Step 2 of the Autonomous Preparation screen, Qt persists its local fail-safe state (`QSettings`) before sending `'B'` to the Arduino.
2. Arduino writes `0xA71C` (`VE_AUTO_PIN`) to EEPROM address `16` and replies `PIN_READY`.
3. In Step 3, Qt closes the Serial port cleanly without sending `'X'` so the operator can unplug USB, enable battery power for Arduino and motors, and place the robot on an open floor.
4. On boot, `kiemTraAutoDaLuu()` reads address `16`, immediately clears it back to `0` (one-shot execution), switches to `AUTO_BANG_PIN`, and waits `5000 ms` (`CHO_SAU_KHI_BAT_PIN`) before moving.

### Navigation Flowchart

```mermaid
flowchart TD
    Start["Attach servo on D10 (if needed), center 90° (300 ms)"] --> Front["Measure front distance (no echo = 200 cm)"]
    Front --> Clear{"Front >= 30 cm?"}
    Clear -->|"Yes"| GoFwd["Reset turn attempts · Drive forward · Wait 70 ms"]
    GoFwd --> Front
    Clear -->|"No"| Stop["Stop wheels"]
    Stop --> Stuck{"Turn attempts >= 3?"}
    Stuck -->|"Yes"| Halt["Switch to DANG_DUNG (IDLE)"]
    Stuck -->|"No"| Rev["Wait 80 ms · Reverse 800 ms · Stop"]
    Rev --> Scan["Scan Left (170°, 600 ms) & Right (10°, 600 ms)"]
    Scan --> Blocked{"Left < 30 cm AND Right < 30 cm?"}
    Blocked -->|"Yes"| Halt
    Blocked -->|"No"| Pick["Increment turn attempts · Pick wider side (tie -> Left)"]
    Pick --> Turn["Re-measure chosen side; if >= 30 cm, turn up to 400 ms (wait 70 ms then measure)"]
    Turn --> Center["Stop wheels · Center servo 90° (300 ms)"]
    Center --> Front
```

**In-Turn Distance Check (`reVeBenThoang()`):** Before pivoting, the robot re-measures the chosen side (`170°` or `10°`) and aborts if `< 30 cm`. While turning toward the `400 ms` target (`THOI_GIAN_RE`), whenever more than `100 ms` remain, the loop waits `70 ms` (`choTrongAuto(70)`) and then measures distance (`doKhoangCach()`), stopping early if an obstacle `< 30 cm` appears or if `'X'`/`'?'` exits Auto mode. During the final `<= 100 ms`, it waits the remaining duration without another ping and stops the wheels.

---

## Communication Protocol

- **Serial Link:** `115200` baud (`8N1`). Each `docLenhTuMayTinh()` call reads up to `32` bytes and evaluates `'X'` before `'M'` and `'B'`.

| Direction | Token | Meaning |
|---|---|---|
| Qt → Arduino | `?` | Handshake probe; stops `AUTO_BANG_PIN` if active |
| Qt → Arduino | `M` | Clears EEPROM launch token and enters `MANUAL` (no firmware ACK) |
| Qt → Arduino | `B` | Writes `0xA71C` to EEPROM when in `DANG_DUNG` |
| Qt → Arduino | `U` / `D` / `L` / `R` | Forward / Reverse / Left / Right (repeated every `65 ms`) |
| Qt → Arduino | `S` | Key release – stops motion while remaining in `MANUAL` |
| Qt → Arduino | `X` | Stops motors, detaches servo, enters `DANG_DUNG`, clears EEPROM token |
| Arduino → Qt | `ROBOT_DUAL_V3` | Handshake response to `?` |
| Arduino → Qt | `PIN_READY` | Confirms `0xA71C` was written to EEPROM |
| Arduino → Qt | `IDLE` | Emitted in `doiCheDo(DANG_DUNG)` immediately before `EEPROM.put(16, 0)` |

**Protocol Design Notes:** Because the lightweight single-byte Serial protocol does not include transaction IDs or an EEPROM readback command, Qt tracks autonomous save/cancel states fail-safe across timeouts, disconnections, and restarts via `QSettings`, only advances the checklist on `PIN_READY` during an active `SavePending` request, and requires explicit operator confirmation before unlocking Manual after an unresolved Auto state.

---

## Qt User Interface

Implemented in `src/manual_main.cpp`, `src/manualwindow.h`, and `src/manualwindow.cpp` using `QStackedWidget`, `QSerialPort`, `QTimer` (`repeat_`, `settle_`, `autoTimer_`), Signals & Slots (`commandSent`, `readyRead`, `errorOccurred`), centralized `Qt Style Sheet` styling (`kStyle`), and embedded **Be Vietnam Pro** fonts (`qt_add_resources`).

| 1. Connect Robot (`ConnectPage`) | 2. Choose Mode (`ModePage`) |
|---|---|
| <img src="docs/images/ui-after-1-connect.png" alt="Screen 1 – Connect Robot screen in offline simulation" width="440"> | <img src="docs/images/ui-after-2-mode.png" alt="Screen 2 – Mode Selection screen in offline simulation" width="440"> |
| Prioritizes Arduino/CH340 ports, verifies firmware with `?`/`ROBOT_DUAL_V3` and timeout protection, and supports manual port selection. | Presents two clear operating-mode cards and enforces Manual lockouts whenever a prior autonomous EEPROM state requires operator attention. |

| 3. Keyboard Driving (`DrivePage`) | 4. Autonomous Preparation (`AutoPage`) |
|---|---|
| <img src="docs/images/ui-after-3-drive.png" alt="Screen 3 – Keyboard Driving screen in offline simulation" width="440"> | <img src="docs/images/ui-after-4-auto.png" alt="Screen 4 – Autonomous Mode Preparation screen in offline simulation" width="440"> |
| Shows active command state, arrow-key highlights, last-command timestamp, and a `104 px` red Emergency Stop button (`Space`). | Guides 5 sequential steps, disconnects cleanly without sending `'X'` before USB removal, and tracks cancellation states safely. |

---

## Installation and Usage

### 1. Build & Run the Qt Desktop Application (Windows)

**Verified Build Toolchain:**
- **Qt:** Qt 6.12.0 (`Widgets`, `SerialPort`) – MinGW 64-bit kit
- **Compiler:** MinGW-w64 GCC `13.1.0`
- **Build Tools:** CMake `3.30.5` and Ninja `1.12.1` (`CMakeLists.txt` sets `3.16`, while **Qt 6.12.0 requires CMake `>= 3.25`** per `Qt6ConfigExtras.cmake`)

```powershell
# Add Qt runtime, MinGW, Ninja, and CMake to PATH (adjust C:\Qt to your Qt root)
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"

# Configure & build
cmake -S . -B build/verify -G Ninja -DCMAKE_BUILD_TYPE=Debug `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64 `
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe
cmake --build build/verify

# Run with hardware (requires Qt6Core/Widgets/SerialPort DLLs on PATH)
.\build\verify\RobotTichHopQt.exe

# Or run in offline simulation mode
.\build\verify\RobotTichHopQt.exe --offline
```

*(You can also open `CMakeLists.txt` directly in Qt Creator with a Qt 6 MinGW kit and click **Run**.)*

### 2. Compile & Flash the Arduino Firmware

**Verified Firmware Toolchain & Dependencies:**
- **CLI / Core:** `arduino-cli` `1.6.0`, `Arduino AVR Boards` (`arduino:avr`) `1.8.8` (`arduino:avr:uno`)
- **Motor Driver:** `Adafruit Motor Shield R4 Compatible` (`AFMotor_R4.h`) `1.0.0` — [GitHub](https://github.com/PhoenixSmaug/AFMotor-Shield-R4-Compatible) / Arduino Library Manager
- **Ultrasonic Sensor:** `NewPing` (`NewPing.h`) `1.9.7` — [Bitbucket](https://bitbucket.org/teckel12/arduino-new-ping/wiki/Home) / Arduino Library Manager
- **Servo:** `Servo` (`Servo.h`) `1.3.0` — [Arduino Reference](https://www.arduino.cc/reference/en/libraries/servo/) / install via Arduino IDE Library Manager or `arduino-cli lib install "Servo@1.3.0"`
- **EEPROM:** `EEPROM` `2.0` — bundled with `arduino:avr` `1.8.8`

**Arduino IDE:** Open `firmware/RobotTichHop/RobotTichHop.ino`, select **Arduino Uno**, keep external motor power OFF while connected over USB, and upload.

**Arduino CLI (compile check):**
```powershell
arduino-cli compile --fqbn arduino:avr:uno firmware/RobotTichHop
```

> **Arduino CLI `Servo.h` Note:** If `Servo` is not in your user libraries folder, install it with `arduino-cli lib install "Servo@1.3.0"`. If Arduino IDE already provides it under `Arduino15\libraries`, pass both library paths:
> ```powershell
> arduino-cli compile --fqbn arduino:avr:uno `
>   --libraries "$env:LOCALAPPDATA\Arduino15\libraries" `
>   --libraries "$([Environment]::GetFolderPath('MyDocuments'))\Arduino\libraries" `
>   firmware/RobotTichHop
> ```

---

## Validation & Offline Simulation

- **Physical Robot Demonstration:** The complete physical 4WD robot running `RobotTichHop.ino` was successfully built, demonstrated, and operated reliably in both USB manual control and untethered autonomous obstacle-avoidance runs.
- **Offline Simulation & Regression Testing:** Launching `RobotTichHopQt.exe --offline` simulates port discovery and firmware replies (`PIN_READY`, `IDLE`) without hardware. Recent desktop safety refinements (fail-safe Auto/EEPROM state persistence, `QSettings` error handling, handshake timeout, `IDLE` manual lockout, and stale `PIN_READY` rejection) and the UI screenshots in this README were validated via `--offline` execution and automated mock-transport regression tests rather than re-run on physical hardware.

---

## Operating Limitations & Safety Notes

- **No Rear Obstacle Sensor:** When an obstacle is detected (`< 30 cm`), the robot reverses for `800 ms` blindly; keep space clear behind the vehicle and away from table edges or stairs.
- **Ultrasonic No-Echo Convention:** When `sonar.ping_cm()` returns `0` (out of `400 cm` range or missed angled reflection), `doKhoangCach()` maps it to `200 cm` clear.
- **Open-Loop Timing & Calibrated PWM:** Reverse (`800 ms`) and pivot (`400 ms`) maneuvers are time-based without wheel encoders or an IMU; asymmetric PWM (`60` left vs. `106` right) was calibrated for this chassis's four TT motors.
- **No Remote STOP After USB Removal:** Once USB is unplugged for autonomous battery operation, stop the robot physically using the battery power switch.
- **Overlapping Arrow Keys & Window Focus:** Pressing a second arrow key while holding another stops motion (`'S'`); leaving the Qt window immediately sends `'X'`.

---

## Team Members

**Group 2 – Programming Techniques**  
Hanoi University of Science and Technology (HUST)

- **Trần Đức Long**
- **Nguyễn Trọng Nhật Minh**
- **Đinh Bảo Sơn**
- **Lê Minh Hiển**

---

## Third-Party Dependencies & Notices

No repository-wide source license has been assigned by the authors. Third-party assets and external libraries retain their respective licenses:

- **Be Vietnam Pro (`fonts/`):** SIL Open Font License 1.1 (`fonts/OFL.txt`, Copyright 2021 The Be Vietnam Pro Project Authors).
- **Adafruit Motor Shield R4 Compatible (`AFMotor_R4.h`):** BSD 3-Clause License (external Arduino library).
- **NewPing (`NewPing.h`):** Tim Eckel's custom license — as-is private/commercial use permitted, forks/derivatives not permitted without permission (external library, not vendored here).
- **Servo (`Servo.h`) & EEPROM (`EEPROM.h`):** LGPL-2.1 (Arduino libraries).
- **Qt 6 (`Widgets`, `SerialPort`):** External framework linked dynamically via CMake.
