
#include <Arduino.h>
#include <SD.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

// ==================================================
//                 USER CONFIGURATION
// ==================================================

// ---------- LDS pins ----------

const int FRONT_LEFT_LDS_PIN  = A8; // Pin 22
const int FRONT_RIGHT_LDS_PIN = A4; // Pin 18
const int REAR_LEFT_LDS_PIN   = A2; // Pin 16
const int REAR_RIGHT_LDS_PIN  = A0; // Pin 14

// ---------- Brake pressure pins ----------

const int FRONT_BRAKE_PIN = A6; // Pin 20 (unused analog pin)
const int REAR_BRAKE_PIN  = A5; // Pin 19 (unused analog pin)

// ---------- RPM pins ----------

const int FRONT_LEFT_RPM_PIN  = 1;
const int FRONT_RIGHT_RPM_PIN = 8;
const int REAR_RPM_PIN        = 11;
const int ENGINE_RPM_PIN      = 0;

// ---------- Button and LED pins ----------

const int BUTTON_PIN = 41;
const int LED_PIN    = 40;

// ---------- Enable / disable individual sensors ----------
// true  = read and record sensor
// false = leave its CSV column empty

const bool ENABLE_FRONT_LEFT_LDS  = true;
const bool ENABLE_FRONT_RIGHT_LDS = true;
const bool ENABLE_REAR_LEFT_LDS   = true;
const bool ENABLE_REAR_RIGHT_LDS  = true;

const bool ENABLE_FRONT_LEFT_RPM  = true;
const bool ENABLE_FRONT_RIGHT_RPM = true;
const bool ENABLE_REAR_RPM        = true;
const bool ENABLE_ENGINE_RPM      = true;

const bool ENABLE_FRONT_BRAKE = false;
const bool ENABLE_REAR_BRAKE  = false;

// ---------- Sampling settings ----------

// Target samples per second for each enabled sensor
const uint32_t SAMPLE_RATE_HZ = 500;

// Maximum Serial output rate
// Lower than SD rate to avoid unnecessary USB traffic
const uint32_t SERIAL_RATE_HZ = 50;

// Serial Monitor baud rate
const uint32_t SERIAL_BAUD = 115200;

// ADC resolution and hardware averaging
// These settings apply to all analog sensors
const int ADC_BITS = 12;
const int ADC_AVERAGING = 16;

// Measured Teensy ADC reference voltage
const float TEENSY_VREF = 3.30f;

const uint32_t ADC_FULL_SCALE = (1UL << ADC_BITS) - 1;

// ---------- LDS calibration ----------
// Sensor order: Front Left, Front Right, Rear Left, Rear Right

// Maximum measured displacement in inches
const float LDS_TRAVEL_IN[4] = {
  8.0f, 8.0f, 8.0f, 8.0f
};

// ADC readings at full retraction
const int LDS_ADC_MIN[4] = {
  0, 0, 0, 0
};

// ADC readings at full extension
const int LDS_ADC_MAX[4] = {
  4095, 4095, 4095, 4095
};

// ---------- Brake pressure calibration ----------
// Sensor order: Front, Rear

// Resistor from sensor output to Teensy analog pin
const float BRAKE_R1_TOP[2] = {
  4700.0f, 4700.0f
};

// Resistor from analog pin to ground
const float BRAKE_R2_BOTTOM[2] = {
  10000.0f, 10000.0f
};

// Actual measured excitation voltage for each sensor
const float BRAKE_SUPPLY_V[2] = {
  5.0f, 5.0f
};

// Sensor output at zero pressure with 5V excitation
const float BRAKE_ZERO_V[2] = {
  0.50f, 0.50f
};

// Sensor voltage span with 5V excitation
const float BRAKE_SPAN_V[2] = {
  4.00f, 4.00f
};

// Full scale pressure in PSI
const float BRAKE_MAX_PSI[2] = {
  2000.0f, 2000.0f
};

// Below this reconstructed voltage, treat sensor as invalid
const float BRAKE_MIN_VALID_V = 0.25f;

// ---------- RPM calibration ----------

// Sensor order:
// Front Left, Front Right, Rear, Engine

// Number of detected pulses per revolution
const float PULSES_PER_REV[4] = {
  30.0f, 30.0f, 69.0f, 1.0f
};

// Minimum accepted pulse interval in microseconds
// Faster pulses are rejected as noise
const uint32_t RPM_MIN_INTERVAL_US[4] = {
  500, 500, 100, 6000
};

