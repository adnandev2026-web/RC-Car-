/*
   ============================================================================
   TRI-CONTROL HUB - 3-in-1 Smart RC Car
   File: code/joystick_controller.ino
   Board: Arduino UNO

   FULL JOYSTICK CONTROL CONCEPT:
   - Analog Joystick X (A0) = STEERING (Left / Straight / Right)
   - Analog Joystick Y (A1) = ACCELERATOR (Forward / Stop / Backward)
   - Fixed HC-SR04 (D3/D4)  = DISTANCE MODE (Ultrasonic Distance Reading)
   - Bell Push Switch (D2)  = Horn (RC Mode) + Jump (Dino Mode)
   - 3 Ohm Mini Speaker (D6 via 330 Ohm Resistor) = ALL SOUNDS (No transistor!)

   EXACT ARDUINO UNO PIN MAP:
   - A0  -> Joystick VRx (Steering: Left / Right)
   - A1  -> Joystick VRy (Accelerator: Forward / Backward)
   - A4  -> LCD AIP31068 SDA (I2C Data)
   - A5  -> LCD AIP31068 SCL (I2C Clock)
   - D2  -> Bell Push Switch (Active LOW, INPUT_PULLUP, leg to GND)
   - D3  -> Ultrasonic HC-SR04 Trig
   - D4  -> Ultrasonic HC-SR04 Echo
   - D6  -> 3 Ohm Mini Speaker (+) via 330 Ohm Resistor -> GND
   - D7  -> Button1 (Headlight Toggle, Active LOW, INPUT_PULLUP)
   - D8  -> Button2 (Backlight Toggle, Active LOW, INPUT_PULLUP)
   - D9  -> Master Button (Long Press 2 Sec = Mode Change, INPUT_PULLUP)
   - D10 -> HC-05 TX (Arduino SoftwareSerial RX)
   - D11 -> HC-05 RX (Arduino SoftwareSerial TX)
   ============================================================================
*/

#include <Wire.h>
#include <SoftwareSerial.h>

// ============================================================================
// PIN DEFINITIONS
// ============================================================================
#define PIN_JOY_X        A0   // Steering (Left / Right)
#define PIN_JOY_Y        A1   // Accelerator (Forward / Backward)
#define PIN_BELL_SW      2    // Doorbell Push Switch (Horn + Dino Jump)
#define PIN_TRIG         3    // HC-SR04 Trig
#define PIN_ECHO         4    // HC-SR04 Echo
#define PIN_SPEAKER      6    // 3 Ohm Speaker via 330 Ohm Resistor (NO transistor)
#define PIN_BTN_HEAD     7    // Button 1 - Headlight Toggle
#define PIN_BTN_BACK     8    // Button 2 - Backlight Toggle
#define PIN_BTN_MASTER   9    // Master Button (2s Long Press = Mode Change)
#define PIN_BT_RX        10   // Connects to HC-05 TX
#define PIN_BT_TX        11   // Connects to HC-05 RX

// ============================================================================
// CALIBRATION THRESHOLDS (JOYSTICK X & Y)
// ============================================================================
// If pushing RIGHT reads > 650 on your module, keep true; if < 350, set false
#define JOY_RIGHT_HIGH_VALUE true

// If pushing UP reads > 650 on your module, keep true; if < 350, set false
#define JOY_UP_HIGH_VALUE    false


const int JOY_HIGH_THRESH = 650;  // Upper threshold (Right / Forward)
const int JOY_LOW_THRESH  = 350;  // Lower threshold (Left / Backward)

// ============================================================================
// BUILT-IN LIGHTWEIGHT I2C LCD DRIVER FOR AIP31068 (0x3E)
// (Zero external LCD library required! Uses built-in Wire.h)
// ============================================================================
class AIP31068_LCD {
  private:
    uint8_t _addr;

    void sendByte(uint8_t control, uint8_t value) {
      Wire.beginTransmission(_addr);
      Wire.write(control);
      Wire.write(value);
      Wire.endTransmission();
    }

  public:
    AIP31068_LCD(uint8_t addr = 0x3E) : _addr(addr) {}

    void begin() {
      Wire.begin();
      delay(50);
      // AIP31068 datasheet 2-line init: send 0x38 (8-bit, 2-line, 5x8) 3 times
      command(0x38);
      delay(5);
      command(0x38);
      delayMicroseconds(150);
      command(0x38);
      delayMicroseconds(150);
      command(0x0C); // Display ON, Cursor OFF, Blink OFF
      delayMicroseconds(150);
      clear();
      command(0x06); // Entry mode: increment cursor
      delayMicroseconds(150);
    }

