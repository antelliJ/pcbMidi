#include <Arduino.h>
#include "USB.h"
#include "USBMIDI.h"


// #include <FastLED.h>
// #define NUM_LEDS 3
// CRGB leds[NUM_LEDS];

#include <Adafruit_NeoPixel.h>

// Native USB-MIDI device for the Waveshare ESP32-S3-Zero.
USBMIDI MIDI("Music Device");

// SK6812MINI-E status LEDs: RGB, 800 kHz, daisy-chained on GPIO5.
constexpr uint8_t LED_DATA_PIN = 5;
constexpr uint8_t LED_COUNT = 3;
constexpr uint8_t LED_BRIGHTNESS = 28;  // Keep current draw modest.
Adafruit_NeoPixel statusLeds(LED_COUNT, LED_DATA_PIN, NEO_GRB + NEO_KHZ800);

// LED 0 = any 74HC165 button held; LED 1 = any touch pad held;
// LED 2 = brief activity flash from encoder or potentiometer movement.
uint32_t lastControlActivityMs = 0;
uint32_t lastLedRefreshMs = 0;
constexpr uint32_t LED_ACTIVITY_HOLD_MS = 120;
constexpr uint32_t LED_REFRESH_INTERVAL_MS = 10;

// -----------------------------------------------------------------------------
// MIDI ACTIONS
// Change the entries in shiftButtons[] and touchInputs[] to remap buttons.
// MIDI channels are 1-16; note/CC/program numbers and values are 0-127.
// -----------------------------------------------------------------------------
enum ActionType : uint8_t {
  ACTION_NOTE,             // Note On while held; Note Off when released
  ACTION_CC_MOMENTARY,     // CC value while held; zero on release
  ACTION_PROGRAM_CHANGE,    // Program Change when pressed; nothing on release
  ACTION_CC_TOGGLE
};

struct MidiAction {
  ActionType type;
  uint8_t number;   // Note number, CC number, or program number
  uint8_t value;    // Note velocity or pressed CC value
  uint8_t channel;  // 1-16
};

void actionPressed(const MidiAction &action) {
  switch (action.type) {
    case ACTION_NOTE:
      MIDI.noteOn(action.number, action.value, action.channel);
      break;

    case ACTION_CC_MOMENTARY:
      MIDI.controlChange(action.number, action.value, action.channel);
      break;

    case ACTION_PROGRAM_CHANGE:
      MIDI.programChange(action.number, action.channel);
      break;
    case ACTION_CC_TOGGLE:
      // handle in switch scanner
      break;
  }
}

void actionReleased(const MidiAction &action) {
  switch (action.type) {
    case ACTION_NOTE:
      MIDI.noteOff(action.number, 0, action.channel);
      break;

    case ACTION_CC_MOMENTARY:
      MIDI.controlChange(action.number, 0, action.channel);
      break;

    case ACTION_PROGRAM_CHANGE:
      // Program Change is an instantaneous event, so there is no release.
      break;
  }
}


// XXXX NOT USING THIS ANYMORE
// -----------------------------------------------------------------------------
// PIN MAP FROM THE PROVIDED SCHEMATIC + 74HC165 EXPANSION MODULE
//
// The three pins previously used by SW1/SW2/SW3 now connect to the 74HC165:
//   ESP32 GPIO44 (RX) <- 74HC165 /PL (also called SH/LD or LOAD)
//   ESP32 GPIO43 (TX) -> 74HC165 CP / CLK
//   ESP32 GPIO6        <- 74HC165 QH / Q7 (serial data output)
//
// This replaces the three individual switches with the eight buttons on the
// separate shift-register module. GPIO3 is left unused for a future pot.
// -----------------------------------------------------------------------------
constexpr uint8_t SHIFT_LATCH_PIN = 14;  // RX; 74HC165 /PL, active LOW
constexpr uint8_t SHIFT_CLOCK_PIN = 15;  // TX; 74HC165 CP / CLK
constexpr uint8_t SHIFT_DATA_PIN  = 6;   // QH / Q7 serial output
constexpr bool SHIFT_BUTTONS_ACTIVE_LOW = false;  // Buttons pull A-H to 3.3V
constexpr uint8_t SHIFT_BUTTON_COUNT = 8;
constexpr uint32_t SHIFT_SCAN_INTERVAL_MS = 2;
constexpr uint32_t SHIFT_BUTTON_DEBOUNCE_MS = 25;

// The 74HC165 presents H first, then G, F, E, D, C, B, A.
// Array entry 0 therefore maps to input H; entry 7 maps to input A.
// Edit these actions to change the MIDI message for each physical button.
struct ShiftButton {
  MidiAction action;
  bool rawPressed = false;
  bool stablePressed = false;
  uint32_t lastRawChange = 0;
};

