# Obstacle Avoidance Robot – Arduino & Qt 6

A dual-mode four-wheel ultrasonic obstacle-avoidance robot combining **Arduino Uno** embedded firmware (`firmware/RobotTichHop/RobotTichHop.ino`) with a **Qt 6 (C++17)** desktop control application (`src/`). Led and primarily engineered by **Trần Đức Long** (Project Lead & Primary Developer), the physical robot was built, demonstrated, and operated reliably in both USB manual control and untethered autonomous navigation.

<p align="center">
  <img src="docs/images/robot-prototype.png" alt="Four-Wheel Ultrasonic Obstacle Avoidance Robot Prototype" width="620">
</p>

## Key Highlights

- **Dual-Mode Embedded Control:** Unified Arduino state machine (`DANG_DUNG` idle default) switching cleanly between USB-tethered manual driving (`MANUAL`) and battery-powered obstacle avoidance (`AUTO_BANG_PIN`).
- **Four-Screen Qt 6 Desktop UI:** Redesigned from a single form into a guided workflow (`Connect` → `Mode` → `Drive` / `Auto`) using `QStackedWidget`, `QSerialPort`, `QTimer`, Signals & Slots, `Qt Style Sheet`, and embedded **Be Vietnam Pro** fonts.
- **One-Shot EEPROM Autonomous Launch:** Persists launch token `0xA71C` at EEPROM address `16` across USB disconnect and power cycling, then clears it immediately on boot (`kiemTraAutoDaLuu()`) before a `5 s` safety delay.
- **Safety & Watchdog Protection:** `65 ms` manual command repetition with a `250 ms` Arduino command-loss auto-stop (`MAT_LENH_MS`), `75 ms` direction-change settle, staggered forward startup (`M2` → `M1`/`M4` → `M3`), focus-loss stop, and fail-safe `IDLE` / `QSettings` lockouts.
- **Offline Simulation (`--offline`):** Exercises the complete four-screen UI, keyboard controls, and fail-safe transitions without physical hardware.

---

## UI/UX Redesign & Four-Screen Walkthrough

The desktop interface was redesigned around **Jakob Nielsen's 10 Usability Heuristics** and **HMI (ISA-101)** principles while keeping the Arduino Serial protocol unchanged. *(Desktop UI labels are in Vietnamese; screenshots were captured live in `--offline` simulation mode.)*

| Before (Initial 1-Screen Prototype) | After (Redesigned Manual Drive Screen) |
|---|---|
| <img src="docs/images/ui-before.png" alt="Initial single-screen Qt prototype" width="300"> | <img src="docs/images/ui-after-3-drive.png" alt="Redesigned Qt keyboard driving screen in offline mode" width="440"> |

| 1. Connect Robot (`ConnectPage`) | 2. Choose Mode (`ModePage`) |
|---|---|
| <img src="docs/images/ui-after-1-connect.png" alt="Screen 1 – Connect Robot (offline mode)" width="420"> | <img src="docs/images/ui-after-2-mode.png" alt="Screen 2 – Mode Selection (offline mode)" width="420"> |
| Prioritizes Arduino/CH340 ports, verifies firmware via `?`/`ROBOT_DUAL_V3` with timeout protection, and supports manual port selection. | Replaces raw dropdowns with clear mode cards and enforces Manual lockouts if a prior autonomous EEPROM state needs operator attention. |

| 3. Keyboard Driving (`DrivePage`) | 4. Autonomous Preparation (`AutoPage`) |
|---|---|
| <img src="docs/images/ui-after-3-drive.png" alt="Screen 3 – Keyboard Driving (offline mode)" width="420"> | <img src="docs/images/ui-after-4-auto.png" alt="Screen 4 – Autonomous Preparation (offline mode)" width="420"> |
| Displays active command state, arrow-key highlights, timestamp, and a `104 px` Emergency Stop button (`Space`). | Guides 5 ordered steps, disconnects cleanly without sending `'X'` before USB removal, and tracks cancellation states fail-safe. |