    void command(uint8_t cmd) {
      sendByte(0x80, cmd);
    }

    void writeChar(uint8_t data) {
      sendByte(0x40, data);
    }

    void clear() {
      command(0x01);
      delay(2);
    }

    void setCursor(uint8_t col, uint8_t row) {
      uint8_t addr = (row == 0) ? (0x80 + col) : (0xC0 + col);
      command(addr);
    }

    void createChar(uint8_t location, const uint8_t charmap[]) {
      location &= 0x7;
      command(0x40 | (location << 3));
      for (int i = 0; i < 8; i++) {
        writeChar(charmap[i]);
      }
      setCursor(0, 0);
    }

    void print(const char* str) {
      while (*str) {
        writeChar((uint8_t)(*str++));
      }
    }

    void print(String s) {
      print(s.c_str());
    }

    void print(int val) {
      char buf[12];
      itoa(val, buf, 10);
      print(buf);
    }

    // Print exactly 16 characters on a row to avoid flicker from clear()
    void printRow(uint8_t row, String text) {
      setCursor(0, row);
      int len = text.length();
      for (int i = 0; i < 16; i++) {
        if (i < len) {
          writeChar((uint8_t)text[i]);
        } else {
          writeChar(' ');
        }
      }
    }
};

// ============================================================================
// SYSTEM OBJECTS & STATE
// ============================================================================
AIP31068_LCD lcd(0x3E);
SoftwareSerial btSerial(PIN_BT_RX, PIN_BT_TX); // RX=D10, TX=D11

enum SystemMode {
  MODE_RC_CAR = 0,
  MODE_DISTANCE = 1,
  MODE_DINO = 2
};

SystemMode currentMode = MODE_RC_CAR;

// Master Button Long-Press Tracking (2000ms)
bool masterBtnPressed = false;
unsigned long masterBtnDownMs = 0;
bool masterSwitchTriggered = false;
const unsigned long LONG_PRESS_MS = 2000;

// Debounced Button States (RC Mode)
bool lastBellState = HIGH;
bool lastHeadState = HIGH;
bool lastBackState = HIGH;
unsigned long lastBellDebounceMs = 0;
unsigned long lastHeadDebounceMs = 0;
unsigned long lastBackDebounceMs = 0;
const unsigned long DEBOUNCE_MS = 60;

// RC Car Command Tracking
String lastSentCmd = "";
unsigned long lastCmdSendMs = 0;
unsigned long lastRcLcdMs = 0;

// Bluetooth Connection Alert Tracking (Function 5)
bool btConnected = false;
bool everReceivedBtData = false;
unsigned long lastBtRxMs = 0;
const unsigned long BT_DISCONNECT_TIMEOUT_MS = 3000;

// Distance Mode State (Fixed HC-SR04)
int lastDistanceCm = 0;
unsigned long lastDistanceReadMs = 0;
unsigned long lastDistanceLcdMs = 0;

// Dino Game Mode State (Function 3)
bool dinoGameOver = false;
bool dinoJumping = false;
unsigned long dinoJumpStartMs = 0;
const unsigned long DINO_JUMP_DURATION_MS = 600;
int cactusPos = 15;
int dinoScore = 0;
unsigned long lastDinoTickMs = 0;
unsigned long dinoTickSpeedMs = 220;
bool cactusClearedScored = false;

// Custom LCD Icons for Dino Game
const uint8_t CHAR_DINO[8] = {
  0b00111,
  0b00101,
  0b00111,
  0b10110,
  0b11111,
  0b01110,
  0b01010,
  0b11011
};

const uint8_t CHAR_CACTUS[8] = {
  0b00100,
  0b10100,
  0b10101,
  0b11101,
  0b00111,
  0b00100,
  0b00100,
  0b00100
};

// ============================================================================
// SPEAKER MELODY FUNCTIONS (PIN D6 via 330 OHM RESISTOR - NO TRANSISTOR)
// ============================================================================

