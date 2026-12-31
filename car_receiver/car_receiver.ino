/*
 * ============================================================================
 * SMART RC CAR RECEIVER (Bluetooth Controlled)
 * File: car_receiver/car_receiver.ino
 * Board: NodeMCU ESP8266 (ESP-12E)
 *
 * CAR HARDWARE:
 * - NodeMCU ESP8266
 * - L298N Motor Driver
 * - 2 DC Motors in FRONT (Left + Right Drive Wheels)
 * - 1 Caster Wheel in BACK (Support)
 * - 7.4V Lithium Battery (2x 18650) -> L298N 12V Input
 * - HC-05 Bluetooth Slave Module
 * - NO Horn / NO Buzzer
 *
 * EXACT PIN MAP:
 * - D2 (GPIO4)  -> Headlight (+) via 220 Ohm resistor, LED to GND
 * - D3 (GPIO0)  -> Backlight (+) via 220 Ohm resistor, LED to GND
 * - D5 (GPIO14) -> L298N IN1 (Left Motor Forward PWM)
 * - D6 (GPIO12) -> L298N IN2 (Left Motor Reverse PWM)
 * - D7 (GPIO13) -> L298N IN3 (Right Motor Forward PWM)
 * - D8 (GPIO15) -> L298N IN4 (Right Motor Reverse PWM)
 * - D0 (GPIO16) -> Status LED Green (+) - Bluetooth Connected Indicator
 * - D1 (GPIO5)  -> Status LED Red (+)   - Bluetooth Disconnected Indicator
 * - A0          -> HC-05 STATE Pin (HIGH = Connected, LOW = Disconnected)
 * - RX          -> HC-05 TX Pin
 * - TX          -> HC-05 RX Pin (via voltage divider 1k + 2k Ohm)
 * - VIN         -> L298N 5V Output
 * - GND         -> Common Ground Bus
 *
 * COMMAND MAP (single-character, case-insensitive):
 * - U -> Forward
 * - D -> Backward
 * - L -> Left
 * - R -> Right
 * - S -> Stop
 * - T -> Forward + Left
 * - F -> Forward (Up) + Right
 * - H -> Backward (Down) + Left
 * - G -> Backward (Down) + Right
 * - 1 -> Headlight ON
 * - 2 -> Headlight OFF
 * - 3 -> Backlight ON
 * - 4 -> Backlight OFF
 *
 * NOTE: Unplug HC-05 RX/TX from NodeMCU RX/TX while uploading this sketch!
 * ============================================================================
 */

// Exact NodeMCU ESP8266 Pin Definitions
#define PIN_LED_GREEN  D0  // GPIO16 - Bluetooth Connected LED
#define PIN_LED_RED    D1  // GPIO5  - Bluetooth Disconnected LED
#define PIN_HEADLIGHT  D2  // GPIO4  - Front Headlight LED
#define PIN_BACKLIGHT  D3  // GPIO0  - Rear Backlight LED

#define PIN_IN1        D5  // GPIO14 - Left Motor Forward (PWM)
#define PIN_IN2        D6  // GPIO12 - Left Motor Reverse (PWM)
#define PIN_IN3        D7  // GPIO13 - Right Motor Forward (PWM)
#define PIN_IN4        D8  // GPIO15 - Right Motor Reverse (PWM)

#define PIN_BT_STATE   A0  // Analog pin reading HC-05 STATE pin

// PWM Speed Constants (0 - 255)
const int SPEED_FULL = 255;
const int SPEED_HALF = 128;
const int SPEED_OFF  = 0;

// Light States
bool headlightOn = false;
bool backlightOn = false;

void setup() {
  // Hardware Serial for HC-05 Bluetooth Module (9600 baud default)
  Serial.begin(9600);

  // Ensure consistent 8-bit PWM range (0-255) across ESP8266 Arduino core versions
  analogWriteRange(255);

  // Configure Status & Light Pins
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_HEADLIGHT, OUTPUT);
  pinMode(PIN_BACKLIGHT, OUTPUT);

  // Configure Motor Driver Pins
  pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_IN3, OUTPUT);
  pinMode(PIN_IN4, OUTPUT);

  // Initialize safe startup states
  stopMotors();
  setHeadlight(false);
  setBacklight(false);

  // Read initial HC-05 STATE on A0
  updateBluetoothStatusLED();
}

void loop() {
  // 1. Continuously monitor HC-05 STATE pin on A0
  updateBluetoothStatusLED();

  // 2. Read incoming Bluetooth commands on Hardware Serial RX
  readBluetoothCommands();
}

/*
 * Reads A0 (HC-05 STATE pin).
 * ESP8266 A0 range is 0-1023 (0V - 3.3V). HIGH (~3.3V) reads > 512.
 * If HIGH -> D0 Green ON, D1 Red OFF
 * If LOW  -> D0 Green OFF, D1 Red ON
 */