ShiftButton shiftButtons[SHIFT_BUTTON_COUNT] = {
  {{ACTION_NOTE, 48, 100, 1}},  // H: C3
  {{ACTION_NOTE, 49, 100, 1}},  // G: C#3
  {{ACTION_NOTE, 50, 100, 1}},  // F: D3
  {{ACTION_NOTE, 51, 100, 1}},  // E: D#3
  {{ACTION_NOTE, 52, 100, 1}},  // D: E3
  {{ACTION_NOTE, 53, 100, 1}},  // C: F3
  {{ACTION_NOTE, 54, 100, 1}},  // B: F#3
  {{ACTION_NOTE, 55, 100, 1}}   // A: G3
};

uint32_t lastShiftScan = 0;


constexpr uint8_t SWITCH_COUNT = 4;
struct SwitchButton {
    uint8_t pin;
    MidiAction action;
};

SwitchButton switchButtons[SWITCH_COUNT] = {
    {4,  {ACTION_CC_MOMENTARY, 80, 127, 1}},
    {6,  {ACTION_CC_TOGGLE,   81, 127, 1}},
    {43, {ACTION_NOTE,        60, 100, 1}},
    {44, {ACTION_PROGRAM_CHANGE, 5, 0, 1}}
};

bool switchStates[SWITCH_COUNT] = {};
bool switchToggleStates[SWITCH_COUNT] = {};
bool switchRawStates[SWITCH_COUNT] = {};

uint32_t switchDebounceTimes[SWITCH_COUNT] = {};
constexpr uint32_t SWITCH_DEBOUNCE_MS = 25;

// Rotary encoder: A and B are grounded by the encoder contacts.
constexpr uint8_t ENCODER_A_PIN = 1;
constexpr uint8_t ENCODER_B_PIN = 2;
constexpr uint8_t ENCODER_CC = 20;
constexpr uint8_t ENCODER_CHANNEL = 1;
constexpr int8_t ENCODER_DIRECTION = 1;       // Change to -1 to reverse direction
constexpr int8_t ENCODER_EDGES_PER_STEP = 4;  // Set to 2 if your encoder has 2 edges/detent

uint8_t encoderPreviousState = 0;
int8_t encoderAccumulator = 0;
int16_t encoderValue = 64;                    // Initial absolute CC value (0-127)

// Potentiometers: RV2 is fitted on GPIO4. GPIO3 (RV1) is not fitted and is
// intentionally not initialized/read, so it can be used for RV1 later.
struct PotInput {
  uint8_t pin;
  uint8_t cc;
  uint8_t channel;
  float filtered = 0.0f;
  int16_t lastSent = -1;
  bool initialized = false;
};

PotInput potInputs[] = {
  {3, 22, 1}   // RV1 / SLIDE1 -> CC 22; GPIO4 remains available for RV2 later
};

constexpr uint32_t POT_UPDATE_INTERVAL_MS = 10;
constexpr int POT_SEND_DELTA = 2;  // Ignore tiny ADC fluctuations
uint32_t lastPotUpdate = 0;

// Capacitive touch electrodes on connector J1.
// J1 TOUCH1..TOUCH7 map to GPIO13, GPIO12, ... GPIO7 respectively.
struct TouchButton {
  uint8_t pin;
  MidiAction action;
  uint32_t baseline = 0;
  bool rawTouched = false;
  bool stablePressed = false;
  uint32_t lastRawChange = 0;
};

TouchButton touchInputs[] = {
  {13, {ACTION_NOTE, 65, 100, 1}},  // J1 TOUCH1
  {12, {ACTION_NOTE, 66, 100, 1}},  // J1 TOUCH2
  {11, {ACTION_NOTE, 67, 100, 1}},  // J1 TOUCH3
  {10, {ACTION_NOTE, 68, 100, 1}},  // J1 TOUCH4
  { 9, {ACTION_NOTE, 69, 100, 1}},  // J1 TOUCH5
  { 8, {ACTION_NOTE, 70, 100, 1}},  // J1 TOUCH6
  { 7, {ACTION_NOTE, 71, 100, 1}}   // J1 TOUCH7
};

constexpr uint8_t TOUCH_ON_DELTA_PERCENT = 10;
constexpr uint8_t TOUCH_OFF_DELTA_PERCENT = 5;
constexpr uint32_t TOUCH_MIN_DELTA = 250;  // Tune if your touch pads are too sensitive/not sensitive enough
constexpr uint32_t TOUCH_DEBOUNCE_MS = 35;
constexpr uint8_t TOUCH_CALIBRATION_SAMPLES = 48;