// Function 5: Startup Melody (C-E-G-C)
void playStartupMelody() {
  tone(PIN_SPEAKER, 523, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 784, 150); delay(170);
  tone(PIN_SPEAKER, 1046, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Function 5: Bluetooth Connect Happy Melody
void playBtConnectMelody() {
  tone(PIN_SPEAKER, 523, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 784, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Function 5: Bluetooth Disconnect Sad Melody
void playBtDisconnectMelody() {
  tone(PIN_SPEAKER, 784, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 523, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Function 5: Mode Change Melody (2 short beeps)
void playModeChangeMelody() {
  tone(PIN_SPEAKER, 1000, 100); delay(140);
  tone(PIN_SPEAKER, 1000, 100); delay(140);
  noTone(PIN_SPEAKER);
}

// Function 3: Dino Game Start Ascending Melody
void playDinoStartMelody() {
  tone(PIN_SPEAKER, 523, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 784, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Function 3: Dino Game Over Descending Sad Melody
void playDinoGameOverMelody() {
  tone(PIN_SPEAKER, 400, 200); delay(220);
  tone(PIN_SPEAKER, 300, 200); delay(220);
  tone(PIN_SPEAKER, 200, 200); delay(220);
  tone(PIN_SPEAKER, 100, 400); delay(420);
  noTone(PIN_SPEAKER);
}

// ============================================================================
// SETUP
// ============================================================================
void setup() {
  Serial.begin(9600);
  btSerial.begin(9600);

  // Input Pins with internal pull-ups (Active LOW buttons to GND)
  pinMode(PIN_BELL_SW, INPUT_PULLUP);
  pinMode(PIN_BTN_HEAD, INPUT_PULLUP);
  pinMode(PIN_BTN_BACK, INPUT_PULLUP);
  pinMode(PIN_BTN_MASTER, INPUT_PULLUP);

  // Ultrasonic & Speaker Pins
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_SPEAKER, OUTPUT);

  // Initialize AIP31068 16x2 I2C LCD
  lcd.begin();
  lcd.createChar(0, CHAR_DINO);
  lcd.createChar(1, CHAR_CACTUS);

  lcd.printRow(0, "TRI-CONTROL HUB");
  lcd.printRow(1, "3-in-1 Smart Car");

  // Function 5: Startup Melody
  playStartupMelody();

  lcd.clear();
  showCurrentModeSplash();
}

// ============================================================================
// MAIN LOOP
// ============================================================================
void loop() {
  // 1. Function 5: Monitor Bluetooth incoming 'C' and 3-second disconnect watchdog
  monitorBluetoothConnection();
  // 2. Check Master Button (D9) for 2-second Long Press mode cycle
  checkMasterButton();
  // 3. Run active mode handler
  switch (currentMode) {
    case MODE_RC_CAR:
      runRcCarMode();
      break;
    case MODE_DISTANCE:
      runDistanceMode();
      break;
    case MODE_DINO:
      runDinoGameMode();
      break;
  }
}
// ============================================================================
// FUNCTION 5: BLUETOOTH CONNECT / DISCONNECT ALERT
// ============================================================================
void sendBtCmd(const String& cmd) {
  btSerial.println(cmd);
  Serial.println(cmd); // Mirror to USB Serial for optional laptop bridge
}

void monitorBluetoothConnection() {
  while (btSerial.available() > 0 || Serial.available() > 0) {
    char c = (btSerial.available() > 0) ? (char)btSerial.read() : (char)Serial.read();
    if (c == 'C') {
      lastBtRxMs = millis();
      everReceivedBtData = true;
      if (!btConnected) {
        btConnected = true;
        playBtConnectMelody();
      }
    }
  }
  // If no data received for 3 seconds while connected, play Disconnect Sad Melody
  if (btConnected && everReceivedBtData && (millis() - lastBtRxMs >= BT_DISCONNECT_TIMEOUT_MS)) {
    btConnected = false;
    playBtDisconnectMelody();
  }
}
// ============================================================================
// MASTER BUTTON (D9): LONG PRESS 2 SECONDS TO CHANGE MODE
// ============================================================================
void checkMasterButton() {
  bool reading = digitalRead(PIN_BTN_MASTER);
  if (reading == LOW) {
    if (!masterBtnPressed) {
      masterBtnPressed = true;
      masterBtnDownMs = millis();
      masterSwitchTriggered = false;
    } else if (!masterSwitchTriggered && (millis() - masterBtnDownMs >= LONG_PRESS_MS)) {
      masterSwitchTriggered = true;
      cycleNextMode();
    }
  } else {
    masterBtnPressed = false;
    masterSwitchTriggered = false;
  }
}
void cycleNextMode() {
  // Always stop motors safely when leaving RC mode
  if (currentMode == MODE_RC_CAR) {
    sendBtCmd("S");
    lastSentCmd = "S";
  }
  currentMode = (SystemMode)((currentMode + 1) % 3);
  playModeChangeMelody();
  lcd.clear();
  showCurrentModeSplash();
  if (currentMode == MODE_DISTANCE) {
    lastDistanceReadMs = 0;
    lastDistanceLcdMs = 0;
  } else if (currentMode == MODE_DINO) {
    initDinoGame();
  }
}
void showCurrentModeSplash() {
  if (currentMode == MODE_RC_CAR) {
    lcd.printRow(0, "MODE: RC CAR");
    lcd.printRow(1, "JOYSTICK CONTROL");
    delay(600);
  } else if (currentMode == MODE_DISTANCE) {
    lcd.printRow(0, "MODE: DISTANCE");
    lcd.printRow(1, "ULTRASONIC READ");
    delay(600);
  } else {
    lcd.printRow(0, "MODE: DINO GAME");
    lcd.printRow(1, "BELL SW = JUMP");
    delay(600);
  }
}
// ============================================================================
// MODE 1: RC CAR MODE (JOYSTICK X STEERING + JOYSTICK Y ACCELERATOR)
// ============================================================================
void runRcCarMode() {
  unsigned long now = millis();
  // Read Joystick X (A0) for Steering
  int joyX = analogRead(PIN_JOY_X);
  String steerLabel;
  if (JOY_RIGHT_HIGH_VALUE) {
    if (joyX <= JOY_LOW_THRESH) steerLabel = "LEFT";
    else if (joyX >= JOY_HIGH_THRESH) steerLabel = "RIGHT";
    else steerLabel = "STR";
  } else {
    if (joyX >= JOY_HIGH_THRESH) steerLabel = "LEFT";
    else if (joyX <= JOY_LOW_THRESH) steerLabel = "RIGHT";
    else steerLabel = "STR";
  }
  // Read Joystick Y (A1) for Accelerator
  int joyY = analogRead(PIN_JOY_Y);
  String accelLabel;
  if (JOY_UP_HIGH_VALUE) {
    if (joyY >= JOY_HIGH_THRESH) accelLabel = "FWD";
    else if (joyY <= JOY_LOW_THRESH) accelLabel = "BACK";
    else accelLabel = "STOP";
  } else {
    if (joyY <= JOY_LOW_THRESH) accelLabel = "FWD";
    else if (joyY >= JOY_HIGH_THRESH) accelLabel = "BACK";
    else accelLabel = "STOP";
  }
  // Combined Steering + Accelerator Command Logic (Exact same commands)
  String cmd = "S";
  if (accelLabel == "FWD") {
    if (steerLabel == "LEFT") cmd = "FL";
    else if (steerLabel == "RIGHT") cmd = "FR";
    else cmd = "F";
  } else if (accelLabel == "BACK") {
    if (steerLabel == "LEFT") cmd = "BL";
    else if (steerLabel == "RIGHT") cmd = "BR";
    else cmd = "B";
  } else {
    // Accelerator in Middle (Neutral)
    if (steerLabel == "LEFT") cmd = "L";
    else if (steerLabel == "RIGHT") cmd = "R";
    else cmd = "S";
  }
  // Transmit command when changed or periodic refresh every 150ms
  if (cmd != lastSentCmd || (now - lastCmdSendMs >= 150)) {
    sendBtCmd(cmd);
    lastSentCmd = cmd;
    lastCmdSendMs = now;
  }
  // Button 1 (D7): Headlight Toggle ('H')
  bool headReading = digitalRead(PIN_BTN_HEAD);
  if (headReading == LOW && lastHeadState == HIGH && (now - lastHeadDebounceMs > DEBOUNCE_MS)) {
    sendBtCmd("H");
    lastHeadDebounceMs = now;
  }
  lastHeadState = headReading;
  // Button 2 (D8): Backlight Toggle ('T')
  bool backReading = digitalRead(PIN_BTN_BACK);
  if (backReading == LOW && lastBackState == HIGH && (now - lastBackDebounceMs > DEBOUNCE_MS)) {
    sendBtCmd("T");
    lastBackDebounceMs = now;
  }
  lastBackState = backReading;
  // Bell Push Switch (D2): Horn ('O' + tone(D6, 800, 200))
  bool bellReading = digitalRead(PIN_BELL_SW);
  if (bellReading == LOW && lastBellState == HIGH && (now - lastBellDebounceMs > DEBOUNCE_MS)) {
    sendBtCmd("O");
    tone(PIN_SPEAKER, 800, 200);
    lastBellDebounceMs = now;
  }
  lastBellState = bellReading;
  // Update LCD every 150ms without flicker
  if (now - lastRcLcdMs >= 150) {
    lastRcLcdMs = now;
    String row1 = "MODE: RC CAR";
    if (btConnected) row1 += " BT";
    String row2 = steerLabel + " " + accelLabel + " [" + cmd + "]";
    lcd.printRow(0, row1);
    lcd.printRow(1, row2);
  }
}
// ============================================================================
// MODE 2: DISTANCE MODE (FIXED HC-SR04 ULTRASONIC DISTANCE READING)
// ============================================================================
int measureDistanceCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  // 25ms timeout (~400cm max) so buttons stay responsive
  long duration = pulseIn(PIN_ECHO, HIGH, 25000);
  if (duration == 0) {
    return -1; // Out of range
  }
  return (int)(duration * 0.034 / 2.0);
}
void runDistanceMode() {
  unsigned long now = millis();
  // Read HC-SR04 every 100ms
  if (now - lastDistanceReadMs >= 100) {
    lastDistanceReadMs = now;
    lastDistanceCm = measureDistanceCm();
  }
  // Update LCD every 150ms
  if (now - lastDistanceLcdMs >= 150) {
    lastDistanceLcdMs = now;
    lcd.printRow(0, "MODE: DISTANCE");
    if (lastDistanceCm < 0) {
      lcd.printRow(1, "OUT OF RANGE");
    } else {
      lcd.printRow(1, "DIST: " + String(lastDistanceCm) + " cm");
    }
  }
}
// ============================================================================
// MODE 3: DINO GAME MODE (LCD + BELL SWITCH JUMP + FUNCTION 3 SOUNDS)
// ============================================================================
void initDinoGame() {
  dinoGameOver = false;
  dinoJumping = false;
  cactusPos = 15;
  dinoScore = 0;
  dinoTickSpeedMs = 220;
  cactusClearedScored = false;
  lastDinoTickMs = millis();
  lcd.clear();
  playDinoStartMelody();
}
bool isJoystickUpPressed() {
  int joyY = analogRead(PIN_JOY_Y);
  if (JOY_UP_HIGH_VALUE) return (joyY >= JOY_HIGH_THRESH);
  return (joyY <= JOY_LOW_THRESH);
}
void runDinoGameMode() {
  unsigned long now = millis();
  // Check Bell Switch (D2) OR Joystick UP (A1)
  bool bellPressed = (digitalRead(PIN_BELL_SW) == LOW);
  bool joyUp = isJoystickUpPressed();
  bool jumpInput = bellPressed || joyUp;
  // Handle Game Over state -> Press Bell Switch or Joystick UP to restart
  if (dinoGameOver) {
    if (bellPressed && (now - lastBellDebounceMs > 300)) {
      lastBellDebounceMs = now;
      initDinoGame();
    }
    return;
  }
  // Trigger Jump (Function 3: Boing sound)
  if (jumpInput && !dinoJumping) {
    dinoJumping = true;
    dinoJumpStartMs = now;
    tone(PIN_SPEAKER, 600, 150);
  }
  // End Jump after air-time duration
  if (dinoJumping && (now - dinoJumpStartMs >= DINO_JUMP_DURATION_MS)) {
    dinoJumping = false;
  }
  // Game Tick (non-blocking)
  if (now - lastDinoTickMs >= dinoTickSpeedMs) {
    lastDinoTickMs = now;
    // Move Cactus left
    cactusPos--;
    if (cactusPos < 0) {
      cactusPos = 15;
      cactusClearedScored = false;
      // Slightly increase speed as score grows
      if (dinoTickSpeedMs > 110) {
        dinoTickSpeedMs -= 5;
      }
    }
    // Score +10 when Dino successfully jumps over Cactus (Function 3: Ting sound)
    if (cactusPos == 1 && dinoJumping && !cactusClearedScored) {
      dinoScore += 10;
      cactusClearedScored = true;
      tone(PIN_SPEAKER, 1200, 50);
    }
    // Collision Check at column 2 (Dino column) on ground (not jumping)
    if (cactusPos == 2 && !dinoJumping) {
      dinoGameOver = true;
      lcd.printRow(0, "GAME OVER!");
      lcd.printRow(1, "SCORE: " + String(dinoScore));
      playDinoGameOverMelody();
      return;
    }
    // Render Dino & Cactus Frame on 16x2 LCD
    drawDinoFrame();
  }
}
void drawDinoFrame() {
  // Row 0: Jumping Dino (at col 2) + Score on right
  lcd.printRow(0, "        SC:" + String(dinoScore));
  if (dinoJumping) {
    lcd.setCursor(2, 0);
    lcd.writeChar(0); // Custom Dino character on top row
  }
  // Row 1: Ground line with Dino (if not jumping) + Cactus
  lcd.setCursor(0, 1);
  for (int col = 0; col < 16; col++) {
    if (col == 2 && !dinoJumping) {
      lcd.writeChar(0); // Dino
    } else if (col == cactusPos) {
      lcd.writeChar(1); // Cactus
    } else {
      lcd.writeChar('_'); // Ground
    }
  }
}