// Time without a pulse before reporting zero RPM
const uint32_t RPM_TIMEOUT_US = 500000;

// RPM input configuration
const int RPM_INPUT_MODE = INPUT_PULLUP;
const int RPM_INTERRUPT_EDGE = FALLING;

// ---------- SD card settings ----------

// false = standby at startup
// true  = automatically record at startup
const bool START_WITH_SD = false;

// RAM buffer for batching SD writes
const size_t SD_BUFFER_SIZE = 16384;

// Time between SD file flushes in milliseconds
const uint32_t FLUSH_INTERVAL_MS = 3000;

// Maximum number of unique filenames to check
const int MAX_LOG_FILES = 10000;

// ---------- Button settings ----------

// Button must remain stable this long to register
const uint32_t BUTTON_DEBOUNCE_MS = 50;

// ---------- LED settings ----------

// Recording: double flash every 3 seconds
const uint32_t RECORD_LED_PERIOD_MS = 3000;

// Recording flash timing
const uint32_t RECORD_FLASH1_END_MS   = 70;
const uint32_t RECORD_FLASH2_START_MS = 170;
const uint32_t RECORD_FLASH2_END_MS   = 240;

// Standby / Serial: single flash every 5 seconds
const uint32_t IDLE_LED_PERIOD_MS = 5000;
const uint32_t IDLE_FLASH_DURATION_MS = 120;


// ==================================================
//                 END CONFIGURATION
// ==================================================


// ==================================================
//                 SENSOR ARRAYS
// ==================================================

const int LDS_PINS[4] = {
  FRONT_LEFT_LDS_PIN,
  FRONT_RIGHT_LDS_PIN,
  REAR_LEFT_LDS_PIN,
  REAR_RIGHT_LDS_PIN
};

const bool LDS_ENABLED[4] = {
  ENABLE_FRONT_LEFT_LDS,
  ENABLE_FRONT_RIGHT_LDS,
  ENABLE_REAR_LEFT_LDS,
  ENABLE_REAR_RIGHT_LDS
};

const int RPM_PINS[4] = {
  FRONT_LEFT_RPM_PIN,
  FRONT_RIGHT_RPM_PIN,
  REAR_RPM_PIN,
  ENGINE_RPM_PIN
};

const bool RPM_ENABLED[4] = {
  ENABLE_FRONT_LEFT_RPM,
  ENABLE_FRONT_RIGHT_RPM,
  ENABLE_REAR_RPM,
  ENABLE_ENGINE_RPM
};

const int BRAKE_PINS[2] = {
  FRONT_BRAKE_PIN,
  REAR_BRAKE_PIN
};

const bool BRAKE_ENABLED[2] = {
  ENABLE_FRONT_BRAKE,
  ENABLE_REAR_BRAKE
};


// ==================================================
//                 GLOBAL VARIABLES
// ==================================================

enum OutputMode {
  MODE_STANDBY,
  MODE_SERIAL,
  MODE_SD
};

OutputMode mode = MODE_STANDBY;

// SD card
File logFile;
char fileName[20];

char sdBuffer[SD_BUFFER_SIZE];
size_t bufferUsed = 0;

uint32_t lastFlushMs = 0;

// Sampling
const uint32_t SAMPLE_PERIOD_US =
    1000000UL / SAMPLE_RATE_HZ;

const uint32_t SERIAL_PERIOD_US =
    1000000UL / SERIAL_RATE_HZ;

uint64_t nextSampleUs = 0;
uint64_t sessionStartUs = 0;
uint64_t lastSerialUs = 0;

uint32_t totalSamples = 0;
uint32_t missedSamples = 0;

// Extended 64-bit timer
uint32_t previousMicros = 0;
uint64_t elapsedMicros = 0;

// Button
bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;
uint32_t lastDebounceMs = 0;

// LED
uint32_t ledPatternStartMs = 0;
bool ledIsOn = false;

// RPM interrupt variables
volatile uint32_t rpmLastPulse[4] = {0, 0, 0, 0};
volatile uint32_t rpmInterval[4]  = {0, 0, 0, 0};

volatile uint32_t rpmPulseCount[4] = {0, 0, 0, 0};
volatile bool rpmHasPulse[4] = {
  false, false, false, false
};

uint32_t lastRPMTimeoutCheckMs = 0;