void updateBluetoothStatusLED() {
  int stateRaw = analogRead(PIN_BT_STATE);
  bool isConnected = (stateRaw > 512);

  if (isConnected) {
    digitalWrite(PIN_LED_GREEN, HIGH);
    digitalWrite(PIN_LED_RED, LOW);
  } else {
    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED, HIGH);
  }
}

/*
 * Reads single-character Serial commands from HC-05 immediately
 * (works with or without newline terminators).
 */
void readBluetoothCommands() {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();

    // Ignore whitespace and line endings
    if (ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t') {
      continue;
    }

    // Convert lowercase letters to uppercase
    if (ch >= 'a' && ch <= 'z') {
      ch = ch - ('a' - 'A');
    }

    processCommand(ch);
  }
}

void processCommand(char cmd) {
  switch (cmd) {
    // 8-Direction Front-Wheel Differential Drive + Stop
    case 'U':
      moveForward();
      break;
    case 'D':
      moveBackward();
      break;
    case 'L':
      turnLeft();
      break;
    case 'R':
      turnRight();
      break;
    case 'S':
      stopMotors();
      break;
    case 'T':
      moveForwardLeft();
      break;
    case 'F':
      moveForwardRight();
      break;
    case 'H':
      moveBackwardLeft();
      break;
    case 'G':
      moveBackwardRight();
      break;

    // Explicit Lighting Controls
    case '1':
      setHeadlight(true);
      break;
    case '2':
      setHeadlight(false);
      break;
    case '3':
      setBacklight(true);
      break;
    case '4':
      setBacklight(false);
      break;

    default:
      break;
  }
}

// ============================================================================
// MOTOR CONTROL FUNCTIONS - Front-Wheel Drive with Rear Caster
// D5 (IN1): Left Forward  | D6 (IN2): Left Reverse
// D7 (IN3): Right Forward | D8 (IN4): Right Reverse
// ============================================================================

void setMotors(int in1, int in2, int in3, int in4) {
  analogWrite(PIN_IN1, in1);
  analogWrite(PIN_IN2, in2);
  analogWrite(PIN_IN3, in3);
  analogWrite(PIN_IN4, in4);
}

// Forward ('U'): D5 HIGH + D7 HIGH, D6 LOW, D8 LOW
void moveForward() {
  setMotors(SPEED_FULL, SPEED_OFF, SPEED_FULL, SPEED_OFF);
}

// Backward ('D'): D6 HIGH + D8 HIGH, D5 LOW, D7 LOW
void moveBackward() {
  setMotors(SPEED_OFF, SPEED_FULL, SPEED_OFF, SPEED_FULL);
}

// Left Pivot ('L'): D7 HIGH + D5 LOW, D6 LOW, D8 LOW
void turnLeft() {
  setMotors(SPEED_OFF, SPEED_OFF, SPEED_FULL, SPEED_OFF);
}

// Right Pivot ('R'): D5 HIGH + D7 LOW, D6 LOW, D8 LOW
void turnRight() {
  setMotors(SPEED_FULL, SPEED_OFF, SPEED_OFF, SPEED_OFF);
}

// Forward-Left ('T'): D7 Full Speed + D5 Half Speed
void moveForwardLeft() {
  setMotors(SPEED_HALF, SPEED_OFF, SPEED_FULL, SPEED_OFF);
}

// Forward-Right ('F'): D5 Full Speed + D7 Half Speed
void moveForwardRight() {
  setMotors(SPEED_FULL, SPEED_OFF, SPEED_HALF, SPEED_OFF);
}

// Backward-Left ('H'): D8 Full Speed + D6 Half Speed
void moveBackwardLeft() {
  setMotors(SPEED_OFF, SPEED_HALF, SPEED_OFF, SPEED_FULL);
}

// Backward-Right ('G'): D6 Full Speed + D8 Half Speed
void moveBackwardRight() {
  setMotors(SPEED_OFF, SPEED_FULL, SPEED_OFF, SPEED_HALF);
}

// Stop ('S'): D5 LOW, D6 LOW, D7 LOW, D8 LOW
void stopMotors() {
  setMotors(SPEED_OFF, SPEED_OFF, SPEED_OFF, SPEED_OFF);
}

// ============================================================================
// LIGHTING CONTROL (NO HORN / NO BUZZER)
// ============================================================================

void setHeadlight(bool on) {
  headlightOn = on;
  digitalWrite(PIN_HEADLIGHT, headlightOn ? HIGH : LOW);
}

void setBacklight(bool on) {
  backlightOn = on;
  digitalWrite(PIN_BACKLIGHT, backlightOn ? HIGH : LOW);
}