---

## System Architecture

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
| Arduino Uno R3 (compatible) | 1 | USB / `115200` baud | Runs `RobotTichHop.ino` and Serial protocol |
| L293D Motor Shield (V1-compatible) | 1 | `D7` (`/OE`), `D11/D3/D6/D5` | Pulls `D7` HIGH and PWM pins LOW at boot (`setup()`) |
| HC-SR04 Ultrasonic Sensor | 1 | `TRIG` → `A0`, `ECHO` → `D2` | Distance sensing up to `400 cm` (`NewPing sonar(A0, 2, 400)`) |
| SG90 Micro Servo | 1 | Signal → `D10` (`5V` / `GND`) | Scans left (`170°`), center (`90°`), right (`10°`) (`CHAN_SERVO = 10`) |
| TT Geared DC Motors + Wheels | 4 | `M1`/`M2` (L), `M4`/`M3` (R) | Reversible H-bridge outputs (`chayMotBanh(1..4, ...)`) |

**Power Notes:** USB supplies logic power and Serial data to the Arduino; external battery power drives the four motors via `EXT_PWR` (common ground, not electrically isolated). Keep battery power OFF while flashing or connecting over USB, verify the shield power-jumper configuration for your board, and ensure the battery supplies both Arduino and motors when running Autonomous mode untethered.

---

## Navigation & Control Logic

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

- **In-Turn Distance Check (`reVeBenThoang()`):** Re-measures the chosen side before pivoting and aborts if `< 30 cm`. While turning toward `400 ms` (`THOI_GIAN_RE`), whenever `> 100 ms` remain, it waits `70 ms` (`choTrongAuto(70)`) and then measures (`doKhoangCach()`), halting early if `< 30 cm` or Serial exits Auto; for the final `<= 100 ms`, it finishes the wait without another ping.
- **Manual Driving:** Calibrated PWM constants (`PWM_TRAI = 60`, `PWM_PHAI = 106`, `PWM_RE_TRAI/PHAI = 95`), `75 ms` direction-change settle, staggered forward ramp-up, and fail-safe lockout on `Space`, focus loss, or `IDLE` (requiring key release and deliberate re-enable).

---

## Communication Protocol

USB Serial at **`115200` baud (`8N1`)**, reading up to `32` bytes per `docLenhTuMayTinh()` cycle with `'X'` prioritized over `'M'` and `'B'`.

| Direction | Token | Action / Meaning |
|---|---|---|
| Qt → Arduino | `?` | Handshake probe (accepted only in `HandshakeWait`); stops Auto if active |
| Qt → Arduino | `M` / `B` | Enter `MANUAL` (no ACK) / Save `0xA71C` to EEPROM when `DANG_DUNG` |
| Qt → Arduino | `U` / `D` / `L` / `R` | Forward / Reverse / Left / Right (repeated every `65 ms`) |
| Qt → Arduino | `S` / `X` | Stop motion in `MANUAL` / Stop motors, detach servo, enter `DANG_DUNG`, clear EEPROM |
| Arduino → Qt | `ROBOT_DUAL_V3` / `PIN_READY` / `IDLE` | Handshake reply / EEPROM saved / Entered `DANG_DUNG` (emitted before `EEPROM.put`) |

Because the single-byte protocol has no transaction IDs or EEPROM readback, Qt persists fail-safe Auto state via `QSettings` before sending `'B'`, advances the checklist only on `PIN_READY` during an active `SavePending` request, and requires explicit operator confirmation before unlocking Manual after an unresolved Auto state.

---

## Installation & Usage

### Qt 6 Desktop App (Windows)

Verified with **Qt 6.12.0 (MinGW 64-bit, `Widgets` + `SerialPort`)**, **MinGW-w64 GCC 13.1.0**, **CMake 3.30.5** (`CMakeLists.txt` sets `3.16`; **Qt 6.12 requires CMake `>= 3.25`**), and **Ninja 1.12.1**:

