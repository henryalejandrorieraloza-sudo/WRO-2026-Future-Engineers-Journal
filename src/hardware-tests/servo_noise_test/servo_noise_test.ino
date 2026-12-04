// servo_noise_test.ino
// FULL BENCH TEST WITH THE SERVO MOVING: motor + BMI160 gyro + LEFT TOF + servo (with its 470 uF).
// Checks that the servo no longer cuts the motor, resets the Nano or breaks the gyro / sensor.
//
// Phases (about 40 s), printed with a SUMMARY table at the end:
//   0 BASE        motor OFF, servo center              (reference)
//   1 MOTOR       motor 150, servo center
//   2 SMALL STEER motor 150, servo 105 <-> 135        (like the corrections on a straight)
//   3 FULL STEER  motor 150, servo 55 <-> 175         (like the corners, worst case)
//   4 SERVO ONLY  motor OFF, servo 55 <-> 175
//   5 END         motor OFF, servo center
//
// !!! Battery ON FIRST, then USB (or press RESET with the battery on).
// !!! REAR WHEELS IN THE AIR, servo CONNECTED, object 15-30 cm left of the car.
// Start: START (D10) or g + Enter. The gyro calibrates first: do NOT touch the car. Stop: s + Enter.
//
// Board: Arduino Nano | TB6612: PWMA D6, AIN1 D7, AIN2 D8 | Encoder C1 D3, C2 D2 | Servo D9 | START D10
// BMI160 0x69 (A4/A5) | TOF left: XSHUT A3 (0x29) | TOF right: XSHUT A2 held OFF | LED D13
// Libraries: VL53L1X by Pololu, Servo

#include <Wire.h>
#include <VL53L1X.h>
#include <Servo.h>
#include <EEPROM.h>
#include <avr/wdt.h>

// ================= SETTINGS =================
const int  RUN_PWM = 150;
const int  RAMP_STEP = 5;                 // PWM per 20 ms
const int  STEER_CENTER = 120;
const int  SMALL_A = 105, SMALL_B = 135;  // small corrections
const int  FULL_A = 55,  FULL_B = 175;    // corners (inside the mechanical limits 50-180)
const unsigned long SMALL_SWEEP_MS = 400;
const unsigned long FULL_SWEEP_MS  = 600;
const uint8_t BMI = 0x69;
const float GYRO_LSB_PER_DPS = 65.6;
const uint32_t TOF_BUDGET_US = 50000;
const uint16_t TOF_MAX_VALID_MM = 4000;
const long CUT_ENC_PER_S = 100;           // PWM on but encoder below this for CUT_MIN_MS = motor cut
const unsigned long CUT_MIN_MS = 300;
const unsigned long RAMP_IGNORE_MS = 700;
const int  PWMA_PIN = 6, AIN1_PIN = 7, AIN2_PIN = 8;
const int  ENC_C1_PIN = 3, ENC_C2_PIN = 2;
const int  SERVO_PIN = 9, START_BTN_PIN = 10, LED_PIN = 13;
const int  XSHUT_LEFT = A3, XSHUT_RIGHT = A2;
// ============================================

enum Sweep { S_CENTER, S_SMALL, S_FULL };
struct Phase { const char *name; unsigned long ms; int pwm; Sweep sweep; };
const Phase PHASES[] = {
  { "0 BASE       ", 5000,       0, S_CENTER },
  { "1 MOTOR      ", 8000, RUN_PWM, S_CENTER },
  { "2 SMALL STEER", 8000, RUN_PWM, S_SMALL  },
  { "3 FULL STEER ", 8000, RUN_PWM, S_FULL   },
  { "4 SERVO ONLY ", 5000,       0, S_FULL   },
  { "5 END        ", 5000,       0, S_CENTER },
};
const int NPH = sizeof(PHASES) / sizeof(PHASES[0]);

struct Stats {
  unsigned long gReads, gErr, gChip, gRestart, gFrozen;
  unsigned long tReads, tBad, tRestart, tMaxGap;
  unsigned int cuts, wrongSign;
  long encSum; unsigned int encN;
  int vccMin;
  float yawStart, yawEnd;
};
Stats st[NPH];

