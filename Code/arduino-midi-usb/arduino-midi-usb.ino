#include <Arduino.h.
#include "USB.h"
#include "USBMIDI.h"  // 

USBMIDI MIDI("Music Device")

  enum ActionType : uint8_t {
    ACTION_NOTE,           // send note
    ACTION_CC_MOMENTARY,   // send a cc value
    ACTION_PROGRAM_CHANGE  // cycle through program
  };

struct MidiAction {
  ActionType type;
  uint8_t number;   // note, cc, or program num
  uint8_t value;    // note velocity or the cc value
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
  }
}

void actionReleased(const MidiAction &action) {
  switch(action.type) {
    case ACTION_NOTE:
      MIDI.noteOff(action.number, 0, action.channel);
      break;
    case: ACTION_CC_MOMENTARY:
      MIDI.controlChange(action.number, 0, action.channel);
      break;
    case ACTION_PROGRAM_CHANGE:
      break;
  }
}

// switch connected to pullup resistor
struct DigitalButton {
  uint8_t pin;
  MidiAction action;
  bool rawPressed = false;
  bool stablePressed = false;
  uint32_t lastRawChange = 0;
};

constexpr uint32_t BUTTON_DEBOUNCE_MS = 25;

// Rotary encoder: A and B are grounded by the encoder contacts.
constexpr uint8_t ENCODER_A_PIN = 1;
constexpr uint8_t ENCODER_B_PIN = 2;
constexpr uint8_t ENCODER_CC = 20;
constexpr uint8_t ENCODER_CHANNEL = 1;
constexpr int8_t ENCODER_DIRECTION = 1;       // Change to -1 to reverse direction
constexpr int8_t ENCODER_EDGES_PER_STEP = 4;  // Set to 2 if your encoder has 2 edges/detent 

uint8_t encoderPreviousState = 0;
int8_t encoderAccumulator = 0;
int16_t encoderValue = 64; // init absolute CC value (0-127)

// there's a potentiometer on pin 3
struct PotInput {
  uint8_t pin;
  uint8_t cc;
  uint8_t channel;
  float filtered = 0.0f;
  int16_t lastSent = -1;
  bool initialized = false;
};

PotInput potInputs[] = {
  {3, 21, 1},  // RV1 / SLIDE1 -> CC 21
};

constexpr uint32_t POT_UPDATE_INTERVAL_MS = 10;
constexpr int POT_SEND_DELTA = 2 // must get past this change to register
uint32_t lastPotUpdate = 0;

// capacitive touch from gpio 13-7
struct TouchButton {
  uint8_t pin;
  MidiAction action;
  uint32_t baseline = 0;
  bool rawTouched = false;
  bool stablePressed = false;
  uint32_t lastRawChange = 0;
};

TouchButton touchInputs[] = {
  {13, {ACTION_NOTE, 65, 100, 1}},
  {12, {ACTION_NOTE, 66, 100, 1}},
  {11, {ACTION_NOTE, 67, 100, 1}},
  {10, {ACTION_NOTE, 68, 100, 1}},
  {9, {ACTION_NOTE, 69, 100, 1}},
  {8, {ACTION_NOTE, 70, 100, 1}},
  {7, {ACTION_NOTE, 71, 100, 1}},
};

constexpr uint8_t TOUCH_ON_DELTA_PERCENT = 10;
constexpr uint8_t TOUCH_OFF_DELTA_PERCENT = 5;
constexpr uint32_t TOUCH_MIN_DELTA = 250;
constexpr uint32_t TOUCH_DEBOUNCE_MS = 35;
constexpr uint8_t TOUCH_CALIBRATION_SAMPLES = 48;



// INITS FOR INPUTS
void initializeButtons(){
  for (size_t i=0; i < sizeof(buttonInputs) / sizeof(buttonInputs[0]); ++i) {
    pinMode(buttonInputs[i].pin, INPUT_PULLUP);
    bool pressed = (digitalRead(buttonInputs[i].pin) == LOW);
    buttonInputs[i].rawPressed = pressed;
    buttonInputs[i].stablePressed = pressed;
    buttonInputs[i].lastRawChange = millis();
  }
}