```powershell
$env:PATH = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build build/release

.\build\release\RobotTichHopQt.exe           # Hardware mode (USB Serial)
.\build\release\RobotTichHopQt.exe --offline # Offline simulation mode
```

*(Or open `CMakeLists.txt` directly in Qt Creator with a Qt 6 MinGW kit.)*

### Arduino Uno Firmware

Verified with **`arduino-cli` 1.6.0**, **Arduino AVR Boards 1.8.8** (`arduino:avr:uno`), **[AFMotor R4 Compatible 1.0.0](https://github.com/PhoenixSmaug/AFMotor-Shield-R4-Compatible)**, **[NewPing 1.9.7](https://bitbucket.org/teckel12/arduino-new-ping/wiki/Home)**, **[Servo 1.3.0](https://www.arduino.cc/reference/en/libraries/servo/)** (`arduino-cli lib install "Servo@1.3.0"` if missing), and **EEPROM 2.0** (bundled with AVR core). Open `firmware/RobotTichHop/RobotTichHop.ino` in Arduino IDE with battery power OFF to upload, or verify compilation via CLI:

```powershell
arduino-cli compile --fqbn arduino:avr:uno firmware/RobotTichHop
# If Servo lives under Arduino IDE's Arduino15\libraries folder, pass both paths:
arduino-cli compile --fqbn arduino:avr:uno `
  --libraries "$env:LOCALAPPDATA\Arduino15\libraries" `
  --libraries "$([Environment]::GetFolderPath('MyDocuments'))\Arduino\libraries" `
  firmware/RobotTichHop
```

---

## Validation & Operating Limitations

- **Physical Demonstration & Software Regression:** The physical 4WD robot running `RobotTichHop.ino` was successfully demonstrated and operated reliably in both manual and autonomous modes. Recent Qt desktop safety refinements (`QSettings` fail-closed handling, handshake timeout, `IDLE` lockout, and stale `PIN_READY` rejection) and README screenshots were validated in `--offline` mode and automated mock-transport regression tests rather than re-tested on physical hardware.
- **Operating Limitations:** No rear ultrasonic sensor (`800 ms` reverse requires rear clearance); `sonar.ping_cm() == 0` maps to `200 cm` clear; reverse/pivot durations are open-loop without encoders or IMU; pressing two arrow keys simultaneously stops motion (`'S'`); once USB is unplugged for autonomous runs, stop the robot via the battery power switch.

---

## Project Lead & Contributions

**Trần Đức Long — Project Lead & Primary Developer**
- **Technical Leadership & Architecture:** Defined the dual-mode system architecture, Serial protocol, and safety interlocks.
- **Embedded Firmware (`RobotTichHop.ino`):** Implemented motor control, command-loss watchdog, one-shot EEPROM autonomous launch, and ultrasonic obstacle-avoidance navigation.
- **Qt 6 Desktop Application (`src/`):** Designed and built the four-screen C++17 / Qt Widgets controller, `QSerialPort` state machine, offline simulation mode, and UX redesign.
- **Hardware Integration, Testing & Documentation:** Assembled and calibrated the 4WD robot, verified physical operation, executed software regression testing, and authored technical documentation.

**Acknowledgments:** Originally developed with Group 2 for *Programming Techniques* at Hanoi University of Science and Technology (HUST), with contributions from **Nguyễn Trọng Nhật Minh**, **Đinh Bảo Sơn**, and **Lê Minh Hiển**.

---

## Third-Party Dependencies & Notices

No repository-wide source license has been assigned. Third-party assets and external libraries retain their original licenses: **Be Vietnam Pro** (`fonts/OFL.txt`, SIL OFL 1.1), **Adafruit Motor Shield R4 Compatible** (BSD 3-Clause), **NewPing** (Tim Eckel custom non-fork license, external), **Servo** & **EEPROM** (LGPL-2.1), and **Qt 6** (`Widgets`, `SerialPort`, linked dynamically).