// ---- reset cause, read before the core clears it ----
uint8_t mcusrMirror __attribute__((section(".noinit")));
void getMcusr(void) __attribute__((naked)) __attribute__((section(".init3")));
void getMcusr(void) { mcusrMirror = MCUSR; MCUSR = 0; wdt_disable(); }

VL53L1X tof;
Servo steering;

bool running = false;
int  phase = 0;
unsigned long phaseStart = 0, lastRamp = 0, lastSweep = 0, lastPrint = 0, lastChip = 0, lastEncCalc = 0, lastVcc = 0, cutSince = 0;
int  pwmNow = 0, servoNow = STEER_CENTER, vccNow = 0;
bool sweepSide = false, inCut = false;
volatile long encCount = 0;
long lastEnc = 0, encPerSec = 0;
float biasDps = 0, yawDeg = 0, rateNow = 0;
unsigned long lastMicros = 0;
int  errInRow = 0, sameInRow = 0; int16_t lastRaw = 0x7FFF;
bool tofOk = false; int tofMm = -1; const char *tofTxt = "-"; unsigned long tofLastData = 0; int tofBadRow = 0;
char cmdBuf[8]; int cmdLen = 0;

// ---------------- basics ----------------
void encoderISR() { if (digitalRead(ENC_C2_PIN)) encCount++; else encCount--; }

void motor(int pwm) {
  pwm = constrain(pwm, 0, 255);
  digitalWrite(AIN1_PIN, pwm > 0 ? HIGH : LOW);
  digitalWrite(AIN2_PIN, LOW);
  analogWrite(PWMA_PIN, pwm);
  pwmNow = pwm;
}
void servoTo(int a) { a = constrain(a, 50, 180); if (a != servoNow) { steering.write(a); servoNow = a; } }

int readVccMv() {                          // Nano supply, internal 1.1 V reference
  ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);
  delay(2);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) {}
  uint16_t adc = ADCL; adc |= ADCH << 8;
  return adc ? (int)(1125300L / adc) : 0;
}

// ---------------- I2C / BMI160 ----------------
bool i2cTimedOut() { if (Wire.getWireTimeoutFlag()) { Wire.clearWireTimeoutFlag(); return true; } return false; }
bool bmiWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(BMI); Wire.write(reg); Wire.write(val);
  return Wire.endTransmission() == 0 && !i2cTimedOut();
}
bool bmiRead(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(BMI); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) { i2cTimedOut(); return false; }
  if (Wire.requestFrom(BMI, n) != n) { i2cTimedOut(); return false; }
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return !i2cTimedOut();
}
bool readGyroZ(int16_t &raw) { uint8_t b[2]; if (!bmiRead(0x10, b, 2)) return false; raw = (int16_t)((b[1] << 8) | b[0]); return true; }
bool bmiChipOk() { uint8_t id = 0; return bmiRead(0x00, &id, 1) && id == 0xD1; }
bool gyroNormal() { uint8_t s = 0; return bmiRead(0x03, &s, 1) && ((s >> 2) & 0x03) == 0x01; }

void busStart() { Wire.end(); Wire.begin(); Wire.setClock(100000); Wire.setWireTimeout(25000, true); }

bool bmiStart() {
  for (int attempt = 1; attempt <= 5; attempt++) {
    busStart(); delay(50);
    bmiWrite(0x7E, 0xB6); delay(100);       // soft reset
    bmiWrite(0x7E, 0x15); delay(100);       // gyro normal mode
    bmiWrite(0x43, 0x02); delay(50);        // +/-500 deg/s
    if (bmiChipOk() && gyroNormal()) return true;
  }
  return false;
}

