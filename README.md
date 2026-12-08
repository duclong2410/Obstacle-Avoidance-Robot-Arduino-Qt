# Obstacle Avoidance Robot – Arduino & Qt 6

A dual-mode 4WD ultrasonic obstacle-avoidance robot combining **Arduino Uno** firmware (`firmware/RobotTichHop/RobotTichHop.ino`) with a **Qt 6 (C++17)** desktop control application (`src/`). Built for the **Programming Techniques (*Kỹ thuật lập trình*)** course at **Hanoi University of Science and Technology (HUST)** by **Group 2**.

<p align="center">
  <img src="docs/images/robot-prototype.png" alt="4WD Ultrasonic Obstacle Avoidance Robot Hardware Prototype" width="640">
</p>

---

## Quick Start

### Try the Desktop App Without Hardware (Offline Simulation)

On Windows with **Qt 6.12.0 (MinGW 64-bit)**, **CMake**, and **Ninja**:

```powershell
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build/release
.\build\release\RobotTichHopQt.exe --offline
```

*(Adjust `C:\Qt\...` to match your local Qt installation path; see [Installation and Usage](#installation-and-usage) for full details and Arduino firmware setup.)*

---

## UI/UX Improvements – Before and After

Following lecturer feedback on the initial single-screen form, the Qt interface was redesigned around **Jakob Nielsen's 10 Usability Heuristics** and **HMI (ISA-101)** principles while keeping the Arduino Serial protocol unchanged.

| Before (Initial 1-Screen UI) | After (4-Screen Guided UI – Drive Screen) |
|---|---|
| <img src="docs/images/ui-before.png" alt="Initial single-screen Qt UI before redesign" width="320"> | <img src="docs/images/ui-after-3-drive.png" alt="Redesigned Qt UI – Keyboard Driving screen (offline simulation)" width="460"> |

*Note: All desktop UI screenshots in this README were captured from the Qt application in `--offline` simulation mode, not during live physical robot operation.*

| Area | Before (1 Screen) | After (4 Screens) |
|---|---|---|
| **Workflow** | All controls stacked in one column; users had to guess a 5-step sequence | `QStackedWidget` flow (`Connect` → `Mode` → `Drive` / `Auto`) with one primary task per screen |
| **Status Clarity** | Plain gray text; no key press highlight | Top 3-step stepper, color-coded status pill, active key highlight, command display (`Lệnh điều khiển`), and timestamp |
| **Error Prevention** | Overloaded checkbox (`Cho phép điều khiển`) and single-sentence Auto instructions | Mode cards, finite handshake timeout, 5-step sequential Auto checklist, and explicit cancel/disconnect state tracking |
| **Safety Controls** | Red `STOP · Space` button and focus-loss auto-stop | Preserved focus-loss auto-stop and enlarged `104 px` red Emergency Stop button (`Space`) |

---

## Project Overview & Key Features

- **Dual-Mode Operation:** USB-tethered manual driving (`MANUAL`) and battery-powered autonomous obstacle avoidance (`AUTO_BANG_PIN`) under one central Arduino state machine (`DANG_DUNG` / `IDLE` by default).
- **4-Screen Qt 6 Desktop App:** Uses `QStackedWidget`, `QSerialPort`, `QTimer`, Signals & Slots, `Qt Style Sheet`, and embedded **Be Vietnam Pro** fonts.
- **EEPROM Single-Use Autonomous Launch:** Saves magic token `0xA71C` at EEPROM address `16` so the robot remembers an Auto launch request across USB disconnect and power-cycling, then immediately clears it on boot (`kiemTraAutoDaLuu()`).
- **Watchdog Auto-Stop:** Qt repeats held direction commands every `65 ms`; if Arduino receives no direction command for `250 ms` (`MAT_LENH_MS`), receives `'S'`/`'X'`, or the Qt window loses focus, motors stop automatically.
- **Motor Startup Protection:** Disables L293D shift-register outputs (`D7` HIGH) and pulls PWM pins `{11, 3, 6, 5}` LOW before motor initialization; enforces a `75 ms` pause on direction changes and staggered forward startup (`M2` → `M1`/`M4` → `M3`).
- **Offline Simulation (`--offline`):** Exercises the complete four-screen Qt workflow and command signals without physical hardware.

---

## System Architecture

Qt manages port discovery, handshake verification, operator input, and guided state transitions; the Arduino directly reads the ultrasonic sensor, drives the servo and motors, and enforces timing-critical safety cutoffs.

```mermaid
flowchart LR
    Operator["Operator (Keyboard / Mouse)"] --> Qt["Qt 6 App (ManualWindow)"]
    Qt <-->|"USB Serial 115200 baud"| Uno["Arduino Uno (RobotTichHop.ino)"]
    Uno -->|"TRIG A0 / ECHO D2"| Sonar["HC-SR04 Ultrasonic"]
    Uno -->|"PWM D10"| Servo["SG90 Micro Servo"]
    Uno -->|"74HC595 + PWM D3,D5,D6,D11"| Shield["L293D Motor Shield"]
    Shield -->|"M1,M2 Left / M3,M4 Right"| Motors["4x TT DC Gear Motors"]
    Uno <-->|"Address 16 (0xA71C)"| EEPROM["Internal EEPROM"]
```

---

## Hardware Components

| Component | Qty | Role |
|---|---:|---|
| Arduino Uno R3 (compatible) | 1 | Runs `RobotTichHop.ino` and Serial protocol |
| L293D Motor Shield (V1-compatible) | 1 | Drives 4 DC motor outputs (`M1`–`M4`) and servo header (`D10`) |
| HC-SR04 Ultrasonic Sensor | 1 | Measures obstacle distance up to `400 cm` |
| SG90 Micro Servo | 1 | Rotates HC-SR04 to left (`170°`), center (`90°`), and right (`10°`) |
| TT Geared DC Motors + Wheels | 4 | Four-wheel differential drive (`M1`/`M2` left, `M3`/`M4` right) |
| Accessories | – | 4WD chassis, external battery pack, jumper wires, USB cable |

---

## Wiring Diagram & Power Reference

> **Hardware Verification Notice:** Pin assignments (`A0`, `D2`, `D10`, `M1`–`M4`) are verified directly from `RobotTichHop.ino` and Presentation V5. Exact battery voltage ratings and motor-shield power jumper behavior depend on the specific shield revision, motors, and battery pack used; treat power wiring below as a **reference configuration** and verify it on the physical robot before applying power.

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

### Verified Pinout

| Subsystem | Pin / Channel | Function | Firmware Definition |
|---|---|---|---|
| **HC-SR04** | `TRIG` → `A0`, `ECHO` → `D2` | Ultrasonic distance measurement (`max 400 cm`) | `NewPing sonar(A0, 2, 400);` |
| **HC-SR04 / SG90** | `5V`, `GND` | Regulated `5 V` supply and common ground | Shield `5V` / `GND` |
| **SG90 Servo** | Signal → `D10` | Sensor pan angle (`170°` / `90°` / `10°`) | `CHAN_SERVO = 10` |
| **Left Motors** | `M1` (front), `M2` (rear) | Bidirectional H-bridge motor pair (polarity reverses with direction; not fixed `+`/`GND`) | `chayMotBanh(1/2, ...)` |
| **Right Motors** | `M4` (front), `M3` (rear) | Bidirectional H-bridge motor pair (polarity reverses with direction; not fixed `+`/`GND`) | `chayMotBanh(3/4, ...)` |
| **L293D Init** | `D7` (`/OE`), `D11/D3/D6/D5` | `D7` pulled `HIGH` and PWM pins `LOW` at startup | `setup()` |

### Power Supply Guidelines

- **Separate Logic vs. Motor Power:** USB supplies logic power and Serial communication for the Arduino Uno, not sufficient drive current for four DC motors under load. Motor power is supplied through `EXT_PWR` from the battery pack. Do not assume electrical isolation between USB and external power rails.
- **Manual Mode (USB Connected):** Keep the battery power switch OFF while flashing or preparing connections; verify your shield's power-jumper setup before turning on motor power so external battery voltage does not conflict with USB `5 V`.
- **Autonomous Mode (Untethered):** Once USB is unplugged, the battery pack and on-board power wiring (such as the shield's power jumper, verified against your physical board) must supply both the **Arduino logic rail** and the **motor power rail** for independent operation.

---

## Manual Control

- **Port Selection & Handshake:** Qt scans available Serial ports, prioritizes descriptions containing `Arduino` or `CH340`, opens the selected port at `115200` baud, waits `2000 ms` (`BootWait`, ignoring early bytes), sends `'?'`, and accepts `ROBOT_DUAL_V3` only while in `HandshakeWait` within `1500 ms` (timing out cleanly if silent). Because the protocol has no transaction ID, late replies arriving *after* `'?'` cannot be distinguished with absolute certainty.
- **Driving, Watchdog & Fail-Safe `IDLE` Lock:** Entering Manual sends `'M'`. Holding an arrow key or on-screen directional button sends `'U'` / `'D'` / `'L'` / `'R'` and repeats every `65 ms`; releasing sends `'S'`. If Arduino receives no directional byte for `250 ms` (`MAT_LENH_MS`), it stops automatically. If Qt receives `IDLE` during Manual, it immediately locks Manual, stops the repeat timer, blocks any currently held key until released, and never auto-re-sends `'M'` or resumes movement; the user must release the key and explicitly re-enable Manual.
- **Direction Pause & Staggered Start:** Changing direction stops all motors for a non-blocking `75 ms` settle window. Forward motion (`'U'`) energizes motors in stages (`M2` at `0 ms`, `M1`/`M4` at `>= 50 ms`, `M3` at `>= 100 ms`) with calibrated PWM values (`PWM_TRAI = 60`, `PWM_PHAI = 106`, `PWM_RE_TRAI = 95`, `PWM_RE_PHAI = 95`).
- **Safety Cutoffs:** Clicking **Dừng khẩn cấp**, pressing `Space`, closing the app, or switching to another window immediately sends `'X'` and locks Manual.
- **Overlapping Key Limitation:** Holding a second arrow key while another is already held triggers `release()` (`'S'`) rather than blending directions; release the current key before pressing the next.

---

## Autonomous Obstacle Avoidance

### EEPROM Launch Flow

1. While connected over USB in `DANG_DUNG` (`IDLE`), Step 2 of the Qt Auto checklist sends `'B'`.
2. Arduino writes `0xA71C` (`VE_AUTO_PIN`) to EEPROM address `16` and replies `PIN_READY`.
3. In Step 3, Qt closes the Serial port cleanly **without** sending `'X'` so the user can unplug USB, verify battery power for Arduino and motors, and switch power ON.
4. On boot, `kiemTraAutoDaLuu()` checks address `16`. If `0xA71C` is present, it immediately writes `0` back to EEPROM (one-shot execution), enters `AUTO_BANG_PIN`, and waits `5000 ms` (`CHO_SAU_KHI_BAT_PIN`) before moving.

### Algorithm Flowchart (Based on Presentation V5, Slide 17)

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

**In-Turn Distance Check (`reVeBenThoang()`):** Before pivoting, the robot re-measures the chosen side (`170°` or `10°`); if `< 30 cm`, it aborts the turn. While turning toward the `400 ms` target (`THOI_GIAN_RE`), whenever more than `100 ms` remain, the loop first waits `70 ms` via `choTrongAuto(70)` and then measures distance with `doKhoangCach()`, stopping early if `< 30 cm` or if `'X'`/`'?'` exits Auto mode. For the final `<= 100 ms`, it waits the remaining duration without another ping and stops the wheels.

---

## Communication Protocol

- **Serial Parameters:** `115200` baud, `8N1`, up to `32` bytes read per `docLenhTuMayTinh()` call with `'X'` prioritized over `'M'` and `'B'`.

| Direction | Token | Meaning |
|---|---|---|
| Qt → Arduino | `?` | Handshake probe; stops `AUTO_BANG_PIN` if active |
| Qt → Arduino | `M` | Clears EEPROM Auto ticket and enters `MANUAL` (no firmware ACK) |
| Qt → Arduino | `B` | Saves `0xA71C` to EEPROM when in `DANG_DUNG` |
| Qt → Arduino | `U` / `D` / `L` / `R` | Forward / Reverse / Left / Right (repeated every `65 ms`) |
| Qt → Arduino | `S` | Key release – stop movement while staying in `MANUAL` |
| Qt → Arduino | `X` | Stop motors, detach servo, set `DANG_DUNG`, clear EEPROM ticket |
| Arduino → Qt | `ROBOT_DUAL_V3` | Handshake response to `?` |
| Arduino → Qt | `PIN_READY` | Confirms `0xA71C` written to EEPROM |
| Arduino → Qt | `IDLE` | Emitted inside `doiCheDo(DANG_DUNG)` (before `EEPROM.put(16, 0)`) |

**Fail-Safe Auto Cancellation & Protocol Limitation:** `RobotTichHop.ino` prints `IDLE` *before* calling `EEPROM.put(16, 0)` and provides neither transaction IDs nor an EEPROM readback command. Consequently, once Qt attempts `'B'`, it treats EEPROM as potentially armed across timeouts, disconnects, reconnects, and app restarts (`QSettings` persistence). Sending `'X'` and receiving `IDLE` transitions to `CancelResponded`—not `NotSaved`—and does **not** prove EEPROM was cleared. Qt keeps an explicit warning visible and keeps Manual locked until the operator confirms physical robot safety (which unlocks Manual for the active session without claiming EEPROM erasure). Absolute EEPROM verification would require a future firmware protocol revision.

---

## Qt User Interface

Implemented in `src/manual_main.cpp`, `src/manualwindow.h`, and `src/manualwindow.cpp` using `QStackedWidget`, `QSerialPort`, `QTimer` (`repeat_`, `settle_`, `autoTimer_`), Signals & Slots (`commandSent`, `readyRead`, `errorOccurred`), `Qt Style Sheet` (`kStyle`), and bundled **Be Vietnam Pro** fonts (`qt_add_resources`).

| 1. Connect Robot (`ConnectPage`) | 2. Choose Mode (`ModePage`) |
|---|---|
| <img src="docs/images/ui-after-1-connect.png" alt="Screen 1 – Connect Robot (offline simulation)" width="440"> | <img src="docs/images/ui-after-2-mode.png" alt="Screen 2 – Choose Mode (offline simulation)" width="440"> |
| Prioritizes Arduino/CH340 ports, verifies firmware via `?`/`ROBOT_DUAL_V3` in `HandshakeWait` with timeout, and supports manual port selection. | Presents plain-language mode cards and enforces fail-safe Manual lockouts whenever a prior Auto EEPROM state is unverified. |

| 3. Keyboard Driving (`DrivePage`) | 4. Autonomous Prep (`AutoPage`) |
|---|---|
| <img src="docs/images/ui-after-3-drive.png" alt="Screen 3 – Keyboard Driving (offline simulation)" width="440"> | <img src="docs/images/ui-after-4-auto.png" alt="Screen 4 – Autonomous Preparation (offline simulation)" width="440"> |
| Displays control command state (`Lệnh điều khiển`), active key highlight, timestamp, and `104 px` Emergency Stop (`Space`). | Guides 5 sequential steps, disconnects without sending `'X'` for battery Auto, and tracks unverified cancel/EEPROM states honestly. |

---

## Installation and Usage

### 1. Build & Run Qt Desktop App (Windows)

**Tested Toolchain (Verified Build):**
- **Qt:** Qt 6.12.0 (`Widgets`, `SerialPort`) – MinGW 64-bit kit
- **Compiler:** MinGW-w64 GCC `13.1.0` (bundled with Qt MinGW kit)
- **Build Tools:** CMake **`3.30.5`** and Ninja **`1.12.1`** (`CMakeLists.txt` declares `3.16`, while **Qt 6.12.0 requires CMake `>= 3.25`** per `Qt6ConfigExtras.cmake`)

```powershell
# Add Qt runtime, MinGW, Ninja, and CMake to PATH (adjust C:\Qt to your Qt root)
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"

# Configure & build
cmake -S . -B build/verify -G Ninja -DCMAKE_BUILD_TYPE=Debug `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64 `
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe
cmake --build build/verify

# Run with real hardware (requires Qt6Core/Widgets/SerialPort DLLs on PATH)
.\build\verify\RobotTichHopQt.exe

# Or run in offline simulation mode
.\build\verify\RobotTichHopQt.exe --offline
```

*(Alternatively, open `CMakeLists.txt` directly in Qt Creator with a Qt 6 MinGW kit and click **Run**.)*

### 2. Compile & Flash Arduino Firmware

**Tested Firmware Toolchain & Dependencies:**
- **CLI / Core:** `arduino-cli` **1.6.0**, `Arduino AVR Boards` (`arduino:avr`) **1.8.8** (`arduino:avr:uno`)
- **Motor Library:** `Adafruit Motor Shield R4 Compatible` (`AFMotor_R4.h`) **1.0.0** — [GitHub](https://github.com/PhoenixSmaug/AFMotor-Shield-R4-Compatible) / Arduino Library Manager
- **Ultrasonic Library:** `NewPing` (`NewPing.h`) **1.9.7** — [Bitbucket](https://bitbucket.org/teckel12/arduino-new-ping/wiki/Home) / Arduino Library Manager
- **Servo Library:** `Servo` (`Servo.h`) **1.3.0** — [Arduino Reference](https://www.arduino.cc/reference/en/libraries/servo/) / install via Arduino IDE Library Manager or `arduino-cli lib install "Servo@1.3.0"` if not already present
- **EEPROM Library:** `EEPROM` **2.0** — bundled with `arduino:avr` 1.8.8

**Arduino IDE:** Open `firmware/RobotTichHop/RobotTichHop.ino`, select **Arduino Uno**, keep motor battery power OFF while connected via USB, and upload.

**Arduino CLI (compile check):**
```powershell
arduino-cli compile --fqbn arduino:avr:uno firmware/RobotTichHop
```

> **Arduino CLI `Servo.h` Troubleshooting:** If `Servo` is not installed in your user libraries folder, install it separately with `arduino-cli lib install "Servo@1.3.0"`. If Arduino IDE already provides `Servo` under `Arduino15\libraries`, pass both library paths explicitly:
> ```powershell
> arduino-cli compile --fqbn arduino:avr:uno `
>   --libraries "$env:LOCALAPPDATA\Arduino15\libraries" `
>   --libraries "$([Environment]::GetFolderPath('MyDocuments'))\Arduino\libraries" `
>   firmware/RobotTichHop
> ```

---

## Offline Simulation & Validation Scope

Running `RobotTichHopQt.exe --offline` populates a simulated port (`Mô phỏng (không cần robot)`), bypasses Serial port I/O, simulates `PIN_READY` / `IDLE` replies via `QTimer::singleShot`, and emits `commandSent` for all actions.

- **Physical Robot Demonstration:** The project owner successfully demonstrated the physical 4WD robot running the unchanged `RobotTichHop.ino` firmware.
- **Simulation-Only Validation of Recent Qt Fixes:** The recent Qt desktop safety fixes (fail-safe Auto/EEPROM state tracking, `QSettings` error handling, handshake timeout, `IDLE` lockout, and stale `PIN_READY` rejection) and README screenshots were validated in `--offline` mode and automated mock-transport regression tests—not re-tested on physical hardware.

---

## Safety Considerations and Limitations

- **No Rear Obstacle Sensor:** Upon detecting an obstacle `< 30 cm`, the robot reverses for `800 ms` blindly; keep the area behind the robot clear and stay away from stairs or table edges.
- **No-Echo Convention (`200 cm`):** When `sonar.ping_cm()` returns `0` (no echo within `400 cm` or missed angled reflection), `doKhoangCach()` maps it to `200 cm` clear.
- **Open-Loop Timing & Calibrated PWM:** Reverse (`800 ms`) and turn (`400 ms`) are time-based without encoders or IMU feedback; asymmetric PWM (`60` left vs. `106` right) was tuned for this specific chassis.
- **No Remote STOP After USB Unplug:** Once USB is disconnected for autonomous operation, Qt cannot send `'X'`; stop the robot physically using the battery power switch.
- **Overlapping Arrow Keys & Window Focus:** Pressing a second arrow key while holding one stops motion (`'S'`); switching away from the Qt window automatically sends `'X'`.
- **Hardware Power Verification Required:** Verify battery voltage, shield jumper settings, and polarity on the physical robot before energizing motors.

---

## Team Members

**Group 2 – Programming Techniques (*Kỹ thuật lập trình*)**  
Hanoi University of Science and Technology (HUST)

- **Trần Đức Long**
- **Nguyễn Trọng Nhật Minh**
- **Đinh Bảo Sơn**
- **Lê Minh Hiển**

---

## Third-Party Dependencies & Notices

No repository-wide source code license has been assigned by the authors. Third-party assets and external libraries retain their respective licenses:

- **Be Vietnam Pro (`fonts/`):** SIL Open Font License 1.1 (`fonts/OFL.txt`, Copyright 2021 The Be Vietnam Pro Project Authors).
- **Adafruit Motor Shield R4 Compatible (`AFMotor_R4.h`):** BSD 3-Clause License (external Arduino library).
- **NewPing (`NewPing.h`):** Tim Eckel's custom license — as-is private/commercial use permitted, forks/derivatives not permitted without permission (external library, not vendored here).
- **Servo (`Servo.h`) & EEPROM (`EEPROM.h`):** LGPL-2.1 (Arduino libraries).
- **Qt 6 (`Widgets`, `SerialPort`):** External framework linked dynamically via CMake.