// CSV header
const char CSV_HEADER[] =
  "Sample,Time_us,Seconds,Milliseconds,"
  "FrontLeftLDS,FrontRightLDS,"
  "RearLeftLDS,RearRightLDS,"
  "FrontLeftRPM,FrontRightRPM,"
  "RearRPM,EngineRPM,"
  "FrontBrakePressure,RearBrakePressure,"
  "MissedSamples\n";

// One complete set of sensor measurements
struct SensorData {
  float lds[4];
  float rpm[4];
  float brake[2];
  bool brakeValid[2];
};


// ==================================================
//                 PIN VALIDATION
// ==================================================

bool validatePins() {

  const int allPins[] = {
    FRONT_LEFT_LDS_PIN,
    FRONT_RIGHT_LDS_PIN,
    REAR_LEFT_LDS_PIN,
    REAR_RIGHT_LDS_PIN,
    FRONT_BRAKE_PIN,
    REAR_BRAKE_PIN,
    FRONT_LEFT_RPM_PIN,
    FRONT_RIGHT_RPM_PIN,
    REAR_RPM_PIN,
    ENGINE_RPM_PIN,
    BUTTON_PIN,
    LED_PIN
  };

  const int count =
      sizeof(allPins) / sizeof(allPins[0]);

  // Check every pin against every other pin
  for (int i = 0; i < count; i++) {
    for (int j = i + 1; j < count; j++) {

      if (allPins[i] == allPins[j]) {

        Serial.print("ERROR: Overlapping pin ");
        Serial.println(allPins[i]);

        return false;
      }
    }
  }

  return true;
}


// ==================================================
//                 TIMESTAMP
// ==================================================

uint64_t getTimeUs() {

  uint32_t now = micros();

  // Handle 32-bit micros() rollover
  elapsedMicros +=
      (uint32_t)(now - previousMicros);

  previousMicros = now;

  return elapsedMicros;
}

void resetSamplingSession() {

  sessionStartUs = getTimeUs();
  nextSampleUs = sessionStartUs;

  lastSerialUs = 0;

  totalSamples = 0;
  missedSamples = 0;
}


// ==================================================
//                 NON-BLOCKING LED
// ==================================================

void setMode(OutputMode newMode) {

  mode = newMode;

  ledPatternStartMs = millis();

  ledIsOn = false;
  digitalWrite(LED_PIN, LOW);
}

void updateStatusLED() {

  uint32_t elapsed =
      millis() - ledPatternStartMs;

  bool shouldBeOn = false;

  if (mode == MODE_SD) {

    uint32_t phase =
        elapsed % RECORD_LED_PERIOD_MS;

    // Rapid double flash
    shouldBeOn =
        (phase < RECORD_FLASH1_END_MS) ||
        (phase >= RECORD_FLASH2_START_MS &&
         phase < RECORD_FLASH2_END_MS);

  } else {

    uint32_t phase =
        elapsed % IDLE_LED_PERIOD_MS;

    // Standby / Serial single flash
    shouldBeOn =
        (phase < IDLE_FLASH_DURATION_MS);
  }

  // Only update when LED state changes
  if (shouldBeOn != ledIsOn) {

    digitalWrite(
        LED_PIN,
        shouldBeOn ? HIGH : LOW
    );

    ledIsOn = shouldBeOn;
  }
}


// ==================================================
//                 RPM INTERRUPTS
// ==================================================

void FASTRUN handleRPMPulse(int index) {

  uint32_t now = micros();

  // First pulse establishes a reference time
  if (!rpmHasPulse[index]) {

    rpmLastPulse[index] = now;
    rpmInterval[index] = 0;
    rpmHasPulse[index] = true;
    rpmPulseCount[index]++;

    return;
  }

  uint32_t delta =
      now - rpmLastPulse[index];

  // If sensor stopped, restart interval measurement
  if (delta > RPM_TIMEOUT_US) {

    rpmLastPulse[index] = now;
    rpmInterval[index] = 0;
    rpmPulseCount[index]++;

    return;
  }

  // Reject pulses that arrive too quickly
  if (delta >= RPM_MIN_INTERVAL_US[index]) {

    rpmInterval[index] = delta;
    rpmLastPulse[index] = now;
    rpmPulseCount[index]++;
  }
}

void FASTRUN frontLeftISR() {
  handleRPMPulse(0);
}

void FASTRUN frontRightISR() {
  handleRPMPulse(1);
}