bool calibrate() {
  long sum = 0; int n = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < 1000) { int16_t r; readGyroZ(r); delay(5); digitalWrite(LED_PIN, (millis() / 80) % 2); }
  for (int i = 0; i < 300; i++) { int16_t r; if (readGyroZ(r)) { sum += r; n++; } delay(5); digitalWrite(LED_PIN, (millis() / 80) % 2); }
  bool ok = (n >= 250);
  if (ok) biasDps = (sum / (float)n) / GYRO_LSB_PER_DPS;
  yawDeg = 0; lastMicros = micros();
  Serial.print(F("Gyro bias: ")); Serial.print(biasDps, 3);
  Serial.print(F(" deg/s (")); Serial.print(n); Serial.print(F("/300)"));
  Serial.println(ok ? F("") : F("  <-- CALIBRATION FAILED (battery on? gyro wiring?)"));
  digitalWrite(LED_PIN, HIGH);
  return ok;
}

void updateGyro() {
  Stats &s = st[phase];
  unsigned long now = micros();
  float dt = (now - lastMicros) / 1000000.0;
  lastMicros = now;
  int16_t raw;
  if (running) s.gReads++;
  if (readGyroZ(raw)) {
    rateNow = raw / GYRO_LSB_PER_DPS - biasDps;
    yawDeg += rateNow * dt;
    errInRow = 0;
    sameInRow = (raw == lastRaw) ? sameInRow + 1 : 0; lastRaw = raw;
    if (sameInRow >= 50) { if (running) s.gFrozen++; sameInRow = 0; errInRow = 20; }
  } else { if (running) s.gErr++; errInRow++; }
  if (millis() - lastChip >= 250) {
    lastChip = millis();
    if (!bmiChipOk() || !gyroNormal()) { if (running) s.gChip++; errInRow = 20; }
  }
  if (errInRow >= 20) {
    if (running) s.gRestart++;
    bool ok = bmiStart();
    Serial.print(F("!!! GYRO RESTART -> ")); Serial.println(ok ? F("OK") : F("FAILED"));
    errInRow = 0; lastMicros = micros();
  }
}

// ---------------- left TOF ----------------
bool tofStart() {
  pinMode(XSHUT_RIGHT, OUTPUT); digitalWrite(XSHUT_RIGHT, LOW);   // right sensor OFF
  pinMode(XSHUT_LEFT, OUTPUT);  digitalWrite(XSHUT_LEFT, LOW);
  delay(10);
  pinMode(XSHUT_LEFT, INPUT);                                     // released: ON (no 5 V on XSHUT)
  delay(10);
  tof.setAddress(0x29);
  tof.setTimeout(200);
  if (!tof.init()) { i2cTimedOut(); return false; }
  tof.setDistanceMode(VL53L1X::Long);
  tof.setMeasurementTimingBudget(TOF_BUDGET_US);
  tof.setROISize(16, 8);
  tof.startContinuous(TOF_BUDGET_US / 1000);
  tofLastData = millis(); tofBadRow = 0;
  return true;
}

void updateTof() {
  Stats &s = st[phase];
  unsigned long now = millis();
  if (tofOk && tof.dataReady()) {
    tof.read(false);
    if (i2cTimedOut()) { if (running) s.tBad++; tofBadRow++; tofTxt = "I2C TIMEOUT"; }
    else {
      unsigned long gap = now - tofLastData;
      if (running && gap > s.tMaxGap) s.tMaxGap = gap;
      tofLastData = now; if (running) s.tReads++;
      uint16_t v = tof.ranging_data.range_mm;
      VL53L1X::RangeStatus rs = tof.ranging_data.range_status;
      bool known = (rs == VL53L1X::RangeValid || rs == VL53L1X::WrapTargetFail ||
                    rs == VL53L1X::SignalFail || rs == VL53L1X::OutOfBoundsFail);
      if (v > TOF_MAX_VALID_MM || !known) { if (running) s.tBad++; tofBadRow++; tofTxt = "BAD"; }
      else { tofMm = v; tofBadRow = 0; tofTxt = (rs == VL53L1X::RangeValid) ? "ok" : "weak"; }
    }
  }
  if (now - tofLastData > 500 || tofBadRow >= 10) {
    if (running) s.tRestart++;
    tofOk = tofStart();
    Serial.print(F("!!! TOF RESTART -> ")); Serial.println(tofOk ? F("OK") : F("FAILED"));
    tofTxt = tofOk ? "restarted" : "NO DATA";
  }
}