// -----------------------------------------------------------------------------
// INPUT INITIALIZATION
// -----------------------------------------------------------------------------
// Read one parallel snapshot from the 74HC165.
// Bit 7 is input H (first shifted out), bit 0 is input A (last shifted out).
uint8_t readShiftRegister() {
  // Capture all eight parallel inputs. /PL is active LOW.
  digitalWrite(SHIFT_LATCH_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(SHIFT_LATCH_PIN, HIGH);
  delayMicroseconds(1);

  uint8_t state = 0;
  digitalWrite(SHIFT_CLOCK_PIN, LOW);

  for (uint8_t bit = 0; bit < SHIFT_BUTTON_COUNT; ++bit) {
    state <<= 1;
    if (digitalRead(SHIFT_DATA_PIN) == HIGH) {
      state |= 0x01;
    }

    // The 74HC165 shifts on the rising clock edge.
    digitalWrite(SHIFT_CLOCK_PIN, HIGH);
    delayMicroseconds(1);
    digitalWrite(SHIFT_CLOCK_PIN, LOW);
    delayMicroseconds(1);
  }

  return state;
}

bool shiftButtonPressed(uint8_t state, uint8_t index) {
  // Index 0 = H (bit 7); index 7 = A (bit 0).
  const bool pinHigh = (state & (1U << (7 - index))) != 0;
  return SHIFT_BUTTONS_ACTIVE_LOW ? !pinHigh : pinHigh;
}

void initializeShiftRegisterButtons() {
  pinMode(SHIFT_LATCH_PIN, OUTPUT);
  pinMode(SHIFT_CLOCK_PIN, OUTPUT);
  pinMode(SHIFT_DATA_PIN, INPUT);

  digitalWrite(SHIFT_LATCH_PIN, HIGH);
  digitalWrite(SHIFT_CLOCK_PIN, LOW);

  const uint8_t initialState = readShiftRegister();
  const uint32_t now = millis();

  for (uint8_t i = 0; i < SHIFT_BUTTON_COUNT; ++i) {
    const bool pressed = shiftButtonPressed(initialState, i);
    shiftButtons[i].rawPressed = pressed;
    // Start released, so a button held during boot will generate a Note On
    // after the normal debounce interval rather than becoming a stuck note.
    shiftButtons[i].stablePressed = false;
    shiftButtons[i].lastRawChange = now;
  }
}

void initializeEncoder() {
  pinMode(ENCODER_A_PIN, INPUT_PULLUP);
  pinMode(ENCODER_B_PIN, INPUT_PULLUP);
  encoderPreviousState = (digitalRead(ENCODER_A_PIN) << 1) |
                         digitalRead(ENCODER_B_PIN);
}

void initializePots() {
  analogReadResolution(12);

  for (size_t i = 0; i < sizeof(potInputs) / sizeof(potInputs[0]); ++i) {
    // The pot wipers can swing from GND to 3.3 V.
    // pinMode(potInputs[i].pin, INPUT);
    analogSetPinAttenuation(potInputs[i].pin, ADC_11db);
    potInputs[i].filtered = analogRead(potInputs[i].pin);
    potInputs[i].initialized = true;
  }
}

void initializeSwitches() {
  for (uint8_t i = 0; i < SWITCH_COUNT; i++) {
    pinMode(switchButtons[i].pin, INPUT_PULLUP);

    switchStates[i] = (digitalRead(switchButtons[i].pin) == LOW);
    switchDebounceTimes[i] = millis();
  }
}



void calibrateTouchInputs() {
  // Keep fingers off the touch pads while the controller starts up.
  uint64_t totals[sizeof(touchInputs) / sizeof(touchInputs[0])] = {};

  for (uint8_t sample = 0; sample < TOUCH_CALIBRATION_SAMPLES; ++sample) {
    for (size_t i = 0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
      totals[i] += touchRead(touchInputs[i].pin);
    }
    delay(5);
  }

  for (size_t i = 0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
    touchInputs[i].baseline = totals[i] / TOUCH_CALIBRATION_SAMPLES;
    touchInputs[i].rawTouched = false;
    touchInputs[i].stablePressed = false;
    touchInputs[i].lastRawChange = millis();
  }
}

// -----------------------------------------------------------------------------
// BUTTON AND TOUCH PROCESSING
// -----------------------------------------------------------------------------
void updateShiftRegisterButtons(uint32_t now) {
  if ((now - lastShiftScan) < SHIFT_SCAN_INTERVAL_MS) return;
  lastShiftScan = now;

  const uint8_t state = readShiftRegister();

  for (uint8_t i = 0; i < SHIFT_BUTTON_COUNT; ++i) {
    ShiftButton &button = shiftButtons[i];
    const bool rawNow = shiftButtonPressed(state, i);

    if (rawNow != button.rawPressed) {
      button.rawPressed = rawNow;
      button.lastRawChange = now;
    }

    if ((now - button.lastRawChange) >= SHIFT_BUTTON_DEBOUNCE_MS &&
        button.stablePressed != button.rawPressed) {
      button.stablePressed = button.rawPressed;

      if (button.stablePressed) {
        actionPressed(button.action);
      } else {
        actionReleased(button.action);
      }
    }
  }
}

void updateTouchButtons(uint32_t now) {
  for (size_t i = 0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
    TouchButton &touch = touchInputs[i];
    uint32_t reading = touchRead(touch.pin);

    // On the ESP32-S3, touchRead() values normally RISE when a pad is touched.
    uint32_t onDelta = (touch.baseline * TOUCH_ON_DELTA_PERCENT) / 100;
    uint32_t offDelta = (touch.baseline * TOUCH_OFF_DELTA_PERCENT) / 100;
    if (onDelta < TOUCH_MIN_DELTA) onDelta = TOUCH_MIN_DELTA;
    if (offDelta < TOUCH_MIN_DELTA) offDelta = TOUCH_MIN_DELTA;

    uint32_t threshold = touch.baseline +
                         (touch.stablePressed ? offDelta : onDelta);
    bool candidateTouched = (reading > threshold);

    if (candidateTouched != touch.rawTouched) {
      touch.rawTouched = candidateTouched;
      touch.lastRawChange = now;
    }

    if ((now - touch.lastRawChange) >= TOUCH_DEBOUNCE_MS &&
        touch.stablePressed != touch.rawTouched) {
      touch.stablePressed = touch.rawTouched;

      if (touch.stablePressed) {
        actionPressed(touch.action);
      } else {
        actionReleased(touch.action);
      }
    }

    // Slowly follow environmental drift when the pad is idle, but do not
    // recalibrate while a finger is on it.
    if (!touch.stablePressed && !touch.rawTouched) {
      int32_t error = (int32_t)reading - (int32_t)touch.baseline;
      touch.baseline = (uint32_t)((int32_t)touch.baseline + error / 128);
    }
  }
}

// -----------------------------------------------------------------------------
// ROTARY ENCODER
// -----------------------------------------------------------------------------
void sendEncoderStep(int8_t step) {
  lastControlActivityMs = millis();
  encoderValue += step * ENCODER_DIRECTION;
  if (encoderValue < 0) encoderValue = 0;
  if (encoderValue > 127) encoderValue = 127;

  MIDI.controlChange(ENCODER_CC, (uint8_t)encoderValue, ENCODER_CHANNEL);
}

void updateEncoder() {
  // Standard 2-bit quadrature transition table.
  static const int8_t transitionTable[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
  };

  uint8_t currentState = (digitalRead(ENCODER_A_PIN) << 1) |
                          digitalRead(ENCODER_B_PIN);
  uint8_t tableIndex = (encoderPreviousState << 2) | currentState;
  encoderAccumulator += transitionTable[tableIndex];
  encoderPreviousState = currentState;

  while (encoderAccumulator >= ENCODER_EDGES_PER_STEP) {
    encoderAccumulator -= ENCODER_EDGES_PER_STEP;
    sendEncoderStep(1);
  }

  while (encoderAccumulator <= -ENCODER_EDGES_PER_STEP) {
    encoderAccumulator += ENCODER_EDGES_PER_STEP;
    sendEncoderStep(-1);
  }
}

// -----------------------------------------------------------------------------
// POTENTIOMETERS
// -----------------------------------------------------------------------------
void updatePots(uint32_t now) {
  if ((now - lastPotUpdate) < POT_UPDATE_INTERVAL_MS) return;
  lastPotUpdate = now;

  // for (size_t i = 0; i < sizeof(potInputs) / sizeof(potInputs[0]); ++i) {
  PotInput &pot = potInputs[0];

  // Average a few ADC samples, then apply a light low-pass filter.
  uint32_t total = 0;
  for (uint8_t sample = 0; sample < 4; ++sample) {
    total += analogRead(pot.pin);
  }
  float raw = total / 4.0f;

  int value = map(raw, 0, 4095, 0, 127);

  // pot.filtered = (pot.filtered * 0.75f) + (raw * 0.25f);

  // int value = (int)((pot.filtered * 127.0f / 4095.0f) + 0.5f);
  // if (value < 0) value = 0;
  // if (value > 127) value = 127;

  if (pot.lastSent < 0 || abs(value - pot.lastSent) >= POT_SEND_DELTA) {
    MIDI.controlChange(pot.cc, (uint8_t)value, pot.channel);
    pot.lastSent = value;
    lastControlActivityMs = now;
  }
  
}



void scanSwitches() {
    for (uint8_t i = 0; i < SWITCH_COUNT; i++) {
        bool raw = (digitalRead(switchButtons[i].pin) == LOW);

        if (raw != switchRawStates[i]) {
            switchRawStates[i] = raw;
            switchDebounceTimes[i] = millis();
        }

        if (raw != switchStates[i] &&
            millis() - switchDebounceTimes[i] >= SWITCH_DEBOUNCE_MS) {

            switchStates[i] = raw;

            const MidiAction &action = switchButtons[i].action;

            if (action.type == ACTION_CC_TOGGLE) {
                if (raw) {
                    switchToggleStates[i] = !switchToggleStates[i];

                    MIDI.controlChange(
                        action.number,
                        switchToggleStates[i] ? action.value : 0,
                        action.channel
                    );
                }
            } else if (raw) {
                actionPressed(action);
            } else {
                actionReleased(action);
            }
        }
    }
}

// uint32_t lastLedUpdate = 0;
// -----------------------------------------------------------------------------
// SK6812 STATUS INDICATORS
// -----------------------------------------------------------------------------
void initializeStatusLeds() {
  statusLeds.begin();
  statusLeds.setBrightness(LED_BRIGHTNESS);
  statusLeds.clear();
  // Brief startup colour test: red, green, blue, then off.
  const uint32_t startupColors[3] = {
    statusLeds.Color(255, 0, 0),
    statusLeds.Color(0, 255, 0),
    statusLeds.Color(0, 0, 255)
  };
  for (uint8_t i = 0; i < LED_COUNT; ++i) {
    statusLeds.setPixelColor(i, startupColors[i]);
  }
  statusLeds.show();
  delay(180);
  statusLeds.clear();
  statusLeds.show();
}

void updateStatusLeds(uint32_t now) {
  if ((now - lastLedRefreshMs) < LED_REFRESH_INTERVAL_MS) return;
  lastLedRefreshMs = now;

  bool anyShiftButtonPressed = false;
  for (uint8_t i = 0; i < SHIFT_BUTTON_COUNT; ++i) {
    anyShiftButtonPressed |= shiftButtons[i].stablePressed;
  }

  bool anySwitchPressed = false;
  for (uint8_t i=0; i < SWITCH_COUNT; ++i) {
    anySwitchPressed |= switchStates[i];
  }

  bool anyTouchPressed = false;
  for (size_t i = 0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
    anyTouchPressed |= touchInputs[i].stablePressed;
  }

  // Low-intensity status colours. Change these RGB values to taste.
  statusLeds.setPixelColor(2, anySwitchPressed
    ? statusLeds.Color(0, 35, 90) : 0);       // Blue: shift-register buttons
  statusLeds.setPixelColor(1, anyTouchPressed
    ? statusLeds.Color(65, 0, 90) : 0);       // Purple: capacitive touch
  statusLeds.setPixelColor(0, ((now - lastControlActivityMs) < LED_ACTIVITY_HOLD_MS)
    ? statusLeds.Color(0, 90, 20) : 0);       // Green: encoder/pot activity
  statusLeds.show();
}

// -----------------------------------------------------------------------------
// ARDUINO SETUP / LOOP
// -----------------------------------------------------------------------------
void setup() {
  // Serial.begin(115200);
  initializeStatusLeds();
  // initializeShiftRegisterButtons();
  initializeEncoder();
  initializePots();
  initializeSwitches();

  // Calibrate the seven touch channels with no fingers on the electrodes.
  calibrateTouchInputs();

  // Arduino-ESP32's built-in USB MIDI device stack; no extra MIDI library needed.
  MIDI.begin();
  USB.begin();

  // Serial.println("Wow things initialized");

  // FastLED.addLeds<SK6812, 5, GRB>(leds, NUM_LEDS);
  // FastLED.setBrightness(50);
}

void loop() {
  uint32_t now = millis();

  // updateShiftRegisterButtons(now);
  updateEncoder();
  updatePots(now);
  updateTouchButtons(now);
  updateStatusLeds(now);
  scanSwitches();
  // Serial.println()

  // if (now - lastLedUpdate >= 16) {
  //   lastLedUpdate = now;
  //   leds[0] = CRGB::Red;
  //   FastLED.show();
  // }
}