void FASTRUN rearISR() {
  handleRPMPulse(2);
}

void FASTRUN engineISR() {
  handleRPMPulse(3);
}

// ISR mapping follows RPM sensor order
void (*const RPM_ISR[4])() = {
  frontLeftISR,
  frontRightISR,
  rearISR,
  engineISR
};


// ==================================================
//                 RPM CALCULATIONS
// ==================================================

void expireOldRPMPulses() {

  uint32_t nowMs = millis();

  // Periodically clear expired pulse measurements
  // even when the logger is in standby
  if (nowMs - lastRPMTimeoutCheckMs < 100) {
    return;
  }

  lastRPMTimeoutCheckMs = nowMs;

  noInterrupts();

  uint32_t now = micros();

  for (int i = 0; i < 4; i++) {

    if (rpmHasPulse[i] &&
        now - rpmLastPulse[i] > RPM_TIMEOUT_US) {

      rpmHasPulse[i] = false;
      rpmInterval[i] = 0;
    }
  }

  interrupts();
}

void readRPMs(float rpmValues[4]) {

  uint32_t intervals[4];
  uint32_t lastPulses[4];
  bool hasPulse[4];

  // Atomically copy the interrupt variables
  noInterrupts();

  uint32_t now = micros();

  for (int i = 0; i < 4; i++) {

    intervals[i] = rpmInterval[i];
    lastPulses[i] = rpmLastPulse[i];
    hasPulse[i] = rpmHasPulse[i];
  }

  interrupts();

  // Calculate RPM outside the critical section
  for (int i = 0; i < 4; i++) {

    rpmValues[i] = 0.0f;

    if (!RPM_ENABLED[i]) continue;

    if (hasPulse[i] &&
        intervals[i] > 0 &&
        now - lastPulses[i] <= RPM_TIMEOUT_US) {

      rpmValues[i] =
          60000000.0f /
          ((float)intervals[i] * PULSES_PER_REV[i]);
    }
  }
}


// ==================================================
//                 LDS CALCULATIONS
// ==================================================

float readLDS(int index) {

  int raw = analogRead(LDS_PINS[index]);

  float span =
      LDS_ADC_MAX[index] - LDS_ADC_MIN[index];

  if (span <= 0.0f) return 0.0f;

  // Convert raw ADC reading directly to inches
  float position =
      (raw - LDS_ADC_MIN[index]) *
      LDS_TRAVEL_IN[index] / span;

  return constrain(
      position, 0.0f, LDS_TRAVEL_IN[index]
  );
}


// ==================================================
//                 BRAKE PRESSURE CALCULATIONS
// ==================================================

float readBrakePressure(int index, bool &valid) {

  int raw = analogRead(BRAKE_PINS[index]);

  // ADC reading to voltage at Teensy pin
  float vPin =
      ((float)raw / ADC_FULL_SCALE) *
      TEENSY_VREF;

  // Reconstruct sensor output before voltage divider
  float vSensor =
      vPin *
      ((BRAKE_R1_TOP[index] +
        BRAKE_R2_BOTTOM[index]) /
        BRAKE_R2_BOTTOM[index]);

  // Detect disconnected, unpowered, or saturated input
  valid =
      vSensor >= BRAKE_MIN_VALID_V &&
      raw < (int)ADC_FULL_SCALE;

  if (!valid) return 0.0f;

  // Compensate for measured excitation voltage
  // Sensor output is ratiometric to its supply
  float supplyRatio =
      BRAKE_SUPPLY_V[index] / 5.0f;

  float zeroVoltage =
      BRAKE_ZERO_V[index] * supplyRatio;

  float spanVoltage =
      BRAKE_SPAN_V[index] * supplyRatio;

  // Convert voltage to PSI
  float pressure =
      ((vSensor - zeroVoltage) / spanVoltage) *
      BRAKE_MAX_PSI[index];

  // Clamp negative zero-offset readings
  if (pressure < 0.0f) {
    pressure = 0.0f;
  }

  return pressure;
}


// ==================================================
//                 READ ALL SENSORS
// ==================================================