// ---------------- test control ----------------
void beginPhase(int p) {
  phase = p; phaseStart = millis(); inCut = false; cutSince = 0;
  st[p] = Stats{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9999, yawDeg, yawDeg};
  Serial.print(F("\n>>> PHASE ")); Serial.println(PHASES[p].name);
}

void startTest() {
  Serial.println(F("Calibrating gyro: do NOT touch the car..."));
  delay(1000);
  calibrate();
  running = true;
  beginPhase(0);
}

void stopAll(const __FlashStringHelper *why) {
  running = false; motor(0); servoTo(STEER_CENTER);
  Serial.println(why);
}

void printSummary() {
  Serial.println(F("\n============================== SUMMARY =============================="));
  Serial.println(F("phase         | enc/s cuts wrong | gyro err chip rst frz drift | TOF reads bad rst gap | Vcc min"));
  for (int i = 0; i < NPH; i++) {
    Stats &s = st[i];
    char drift[8]; dtostrf(s.yawEnd - s.yawStart, 5, 1, drift);
    char line[130];
    snprintf(line, sizeof(line), "%s | %5ld %4u %5u | %7lu %4lu %3lu %3lu %s | %9lu %3lu %3lu %4lu | %4d",
             PHASES[i].name, s.encN ? s.encSum / (long)s.encN : 0L, s.cuts, s.wrongSign,
             s.gErr, s.gChip, s.gRestart, s.gFrozen, drift,
             s.tReads, s.tBad, s.tRestart, s.tMaxGap, s.vccMin == 9999 ? 0 : s.vccMin);
    Serial.println(line);
  }
  Serial.println(F("GOOD: in phases 2 and 3 (servo moving with the motor ON) everything is like phase 1:"));
  Serial.println(F("  cuts 0, wrong 0, gyro err/chip/rst/frz 0, drift under ~2 deg, TOF bad/rst 0, gap ~50-100 ms."));
  Serial.println(F("If anything rises ONLY in phases 2-4, the servo still disturbs the power rail."));
  Serial.println(F("A new BOOT line during the test = the Nano reset. Type g + Enter to repeat.\n"));
}

void runTest() {
  if (!running) return;
  const Phase &ph = PHASES[phase];
  unsigned long now = millis();
  unsigned long t = now - phaseStart;

  // motor with soft start, stop at once
  if (now - lastRamp >= 20) {
    lastRamp = now;
    if (ph.pwm == 0) motor(0);
    else if (pwmNow < ph.pwm) motor(min(pwmNow + RAMP_STEP, ph.pwm));
  }

  // servo
  if (ph.sweep == S_CENTER) servoTo(STEER_CENTER);
  else {
    unsigned long period = (ph.sweep == S_SMALL) ? SMALL_SWEEP_MS : FULL_SWEEP_MS;
    if (now - lastSweep >= period) {
      lastSweep = now; sweepSide = !sweepSide;
      if (ph.sweep == S_SMALL) servoTo(sweepSide ? SMALL_A : SMALL_B);
      else                     servoTo(sweepSide ? FULL_A : FULL_B);
    }
  }

  if (t >= ph.ms) {
    st[phase].yawEnd = yawDeg;
    if (phase + 1 < NPH) beginPhase(phase + 1);
    else { stopAll(F(">>> TEST FINISHED")); printSummary(); }
  }
}

void readCommands() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (cmdLen == 1 && (cmdBuf[0] == 's' || cmdBuf[0] == 'S')) stopAll(F("!!! STOPPED (s)"));
      if (cmdLen == 1 && (cmdBuf[0] == 'g' || cmdBuf[0] == 'G') && !running) startTest();
      cmdLen = 0;
    } else if (cmdLen < 7) cmdBuf[cmdLen++] = c;
    else cmdLen = 0;
  }
}

