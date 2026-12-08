#include <AFMotor_R4.h>
#include <NewPing.h>
#include <Servo.h>
#include <EEPROM.h>

// PWM values (0-255), safety threshold (cm), and servo scan angles (deg).
const byte LEFT_PWM = 60;
const byte RIGHT_PWM = 106;
const byte TURN_LEFT_PWM = 95;
const byte TURN_RIGHT_PWM = 95;
const int SAFE_DISTANCE_CM = 30;
const byte SERVO_CENTER_DEG = 90;
const byte SERVO_LEFT_DEG = 170;
const byte SERVO_RIGHT_DEG = 10;

const unsigned long AUTO_STARTUP_DELAY_MS = 5000;
const unsigned long REVERSE_DURATION_MS = 800;
const unsigned long TURN_DURATION_MS = 400;
const unsigned long COMMAND_TIMEOUT_MS = 250;

NewPing sonar(A0, 2, 400);
Servo servo;
AF_DCMotor* motors;
int currentMotorSpeed[4] = {0, 0, 0, 0};
const byte SERVO_PIN = 10;

enum RobotMode { IDLE = 'X', MANUAL = 'M', AUTONOMOUS = 'B' };
RobotMode currentMode = IDLE;
char heldCommand = 'S';
char activeDirection = 'S';
unsigned long lastCommandMs;
unsigned long lastStopMs;
unsigned long motionStartMs;
byte consecutiveTurns = 0;

// One-shot EEPROM token persisted across USB disconnect and power cycling.
const int AUTO_EEPROM_ADDR = 16;
const uint16_t AUTO_LAUNCH_TOKEN = 0xA71C;

void processSerialCommands();
void handleManualDriving();
void runObstacleAvoidance();
void checkSavedAutoMode();

void setup() {
  // Keep L293D shield outputs disabled (D7 /OE HIGH, PWM LOW) before motor init.
  digitalWrite(7, HIGH);
  pinMode(7, OUTPUT);
  const byte pwmPins[] = {11, 3, 6, 5};
  for (byte pin : pwmPins) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }
  static AF_DCMotor motorArray[] = {
    AF_DCMotor(1), AF_DCMotor(2), AF_DCMotor(3), AF_DCMotor(4)
  };
  motors = motorArray;
  Serial.begin(115200);

  checkSavedAutoMode();
}

void loop() {
  processSerialCommands();

  if (currentMode == MANUAL) {
    handleManualDriving();
  } else if (currentMode == AUTONOMOUS) {
    runObstacleAvoidance();
  }
}

void setMotorSpeed(byte motorChannel, int speed) {
  byte index = motorChannel - 1;
  if (currentMotorSpeed[index] == speed) return;

  motors[index].setSpeed(0);
  if (speed > 0) {
    motors[index].run(FORWARD);
    motors[index].setSpeed(speed);
  } else if (speed < 0) {
    motors[index].run(BACKWARD);
    motors[index].setSpeed(-speed);
  } else {
    motors[index].run(RELEASE);
  }
  currentMotorSpeed[index] = speed;
}

void setSideSpeeds(int leftSpeed, int rightSpeed) {
  setMotorSpeed(1, leftSpeed);
  setMotorSpeed(2, leftSpeed);
  setMotorSpeed(3, rightSpeed);
  setMotorSpeed(4, rightSpeed);
}

void stopMotors() {
  setSideSpeeds(0, 0);
}

void setMode(RobotMode newMode) {
  stopMotors();
  if (servo.attached()) servo.detach();

  currentMode = newMode;
  heldCommand = 'S';
  activeDirection = 'S';
  lastStopMs = millis();
  lastCommandMs = lastStopMs;
  consecutiveTurns = 0;
  if (currentMode == IDLE) Serial.println(F("IDLE"));
}

// Read up to 32 queued bytes per tick so STOP ('X') always takes precedence.
void processSerialCommands() {
  bool stopRequested = false;
  bool releaseRequested = false;
  bool manualRequested = false;
  bool saveAutoRequested = false;
  char newDirection = 'S';

  for (byte count = 0; count < 32 && Serial.available(); count++) {
    char cmd = Serial.read();
    switch (cmd) {
      case '?':
        Serial.println(F("ROBOT_DUAL_V3"));
        if (currentMode == AUTONOMOUS) stopRequested = true;
        break;
      case 'X': stopRequested = true; break;
      case 'M': manualRequested = true; break;
      case 'B': saveAutoRequested = true; break;
      case 'S': releaseRequested = true; break;
      case 'U': case 'D': case 'L': case 'R':
        newDirection = cmd;
        break;
    }
  }

  if (stopRequested) {
    setMode(IDLE);
    EEPROM.put(AUTO_EEPROM_ADDR, uint16_t(0));
    return;
  }
  if (manualRequested && currentMode != MANUAL) {
    EEPROM.put(AUTO_EEPROM_ADDR, uint16_t(0));
    setMode(MANUAL);
    return;
  }
  if (saveAutoRequested && currentMode == IDLE) {
    EEPROM.put(AUTO_EEPROM_ADDR, AUTO_LAUNCH_TOKEN);
    Serial.println(F("PIN_READY"));
    return;
  }

  if (currentMode != MANUAL) return;
  if (releaseRequested) {
    heldCommand = 'S';
  } else if (newDirection != 'S') {
    heldCommand = newDirection;
    lastCommandMs = millis();
  } else if (millis() - lastCommandMs >= COMMAND_TIMEOUT_MS) {
    heldCommand = 'S';
  }
}