void initializeEncoder() {
    pinMode(ENCODER_A_PIN, INPUT_PULLUP);
  pinMode(ENCODER_B_PIN, INPUT_PULLUP);
  encoderPreviousState = (digitalRead(ENCODER_A_PIN) << 1) |
                         digitalRead(ENCODER_B_PIN);
}

initializePots() {
  analogReadResolution(12);

  for (size_t i=0; i < sizeof(potInputs)/sizeof(potInputs[0]); ++i) {
    analogSetPinAttenuation(potInputs[i].pin, ADC_11db);
    potInputs[i].filtered = analogRead(potInputs[i].pin);
    potInputs[i].initialized = true;
  }
}

void calibrateTouchInputs() {
  // assuming nothing is touching initially
  uint64_t totals[sizeof(touchInputs) / sizeof(touchInputs[0])] = {};

  for (uint8_t sample = 0; sample < TOUCH_CALIBRATION_SAMPLES; ++sample) {
    for (size_t i=0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
      totals[i] += touchRead(touchInputs[i].pin);
    }
    delay(5);
  }

  for (size_t i=0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
    touchInputs[0].baseline = totals[i] / TOUCH_CALIBRATION_SAMPLES;
    touchInputs[0].rawTouched = false;
    touchInputs[0].stablePressed = false;
    touchInputs[0].lastRawChange = millis();
  }
}

// INPUT PROCESSING
void updatePushButtons(uint32_t now) {
  for (size_t i=0; i< sizeof(buttonInputs) / sizeof(buttonInputs[0]); ++i) {
    DigitalButton &button = buttonInputs[i];
    bool rawNow = (digitalRead(button.pin) == LOW);

    if (rawNow != button.rawPressed) {
      button.rawPressed = rawNow;
      button.lastRawChange = now;
    }

    if ((now - button.lastRawChange) >= BUTTON_DEBOUNCE_MS && (button.stablePressed != button.rawPressed)) {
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
  for (size_t i=0; i < sizeof(touchInputs) / sizeof(touchInputs[0]); ++i) {
    TouchButton &touch = touchInputs[i];
    uint32_t reading = touchRead(touch.pin);

    uint32_t onDelta = (touch.baseline * TOUCH_ON_DELTA_PERCENT) / 100;
    uint32_t offDelta = (touch.baseline * TOUCH_OFF_DELTA_PERCENT) / 100;
    if (onDelta < TOUCH_MIN_DELTA) onDelta = TOUCH_MIN_DELTA;
    if (offDelta < TOUCH_MIN_DELTA) offDelta = TOUCH_MIN_DELTA;

    uint32_t threshold = touch.baseline + (touch.stablePressed ? offDelta : onDelta);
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

  for (size_t i = 0; i < sizeof(potInputs) / sizeof(potInputs[0]); ++i) {
    PotInput &pot = potInputs[i];

    // Average a few ADC samples, then apply a light low-pass filter.
    uint32_t total = 0;
    for (uint8_t sample = 0; sample < 4; ++sample) {
      total += analogRead(pot.pin);
    }
    float raw = total / 4.0f;
    pot.filtered = (pot.filtered * 0.75f) + (raw * 0.25f);

    int value = (int)((pot.filtered * 127.0f / 4095.0f) + 0.5f);
    if (value < 0) value = 0;
    if (value > 127) value = 127;

    if (pot.lastSent < 0 || abs(value - pot.lastSent) >= POT_SEND_DELTA) {
      MIDI.controlChange(pot.cc, (uint8_t)value, pot.channel);
      pot.lastSent = value;
    }
  }
}

void setup() {
  initializeButtons();
  initializeEncoder();
  initializePots();

  calibrateTouchInputs();

  MIDI.begin();
  USB.begin();
}

void loop() {
  uint32_t now = millis();
  updatePushButtons(now);
  updateEncoder();
  updatePots(now);
  updateTouchButtons(now);
}