void setup() {
  pinMode(PWMA_PIN, OUTPUT); pinMode(AIN1_PIN, OUTPUT); pinMode(AIN2_PIN, OUTPUT);
  motor(0);
  pinMode(START_BTN_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  pinMode(ENC_C1_PIN, INPUT_PULLUP); pinMode(ENC_C2_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_C1_PIN), encoderISR, RISING);
  steering.attach(SERVO_PIN); steering.write(STEER_CENTER);   // the servo always has a signal

  Serial.begin(115200);
  delay(500);                                                  // let the 5 V rail and sensors power up
  uint16_t boots; EEPROM.get(0, boots); if (boots == 0xFFFF) boots = 0; boots++; EEPROM.put(0, boots);
  Serial.println(F("\nBOOT - SERVO NOISE TEST (motor + gyro + left TOF + servo moving)"));
  Serial.print(F("Boot number: ")); Serial.print(boots);
  Serial.print(F(" | reset cause: "));
  if (mcusrMirror & _BV(BORF)) Serial.print(F("BROWN-OUT "));
  if (mcusrMirror & _BV(PORF)) Serial.print(F("POWER-ON "));
  if (mcusrMirror & _BV(EXTRF)) Serial.print(F("RESET/USB "));
  if (mcusrMirror & _BV(WDRF)) Serial.print(F("WATCHDOG "));
  Serial.println();

  bool gyroOk = bmiStart();
  tofOk = tofStart();
  Serial.println(gyroOk ? F("BMI160 OK (measuring)") : F("WARNING: BMI160 not ready. Is the battery ON?"));
  Serial.println(tofOk ? F("LEFT TOF OK (0x29)") : F("WARNING: LEFT TOF not found. Is the battery ON?"));
  lastMicros = micros();
  Serial.println(F("Ready. Wheels in the air. Press START or type g + Enter."));
  digitalWrite(LED_PIN, HIGH);
}

void loop() {
  readCommands();
  if (!running && digitalRead(START_BTN_PIN) == LOW) {
    delay(30);
    if (digitalRead(START_BTN_PIN) == LOW) { while (digitalRead(START_BTN_PIN) == LOW) delay(5); startTest(); }
  }

  updateGyro();
  updateTof();
  runTest();

  unsigned long now = millis();
  if (now - lastVcc >= 20) {
    lastVcc = now; vccNow = readVccMv();
    if (running && vccNow < st[phase].vccMin) st[phase].vccMin = vccNow;
  }

  if (now - lastEncCalc >= 100) {
    noInterrupts(); long c = encCount; interrupts();
    encPerSec = (c - lastEnc) * 1000L / (long)(now - lastEncCalc);
    lastEnc = c; lastEncCalc = now;
    if (running) {
      Stats &s = st[phase];
      int p = PHASES[phase].pwm;
      if (p > 0 && now - phaseStart > RAMP_IGNORE_MS) {
        s.encSum += encPerSec; s.encN++;
        if (encPerSec < -300) s.wrongSign++;
        bool slow = labs(encPerSec) < CUT_ENC_PER_S;
        if (slow && !inCut) { if (cutSince == 0) cutSince = now; if (now - cutSince >= CUT_MIN_MS) { inCut = true; s.cuts++; } }
        if (!slow) { cutSince = 0; inCut = false; }
      } else { cutSince = 0; inCut = false; }
    }
  }

  if (now - lastPrint >= 200) {
    lastPrint = now;
    Serial.print(running ? PHASES[phase].name : "IDLE         ");
    Serial.print(F("\tpwm "));   Serial.print(pwmNow);
    Serial.print(F("\tservo ")); Serial.print(servoNow);
    Serial.print(F("\tenc/s ")); Serial.print(encPerSec);
    Serial.print(F("\tyaw "));   Serial.print(yawDeg, 1);
    Serial.print(F("\tL "));     Serial.print(tofMm); Serial.print(' '); Serial.print(tofTxt);
    Serial.print(F("\tVcc "));   Serial.print(vccNow);
    if (running && inCut) Serial.print(F("\t<-- MOTOR CUT"));
    if (running && pwmNow > 0 && encPerSec < -300) Serial.print(F("\t<-- WRONG SIGN"));
    Serial.println();
  }
}