void handleManualDriving() {
  unsigned long now = millis();
  if (heldCommand != activeDirection) {
    stopMotors();
    if (activeDirection != 'S') lastStopMs = now;
    activeDirection = 'S';

    // Wait 75 ms after stopping before engaging a new direction.
    if (heldCommand == 'S' || now - lastStopMs < 75) return;
    activeDirection = heldCommand;
    motionStartMs = now;
  }

  switch (activeDirection) {
    // Stagger forward startup (M2 -> M1/M4 -> M3) to reduce inrush current.
    case 'U':
      setMotorSpeed(2, LEFT_PWM);
      if (now - motionStartMs >= 50) {
        setMotorSpeed(1, LEFT_PWM);
        setMotorSpeed(4, RIGHT_PWM);
      }
      if (now - motionStartMs >= 100) setMotorSpeed(3, RIGHT_PWM);
      break;
    case 'D': setSideSpeeds(-LEFT_PWM, -RIGHT_PWM); break;
    case 'L': setSideSpeeds(-TURN_LEFT_PWM, TURN_LEFT_PWM); break;
    case 'R': setSideSpeeds(TURN_RIGHT_PWM, -TURN_RIGHT_PWM); break;
  }
}

// Keep polling Serial during autonomous delays so STOP interrupts immediately.
bool waitInAutonomous(unsigned long durationMs) {
  unsigned long startMs = millis();
  while (true) {
    processSerialCommands();
    if (currentMode != AUTONOMOUS) return false;
    if (millis() - startMs >= durationMs) return true;
    delay(1);
  }
}

void checkSavedAutoMode() {
  uint16_t savedToken;
  EEPROM.get(AUTO_EEPROM_ADDR, savedToken);
  if (savedToken != AUTO_LAUNCH_TOKEN) return;

  EEPROM.put(AUTO_EEPROM_ADDR, uint16_t(0));
  setMode(AUTONOMOUS);
  waitInAutonomous(AUTO_STARTUP_DELAY_MS);
}

int measureDistance() {
  int cm = sonar.ping_cm();
  processSerialCommands();
  if (currentMode != AUTONOMOUS) return 0;
  // Treat no-echo (0) as clear path (200 cm).
  if (cm == 0) return 200;
  return cm;
}

int scanDirection(byte angleDeg) {
  servo.write(angleDeg);
  if (!waitInAutonomous(600)) return 0;
  return measureDistance();
}

void turnTowardClearSide(bool turnLeft) {
  byte angleDeg = SERVO_RIGHT_DEG;
  int leftTurnSpeed = TURN_RIGHT_PWM;
  if (turnLeft) {
    angleDeg = SERVO_LEFT_DEG;
    leftTurnSpeed = -TURN_LEFT_PWM;
  }

  // Re-verify the chosen side before starting the pivot turn.
  if (scanDirection(angleDeg) < SAFE_DISTANCE_CM) return;
  setSideSpeeds(leftTurnSpeed, -leftTurnSpeed);

  unsigned long startMs = millis();
  unsigned long elapsedMs = 0;
  while (elapsedMs < TURN_DURATION_MS) {
    unsigned long remainingMs = TURN_DURATION_MS - elapsedMs;
    if (remainingMs <= 100) {
      waitInAutonomous(remainingMs);
      break;
    }
    if (!waitInAutonomous(70) || measureDistance() < SAFE_DISTANCE_CM) break;
    elapsedMs = millis() - startMs;
  }
  stopMotors();
}

void runObstacleAvoidance() {
  if (!servo.attached()) {
    servo.attach(SERVO_PIN);
    servo.write(SERVO_CENTER_DEG);
    if (!waitInAutonomous(300)) return;
  }

  int frontDistance = measureDistance();
  if (currentMode != AUTONOMOUS) return;
  if (frontDistance >= SAFE_DISTANCE_CM) {
    consecutiveTurns = 0;
    setSideSpeeds(LEFT_PWM, RIGHT_PWM);
    waitInAutonomous(70);
    return;
  }

  stopMotors();
  if (consecutiveTurns >= 3) {
    setMode(IDLE);
    return;
  }
  if (!waitInAutonomous(80)) return;
  setSideSpeeds(-LEFT_PWM, -RIGHT_PWM);
  if (!waitInAutonomous(REVERSE_DURATION_MS)) return;
  stopMotors();

  int leftDistance = scanDirection(SERVO_LEFT_DEG);
  if (currentMode != AUTONOMOUS) return;
  int rightDistance = scanDirection(SERVO_RIGHT_DEG);
  if (currentMode != AUTONOMOUS) return;
  if (leftDistance < SAFE_DISTANCE_CM && rightDistance < SAFE_DISTANCE_CM) {
    setMode(IDLE);
    return;
  }

  consecutiveTurns++;
  turnTowardClearSide(leftDistance >= rightDistance);
  if (currentMode == AUTONOMOUS) {
    servo.write(SERVO_CENTER_DEG);
    waitInAutonomous(300);
  }
}