void readSensors(SensorData &data) {

  // Read all enabled LDS sensors
  for (int i = 0; i < 4; i++) {

    if (LDS_ENABLED[i]) {
      data.lds[i] = readLDS(i);
    } else {
      data.lds[i] = 0.0f;
    }
  }

  // Snapshot all RPM measurements
  readRPMs(data.rpm);

  // Read front and rear brake pressure
  for (int i = 0; i < 2; i++) {

    data.brakeValid[i] = false;

    if (BRAKE_ENABLED[i]) {

      data.brake[i] =
          readBrakePressure(
              i, data.brakeValid[i]
          );

    } else {

      data.brake[i] = 0.0f;
    }
  }
}


// ==================================================
//                 CSV FORMATTING
// ==================================================

// Append one sensor value to a CSV row.
// Disabled or invalid sensors produce an empty field.

bool appendCSVValue(
    char *line,
    size_t capacity,
    size_t &used,
    bool enabled,
    float value,
    int decimals
) {

  int written;

  if (enabled) {

    written = snprintf(
        line + used,
        capacity - used,
        ",%.*f",
        decimals,
        (double)value
    );

  } else {

    written = snprintf(
        line + used,
        capacity - used,
        ","
    );
  }

  if (written < 0 ||
      (size_t)written >= capacity - used) {

    return false;
  }

  used += written;

  return true;
}

// Create one complete CSV row
int createCSVRow(
    char *line,
    size_t capacity,
    uint64_t timestamp,
    const SensorData &data
) {

  uint64_t seconds =
      timestamp / 1000000ULL;

  uint32_t milliseconds =
      (timestamp / 1000ULL) % 1000ULL;

  int initial = snprintf(
      line,
      capacity,
      "%lu,%llu,%llu,%lu",
      (unsigned long)totalSamples,
      (unsigned long long)timestamp,
      (unsigned long long)seconds,
      (unsigned long)milliseconds
  );

  if (initial < 0 ||
      (size_t)initial >= capacity) {

    return -1;
  }

  size_t used = initial;

  // LDS columns: inches, five decimal places
  for (int i = 0; i < 4; i++) {

    if (!appendCSVValue(
        line, capacity, used,
        LDS_ENABLED[i],
        data.lds[i], 5)) {

      return -1;
    }
  }

  // RPM columns: two decimal places
  for (int i = 0; i < 4; i++) {

    if (!appendCSVValue(
        line, capacity, used,
        RPM_ENABLED[i],
        data.rpm[i], 2)) {

      return -1;
    }
  }

  // Brake pressure columns: PSI, two decimal places
  for (int i = 0; i < 2; i++) {

    if (!appendCSVValue(
        line, capacity, used,
        BRAKE_ENABLED[i] && data.brakeValid[i],
        data.brake[i], 2)) {

      return -1;
    }
  }

  // Missed sample counter
  int ending = snprintf(
      line + used,
      capacity - used,
      ",%lu\n",
      (unsigned long)missedSamples
  );

  if (ending < 0 ||
      (size_t)ending >= capacity - used) {

    return -1;
  }

  used += ending;

  return (int)used;
}


// ==================================================
//                 SD BUFFER
// ==================================================

bool writeBuffer() {

  if (bufferUsed == 0) return true;

  if (!logFile) return false;

  size_t written = logFile.write(
      (const uint8_t *)sdBuffer,
      bufferUsed
  );

  if (written != bufferUsed) {
    return false;
  }

  bufferUsed = 0;

  return true;
}

bool appendToBuffer(
    const char *data,
    size_t length
) {

  if (length > SD_BUFFER_SIZE) {
    return false;
  }

  // Write existing buffer if new row will not fit
  if (bufferUsed + length > SD_BUFFER_SIZE) {

    if (!writeBuffer()) {
      return false;
    }
  }

  memcpy(
      sdBuffer + bufferUsed,
      data,
      length
  );

  bufferUsed += length;

  return true;
}


// ==================================================
//                 START SD RECORDING
// ==================================================

