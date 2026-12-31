/*
   ============================================================================
   2-IN-1 JOYSTICK HUB (Standalone — NO Bluetooth, NO RC Car Mode)
   File: joystick_controller/joystick_controller.ino
   Board: Arduino UNO

   MODES (Hold Master Button D9 for 2 seconds to switch):
   1. DISTANCE MODE  - Fixed HC-SR04 Ultrasonic Distance Reading (D3 / D4)
   2. DINO GAME MODE - 16x2 LCD Dino Runner (Bell Switch D2 or Joystick UP)

   EXACT ARDUINO UNO PIN MAP:
   - A0  -> Joystick VRx (reserved / optional)
   - A1  -> Joystick VRy (UP = Jump in Dino Mode)
   - A4  -> LCD AIP31068 SDA (I2C Data)
   - A5  -> LCD AIP31068 SCL (I2C Clock)
   - D2  -> Bell Push Switch (Active LOW, INPUT_PULLUP, leg to GND = Dino Jump)
   - D3  -> Ultrasonic HC-SR04 Trig
   - D4  -> Ultrasonic HC-SR04 Echo
   - D6  -> 3 Ohm Mini Speaker (+) via 330 Ohm Resistor -> GND
   - D9  -> Master Button (Long Press 2 Sec = Mode Change, INPUT_PULLUP)

   REMOVED:
   - HC-05 Bluetooth module (D10 / D11 no longer needed)
   - RC Car mode and Light Buttons (D7 / D8 no longer needed)
   ============================================================================
*/

#include <Wire.h>

// ============================================================================
// PIN DEFINITIONS
// ============================================================================
#define PIN_JOY_Y        A1   // Joystick Y-axis (UP = Dino Jump)
#define PIN_BELL_SW      2    // Doorbell Push Switch (Dino Jump / Restart)
#define PIN_TRIG         3    // HC-SR04 Trig
#define PIN_ECHO         4    // HC-SR04 Echo
#define PIN_SPEAKER      6    // 3 Ohm Speaker via 330 Ohm Resistor (NO transistor)
#define PIN_BTN_MASTER   9    // Master Button (2s Long Press = Mode Change)

// ============================================================================
// CALIBRATION THRESHOLDS (JOYSTICK Y)
// ============================================================================
// If pushing UP reads > 650 on your module, keep true; if < 350, set false
#define JOY_UP_HIGH_VALUE    false

const int JOY_HIGH_THRESH = 650;
const int JOY_LOW_THRESH  = 350;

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

enum SystemMode {
  MODE_DISTANCE = 0,
  MODE_DINO = 1
};

SystemMode currentMode = MODE_DISTANCE;

// Master Button Long-Press Tracking (2000ms)
bool masterBtnPressed = false;
unsigned long masterBtnDownMs = 0;
bool masterSwitchTriggered = false;
const unsigned long LONG_PRESS_MS = 2000;

// Debounce Tracking
unsigned long lastBellDebounceMs = 0;

// Distance Mode State (Fixed HC-SR04)
int lastDistanceCm = 0;
unsigned long lastDistanceReadMs = 0;
unsigned long lastDistanceLcdMs = 0;

// Dino Game Mode State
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

// Startup Melody (C-E-G-C)
void playStartupMelody() {
  tone(PIN_SPEAKER, 523, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 784, 150); delay(170);
  tone(PIN_SPEAKER, 1046, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Mode Change Melody (2 short beeps)
void playModeChangeMelody() {
  tone(PIN_SPEAKER, 1000, 100); delay(140);
  tone(PIN_SPEAKER, 1000, 100); delay(140);
  noTone(PIN_SPEAKER);
}

// Dino Game Start Ascending Melody
void playDinoStartMelody() {
  tone(PIN_SPEAKER, 523, 150); delay(170);
  tone(PIN_SPEAKER, 659, 150); delay(170);
  tone(PIN_SPEAKER, 784, 300); delay(320);
  noTone(PIN_SPEAKER);
}

// Dino Game Over Descending Sad Melody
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
  // Input Pins with internal pull-ups (Active LOW buttons to GND)
  pinMode(PIN_BELL_SW, INPUT_PULLUP);
  pinMode(PIN_BTN_MASTER, INPUT_PULLUP);

  // Ultrasonic & Speaker Pins
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_SPEAKER, OUTPUT);

  // Initialize AIP31068 16x2 I2C LCD
  lcd.begin();
  lcd.createChar(0, CHAR_DINO);
  lcd.createChar(1, CHAR_CACTUS);

  lcd.printRow(0, "JOYSTICK HUB");
  lcd.printRow(1, "Distance & Dino");

  playStartupMelody();

  lcd.clear();
  showCurrentModeSplash();
}

// ============================================================================
// MAIN LOOP
// ============================================================================
void loop() {
  // 1. Check Master Button (D9) for 2-second Long Press mode cycle
  checkMasterButton();

  // 2. Run active mode handler
  switch (currentMode) {
    case MODE_DISTANCE:
      runDistanceMode();
      break;
    case MODE_DINO:
      runDinoGameMode();
      break;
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
  currentMode = (SystemMode)((currentMode + 1) % 2);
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
  if (currentMode == MODE_DISTANCE) {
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
// MODE 1: DISTANCE MODE (FIXED HC-SR04 ULTRASONIC DISTANCE READING)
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
// MODE 2: DINO GAME MODE (LCD + BELL SWITCH OR JOYSTICK UP JUMP)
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
    if (jumpInput && (now - lastBellDebounceMs > 300)) {
      lastBellDebounceMs = now;
      initDinoGame();
    }
    return;
  }

  // Trigger Jump (Boing sound)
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

    // Score +10 when Dino successfully jumps over Cactus (Ting sound)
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