bool startLogging() {

  // Do not start another file if already recording
  if (mode == MODE_SD) return true;

  // Initialize built-in Teensy microSD slot
  if (!SD.begin(BUILTIN_SDCARD)) {

    Serial.println("ERROR: SD initialization failed.");

    setMode(MODE_STANDBY);

    return false;
  }

  bool foundName = false;

  // Find an unused filename
  for (int i = 0; i < MAX_LOG_FILES; i++) {

    snprintf(
        fileName,
        sizeof(fileName),
        "DAQ%04d.CSV",
        i
    );

    if (!SD.exists(fileName)) {

      foundName = true;
      break;
    }
  }

  if (!foundName) {

    Serial.println("ERROR: No unused filenames.");

    setMode(MODE_STANDBY);

    return false;
  }

  logFile = SD.open(fileName, FILE_WRITE);

  if (!logFile) {

    Serial.println("ERROR: Could not open file.");

    setMode(MODE_STANDBY);

    return false;
  }

  // Write CSV header
  size_t headerLength = strlen(CSV_HEADER);

  if (logFile.write(
      (const uint8_t *)CSV_HEADER,
      headerLength) != headerLength) {

    logFile.close();

    Serial.println("ERROR: Header write failed.");

    setMode(MODE_STANDBY);

    return false;
  }

  logFile.flush();

  bufferUsed = 0;
  lastFlushMs = millis();

  Serial.print("Recording started: ");
  Serial.println(fileName);

  setMode(MODE_SD);
  resetSamplingSession();

  return true;
}


// ==================================================
//                 STOP SD RECORDING
// ==================================================

void stopLogging() {

  if (mode != MODE_SD) {

    setMode(MODE_STANDBY);

    return;
  }

  // Write remaining buffered data
  bool success = writeBuffer();

  if (success) {
    logFile.flush();
  }

  // Close the file before entering standby
  logFile.close();

  bufferUsed = 0;

  setMode(MODE_STANDBY);

  if (success) {

    Serial.print("Recording saved: ");
    Serial.println(fileName);

    Serial.print("Total samples: ");
    Serial.println(totalSamples);

    Serial.print("Missed intervals: ");
    Serial.println(missedSamples);

  } else {

    Serial.println("WARNING: SD write failed.");
    Serial.println("Recording may be incomplete.");
  }
}


// ==================================================
//                 SD ERROR HANDLING
// ==================================================

void handleSDError() {

  logFile.close();

  bufferUsed = 0;

  setMode(MODE_STANDBY);

  Serial.println("ERROR: SD write failed.");
  Serial.println("Returned to standby.");
}


// ==================================================
//                 SERIAL PRINT MODE
// ==================================================

void startSerialMode() {

  // Safely save an active recording first
  if (mode == MODE_SD) {
    stopLogging();
  }

  Serial.println("Serial printing started.");
  Serial.print(CSV_HEADER);

  setMode(MODE_SERIAL);

  resetSamplingSession();
}


// ==================================================
//                 HELP MENU
// ==================================================

void printHelp() {

  Serial.println();
  Serial.println("================================");
  Serial.println("       TEENSY 4.1 DAQ MENU");
  Serial.println("================================");

  Serial.println("p - Print sensor values");
  Serial.println("r - Start SD recording");
  Serial.println("s - Stop and save recording");
  Serial.println("h - Show help menu");

  Serial.println();
  Serial.println("Button: Toggle recording/standby");
  Serial.println("LED double flash: Recording");
  Serial.println("LED single flash: Standby/Serial");

  Serial.println();
  Serial.print("Sample rate: ");
  Serial.print(SAMPLE_RATE_HZ);
  Serial.println(" Hz");

  Serial.print("Serial rate: ");
  Serial.print(SERIAL_RATE_HZ);
  Serial.println(" Hz");

  Serial.print("Current mode: ");

  if (mode == MODE_SD) {

    Serial.println("SD recording");

    Serial.print("File: ");
    Serial.println(fileName);

  } else if (mode == MODE_SERIAL) {

    Serial.println("Serial printing");

  } else {

    Serial.println("Standby");
  }

  Serial.println("================================");
  Serial.println();
}


// ==================================================
//                 SERIAL COMMANDS
// ==================================================

void handleCommands() {

  while (Serial.available()) {

    char command =
        (char)tolower(Serial.read());

    switch (command) {

      case 'p':
        startSerialMode();
        break;

      case 'r':
        startLogging();
        break;

      case 's':
        stopLogging();
        Serial.println("Standby mode.");
        break;

      case 'h':
        printHelp();
        break;

      // Ignore line endings
      case '\n':
      case '\r':
        break;

      default:
        Serial.println("Unknown command. Type h.");
        break;
    }
  }
}


// ==================================================
//                 NON-BLOCKING BUTTON
// ==================================================

void updateButton() {

  bool reading = digitalRead(BUTTON_PIN);

  uint32_t now = millis();

  // Detect a change in button state
  if (reading != lastButtonReading) {

    lastDebounceMs = now;
    lastButtonReading = reading;
  }

  // Check whether the new state is stable
  if (now - lastDebounceMs >= BUTTON_DEBOUNCE_MS) {

    if (reading != stableButtonState) {

      stableButtonState = reading;

      // Only act on the press, not the release
      if (stableButtonState == LOW) {

        if (mode == MODE_SD) {

          stopLogging();

        } else {

          startLogging();
        }
      }
    }
  }
}


// ==================================================
//                 SETUP
// ==================================================

void setup() {

  Serial.begin(SERIAL_BAUD);

  // External LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Check for accidentally overlapping pins
  if (!validatePins()) {

    Serial.println("Fix pin configuration.");

    while (true) {
      updateStatusLED();
    }
  }

  // Button connects digital pin to GND
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  lastButtonReading =
      digitalRead(BUTTON_PIN);

  stableButtonState = lastButtonReading;

  lastDebounceMs = millis();

  // Analog input configuration
  analogReadResolution(ADC_BITS);
  analogReadAveraging(ADC_AVERAGING);

  // LDS inputs
  for (int i = 0; i < 4; i++) {

    if (LDS_ENABLED[i]) {
      pinMode(LDS_PINS[i], INPUT);
    }
  }

  // Brake pressure inputs
  for (int i = 0; i < 2; i++) {

    if (BRAKE_ENABLED[i]) {
      pinMode(BRAKE_PINS[i], INPUT);
    }
  }

  // RPM interrupt inputs
  for (int i = 0; i < 4; i++) {

    if (RPM_ENABLED[i]) {

      pinMode(
          RPM_PINS[i],
          RPM_INPUT_MODE
      );

      attachInterrupt(
          digitalPinToInterrupt(RPM_PINS[i]),
          RPM_ISR[i],
          RPM_INTERRUPT_EDGE
      );
    }
  }

  previousMicros = micros();

  // Default to standby
  setMode(MODE_STANDBY);

  // Optional automatic startup recording
  if (START_WITH_SD) {
    startLogging();
  }

  printHelp();
}


// ==================================================
//                 MAIN LOOP
// ==================================================

void loop() {

  // Maintain RPM timeout handling in every mode
  expireOldRPMPulses();

  // Check physical button and Serial commands
  updateButton();
  handleCommands();

  // Extend timer continuously, including in standby
  uint64_t currentTime = getTimeUs();

  // Only acquire data while recording or printing
  if (mode != MODE_STANDBY) {

    if (currentTime >= nextSampleUs) {

      // Track missed sampling intervals
      uint64_t lateness =
          currentTime - nextSampleUs;

      uint32_t skipped =
          lateness / SAMPLE_PERIOD_US;

      missedSamples += skipped;

      // Maintain regular sampling schedule
      nextSampleUs +=
          ((uint64_t)skipped + 1) *
          SAMPLE_PERIOD_US;

      // Timestamp relative to current session
      uint64_t timestamp =
          currentTime - sessionStartUs;

      // Make first recorded timestamp exactly zero
      if (totalSamples == 0) {

        sessionStartUs = currentTime;
        nextSampleUs = currentTime + SAMPLE_PERIOD_US;
        timestamp = 0;
      }

      // Acquire all enabled sensors
      SensorData data;

      readSensors(data);

      bool outputSample =
          mode == MODE_SD ||
          totalSamples == 0 ||
          timestamp - lastSerialUs >= SERIAL_PERIOD_US;

      // Only format data when it needs to be output
      if (outputSample) {

        char line[256];

        int lineLength = createCSVRow(
            line,
            sizeof(line),
            timestamp,
            data
        );

        if (lineLength <= 0) {

          Serial.println("ERROR: CSV formatting failed.");

          stopLogging();

          return;
        }

        if (mode == MODE_SD) {

          // Add complete row to RAM buffer
          if (!appendToBuffer(line, lineLength)) {

            handleSDError();

            return;
          }

        } else if (mode == MODE_SERIAL) {

          Serial.print(line);

          lastSerialUs = timestamp;
        }
      }

      totalSamples++;
    }

    // Periodically write and flush SD buffer
    if (mode == MODE_SD) {

      if (millis() - lastFlushMs >= FLUSH_INTERVAL_MS) {

        if (!writeBuffer()) {

          handleSDError();

          return;
        }

        logFile.flush();

        lastFlushMs = millis();
      }
    }
  }

  // Non-blocking LED update
  updateStatusLED();
}
