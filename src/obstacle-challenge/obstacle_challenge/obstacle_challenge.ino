// =====================================================================
// OBSTACLE CHALLENGE - Nano driver (v2, 4 Dec 2026): laps + pillar dodging (compact version of the team's open_challenge_pilares_frontal.ino, same behaviour)
// START: calibrates the gyroscope -> leaves the parking lot -> laps with pillar dodging.
// - Pillars (camera): map of the straight from odometry + gyroscope; smooth dodge by pure pursuit.
// - Window on each straight: inside it pillars are recorded and lines are IGNORED; outside it, a line = corner.
// - Corner: line -> pre-turn holding the straight's heading by gyroscope -> brake at the front ToF -> 90-degree turn in reverse -> back up.
// - Only stop: when the line of corner STOP_CORNER (4*LAPS + 1) is seen.
// Camera (obstacle_camera v4.19), 14 fields:
//   $color,x,bottom,correct,blueFound,blueRow,seq,width,distCm,latCm,orangeFound,orangeRow,blueCenterRow,orangeCenterRow
// Wiring: camera TX GPIO43 -> D0 | encoder C1 D3, C2 D2 | servo D9 | START D10 | LED D13
//   TB6612: PWMA D6, AIN1 D7, AIN2 D8 | BMI160 0x69 (A4/A5) | ToF XSHUT left A3, right A2, front A1, rear A0
// Libraries: VL53L1X (Pololu), Servo
// UPLOAD: battery on first; hold RESET of the camera and of the Nano during the upload (the camera uses D0).
// NO safety stops: in an emergency, disconnect the battery.
// STALL (section 8): if the motor is on and the encoder gives no pulses for 500 ms -> stop, back up UNSTICK_BACK_CM and go on.
// =====================================================================

#include <Wire.h>
#include <VL53L1X.h>
#include <Servo.h>

#define LOG_STATUS 1   // 1 = status line and CALIB on Serial (for tuning on the track); 0 = without them (saves flash for the race)

struct MapPillar { bool used; float x, y; int color, hits; };   // x forward, y to the left (cm); color 1 red, 2 green

// ---------------- 1. RUN AND CORNERS ----------------
const int   LAPS = 3;
const int   STOP_CORNER = 4 * LAPS + 1;          // stop when the line of this corner is seen (13 = 12 turns + line 13)
const int   RUN_PWM = 45, TURN_PWM = 70, REVERSE_PWM = 70;
const float FRONT_TURN_CM = 15.0;                // after the line, brake when the front ToF reads this (cm)
const unsigned long MAX_PRE_TURN_MS = 1500;      // maximum time before turning (safety net)
const float BRAKE_S = 0.5;                       // braking with the wheels straight before turning (s)
const float REAR_STOP_CM = 45.0;                 // back up until the rear ToF reads this (cm)
const float REVERSE_CM = 30.0;                   // fallback without a rear ToF: back up this far (cm)
const unsigned long MAX_REVERSE_MS = 3000;
const float LINE_WAIT_S = 0.75;                  // fallback without a front ToF: drive this long after the line
const int   LINE_TRIGGER_ROW = 70;               // line = corner when its lowest row reaches this row
const int   LINE_CLEAR_READINGS = 3;             // pictures without a line before another corner can be counted
const float IGNORE_AFTER_TURN_CM = 60;           // after a turn, no other line is counted before this distance
const float MIN_DRIVE_CM = 10;                   // no corner in the first cm after START
const float TURN_PREDICT_S = 0.12;               // ends the turn early (rate x this)
const unsigned long MAX_TURN_MS = 4000;
const int   SAFE_WALL_MM = 200;                   // wall closer than this: steer fully away
// pre-turn (line seen -> gyro heading of the straight, brake at the front ToF)
const float PRE_LAT_MAX_DEG = 6.0;               // was 15: the pre-turn centring barely tilts the heading (0 = no centring)
const float PRE_STRAIGHTEN_CM = 20.0;            // at FRONT_TURN_CM + this from the wall ahead, stop centring and straighten
const int   FRONT_VERY_CLOSE_MM = 80;            // front closer than this: brake NOW even if not aligned
const float PRE_ALIGN_DEG = 3.0, PRE_RATE_DPS = 10.0;   // parallel by gyroscope: heading error and slow turn rate
const float PRE_KD = 0.15;                       // damping of the turn toward the heading in the pre-turn
const float PRE_SAFE_DEG = 8.0;                  // side wall very close in the pre-turn: gentle tilt, not 40 degrees

// ---------------- 2. FRONT SENSOR ----------------
const int      FRONT_OFFSET_MM = 0;              // calibrate: (measured - real distance), mm
const uint32_t FRONT_BUDGET_US = 33000;
const uint8_t  FRONT_ROI = 6;                    // narrow cone: only the wall ahead
const unsigned long FRONT_FRESH_MS = 120;        // a reading older than this is not used

// ---------------- 3. PARKING EXIT ----------------
const float PARK_FIRST_ANGLE_DEG = 45.0, PARK_RETURN_TOL_DEG = 1.0;
const long  PARK_STRAIGHT_TICKS = 1;
const unsigned long PARK_PAUSE_MS = 500, PARK_TURN_TIMEOUT_MS = 5000, PARK_STALL_MS = 1500;
const int   PARK_DRIVE_PWM = 90, PARK_REVERSE_PWM = 90, PARK_REVERSE_SLOW_PWM = 75;
const long  PARK_REVERSE_TICKS = 1200;           // fallback without a rear ToF
const long  PARK_REVERSE_MAX_TICKS = 2400;       // limit of the back-up (~112 cm)
const float PARK_KP_HEAD = 2.5, PARK_KD_HEAD = 0.03, PARK_MAX_STEER = 70.0;
const float PARK_REAR_STOP_CM = 60.0;            // back up until the rear ToF reads this (cm)
const float PARK_REAR_SLOW_CM = 20.0;            // near the stop point the speed is lowered

// ---------------- 4. PILLAR DODGING ----------------
const float PIL_PILLAR_CM = 5.0;                 // pillar width
const float PIL_TARGET_CM = 13.5;                // pillar centre <-> car centre when passing
const float PIL_MAX_AIM_DEG = 80.0;              // maximum heading while dodging
const float PIL_LOOK_MIN_CM = 20.0, PIL_LOOK_MAX_CM = 40.0;   // look-ahead distance (pure pursuit)
const float PIL_ARRIVE_BEFORE_CM = 30.0;         // be on the safe side this far before the face of the pillar
const float PIL_RETURN_AFTER_CM = 5.0;          // pillar is free when the camera has passed it by this much
const int   PIL_MIN_HITS = 1;                    // detections before dodging
const float PIL_SAME_CM = 15.0;                  // a detection this close to a stored pillar = the same pillar
const float PIL_BLEND = 0.3, PIL_BLEND_NEAR = 0.5, PIL_NEAR_CM = 35.0;   // weight of each measurement (far / near)
const float PIL_MAX_SIDE_CM = 60.0;              // detections farther to the side are ignored
const float PIL_KD_DODGE = 0.10;                 // damping of the turn while dodging
const float LAT_SLEW_DPS = 120.0;                 // the requested heading changes at most this much per second
const float KP_DODGE = 3.0;                      // steering gain ONLY while dodging (before it used KP_HEAD = 2.0)
const float LAT_SLEW_DODGE_DPS = 300.0;          // while dodging, the requested heading changes faster (was 120)
const float PIL_BACK_CM = 40.0, PIL_BACK_MAX_DEG = 20.0;   // smooth return to the centre after a pillar
const float PIL_WINDOW_CM = 120.0, PIL_WINDOW_FIRST_CM = 75.0;   // window of the straight (pillars yes, lines no)

// ---------------- 5. CONTROL (heading and lane in the CENTRE of the corridor) ----------------
const float KP_HEAD = 2.0, KI_HEAD = 4.0, I_MAX = 25;
const float K_LAT = 0.25, KI_LAT = 0.02, LAT_I_MAX = 8, LAT_MAX_DEG = 40;
const int   SIDE_MAX_MM = 1200;                  // a side reading larger than this is not a wall
const int   ARM_WALL_MM = 900, ARM_READINGS = 5; // a wall is learned if it is closer than this for N readings in a row

// ---------------- 6. CAR CONSTANTS ----------------
const bool  MOTOR_REVERSED = true, ENCODER_REVERSED = true;
const int   YAW_SIGN = 1;                        // +1: turning left increases the yaw
const float GYRO_SCALE = 1.007;
const int   STEER_CENTER = 85, STEER_RANGE = 80, STEER_LEFT_MAX = STEER_CENTER - STEER_RANGE, STEER_RIGHT_MAX = STEER_CENTER + STEER_RANGE;
const int   RAMP_STEP = 5;
const float TICKS_PER_CM = 21.5;
const uint8_t BMI = 0x69;
const float GYRO_LSB_PER_DPS = 65.6;
const uint32_t TOF_BUDGET_US = 50000;
const int PWMA_PIN = 6, AIN1_PIN = 7, AIN2_PIN = 8, ENC_C1_PIN = 3, ENC_C2_PIN = 2;
const int SERVO_PIN = 9, START_BTN_PIN = 10, LED_PIN = 13;
const int XSHUT_LEFT = A3, XSHUT_RIGHT = A2, XSHUT_FRONT = A1, XSHUT_REAR = A0;
const uint8_t ADDR_LEFT = 0x2A, ADDR_RIGHT = 0x2B, ADDR_REAR = 0x2C, ADDR_FRONT = 0x2D;
// ---------------- 7. CAMERA LINK AND DEBUG ----------------
const int CAM_MIN_FIELDS = 14, CAM_MAX_FIELDS = 15;   // camera v4.19 sends 14; v4.20 adds the age of the picture (ms)
const long CAM_DEFAULT_AGE_MS = 100;            // assumed age if the camera does not send it (v4.19)
const long CAM_LINK_MS = 5;                     // transmission time of one line (~50 bytes at 115200)
const long CAM_MAX_AGE_MS = 400;                // a pillar from a picture older than this is not used
const int  POSE_N = 16;                         // history of car positions (one every >= 20 ms -> >= 320 ms; 256 bytes of RAM)
const unsigned long STATUS_EVERY_MS = 300;      // status line on USB (was 100): printing less leaves the loop free
const unsigned long TOF_RETRY_MS = 3000;        // restart the ToF at most every this long (it was every 500 ms: it blocked the loop)

// ---------------- 8. SAFETY: STALL (motor on, no encoder pulses) ----------------
const unsigned long UNSTICK_STALL_MS = 500;      // motor on and no pulses for this long -> stuck (hit something)
const unsigned long UNSTICK_PAUSE_MS = 300;      // stopped before backing up
const float UNSTICK_BACK_CM = 50.0;              // back-up after the stall (cm)
const unsigned long UNSTICK_MAX_MS = 3000;       // limit of the back-up (same as MAX_REVERSE_MS)

// ---------------- types and state ----------------
struct Side {
  VL53L1X dev; int xshut; uint8_t addr;
  int mm = -1; bool fresh = false; unsigned long lastData = 0;
  float normal = -1; int nearCount = 0;
};
enum State { WAIT, PARK, STRAIGHT, PRE_TURN, BRAKE, TURN, REVERSE, DONE, UNSTICK };
const char *STATE_NAME[] = { "WAIT", "PARK", "STRAIGHT", "PRE_TURN", "BRAKE", "TURN", "REVERSE", "DONE", "UNSTICK" };
enum ParkStage { PK_WAIT_SIDES, PK_FIRST_TURN, PK_DRIVE_STRAIGHT, PK_RETURN_TURN, PK_PAUSE, PK_REVERSING };
const char *PARK_NAME[] = { "ESPERA", "GIRO1", "RECTO", "CONTRA", "PAUSA", "RETRO" };

Side tofs[2], rearTof, frontTof;                 // tofs[0] = left, tofs[1] = right
bool tofOk = false, rearOk = false, frontOk = false;
int  frontHist[3] = {0, 0, 0}; uint8_t frontIdx = 0, frontN = 0;
Servo steering;
State state = WAIT;
volatile long encRaw = 0;
int   pwmNow = 0, pwmTarget = 0, servoNow = STEER_CENTER;
float biasDps = 0, yawDeg = 0, rateDps = 0;
unsigned long lastMicros = 0, lastRamp = 0, lastPrint = 0, phaseStart = 0, doneAt = 0, lastCtrl = 0, runStart = 0;
bool  finalPrinted = true, driveBack = false;
float iTerm = 0, latDeg = 0, latI = 0, heading = 0, turnEndCm = 0, revStartOdo = 0;
int   dir = 0, corners = 0;
State unstickReturn = STRAIGHT;                  // state to return to after backing up
uint8_t unstickPhase = 0;                        // 0 = stopped, 1 = backing up
float unstickStartOdo = 0;
long  encLastSeen = 0;
unsigned long encLastChangeMs = 0;               // last time the encoder changed (or the motor was off)

// camera
bool  camFresh = false, blueFound = false, orangeFound = false, lineArmed = true;
int   blueRow = -1, orangeRow = -1, lineClear = 0;
int   camPillarColor = 0, camPillarDist = -1, camPillarLat = 0;
char  camBuf[96]; uint8_t camLen = 0;
unsigned long camShotMs = 0, mapResetMs = 0, lastTofRetry = 0;   // time of the picture of the last message / of the last new map
long  camLastSeq = -1, camLost = 0;              // lost messages (gaps in the picture number)

// map of the straight
MapPillar pCur = {false, 0, 0, 0, 0}, pNext = {false, 0, 0, 0, 0};   // pillar being dodged / one farther away
float carX = 0, carY = 0, mapLastOdo = 0, backUntilX = -1;
float corridorHalfMm = -1;                       // half width of the corridor on this straight (mm), measured with both walls
struct Pose { unsigned long t; float x, y, yaw; };
Pose poses[POSE_N]; uint8_t poseHead = 0, poseCount = 0;   // where the car was a moment ago
bool  pillarWinPrinted = false, lineWinPrinted = false;

// parking exit
ParkStage parkStage = PK_WAIT_SIDES;
int   parkReturnSteer = STEER_CENTER;
long  parkStraightStart = 0, parkRevStart = 0, parkLastCount = 0;
unsigned long parkStageMs = 0, parkLastPulseMs = 0;

void kv(const __FlashStringHelper *k, long v) { Serial.print(k); Serial.print(v); }   // "text" + number (less code per line)

// ---------------- camera ----------------
int parseCam(const char *s, long *v) {           // "$v0,...": how many numbers (14 or 15); 0 if the line is broken
  if (*s != '$') return 0;
  s++;
  for (int i = 0; i < CAM_MAX_FIELDS; i++) {
    bool neg = (*s == '-');                      // signed integer (smaller than strtol)
    if (neg) s++;
    if (*s < '0' || *s > '9') return 0;
    long n = 0;
    while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    v[i] = neg ? -n : n;
    if (*s != ',') return (*s == 0 && i + 1 >= CAM_MIN_FIELDS) ? i + 1 : 0;
    s++;
  }
  return 0;                                      // too many fields: broken line
}
void readCamera() {                              // reads what has arrived (never waits)
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      camBuf[camLen] = 0;
      long v[CAM_MAX_FIELDS];
      int n = parseCam(camBuf, v);
      if (n) {
        blueFound = (v[4] == 1);   blueRow = (int)v[5];
        orangeFound = (v[10] == 1); orangeRow = (int)v[11];
        camPillarColor = (int)v[0]; camPillarDist = (int)v[8]; camPillarLat = (int)v[9];
        long age = (n >= 15) ? constrain(v[14], 0L, 2000L) : CAM_DEFAULT_AGE_MS;
        camShotMs = millis() - age - CAM_LINK_MS;   // when the picture was taken, on the Nano's clock
        if (camLastSeq >= 0 && v[6] > camLastSeq + 1) camLost += v[6] - camLastSeq - 1;
        camLastSeq = v[6];
        camFresh = true;
      }
      camLen = 0;
    } else if (c != '\r') {
      if (camLen < sizeof(camBuf) - 1) camBuf[camLen++] = c;
      else camLen = 0;
    }
  }
}

// ---------------- motor / encoder / servo ----------------
void encoderISR() { if (digitalRead(ENC_C2_PIN)) encRaw++; else encRaw--; }
long readEncRaw() { noInterrupts(); long c = encRaw; interrupts(); return c; }
float odoCm() { long c = readEncRaw(); return (ENCODER_REVERSED ? -c : c) / TICKS_PER_CM; }
void motorOut(int pwm) {
  pwm = constrain(pwm, 0, 255);
  bool a = pwm > 0, b = false;
  if (MOTOR_REVERSED) { b = a; a = false; }
  if (driveBack) { bool t = a; a = b; b = t; }
  digitalWrite(AIN1_PIN, a ? HIGH : LOW); digitalWrite(AIN2_PIN, b ? HIGH : LOW);
  analogWrite(PWMA_PIN, pwm); pwmNow = pwm;
}
void brake() { digitalWrite(AIN1_PIN, HIGH); digitalWrite(AIN2_PIN, HIGH); analogWrite(PWMA_PIN, 255); pwmNow = 0; pwmTarget = 0; }
void servoTo(int a) { a = constrain(a, STEER_LEFT_MAX, STEER_RIGHT_MAX); if (a != servoNow) { steering.write(a); servoNow = a; } }

// ---------------- BMI160 ----------------
bool i2cTimedOut() { if (Wire.getWireTimeoutFlag()) { Wire.clearWireTimeoutFlag(); return true; } return false; }
bool bmiWrite(uint8_t reg, uint8_t val) { Wire.beginTransmission(BMI); Wire.write(reg); Wire.write(val); return Wire.endTransmission() == 0 && !i2cTimedOut(); }
bool bmiRead(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(BMI); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) { i2cTimedOut(); return false; }
  if (Wire.requestFrom(BMI, n) != n) { i2cTimedOut(); return false; }
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return !i2cTimedOut();
}
bool readGyroZ(int16_t &raw) { uint8_t b[2]; if (!bmiRead(0x10, b, 2)) return false; raw = (int16_t)((b[1] << 8) | b[0]); return true; }
bool bmiStart() {
  for (int i = 0; i < 5; i++) {
    bmiWrite(0x7E, 0xB6); delay(100);
    bmiWrite(0x7E, 0x15); delay(100);
    bmiWrite(0x43, 0x02); delay(50);
    uint8_t id = 0, st = 0;
    if (bmiRead(0x00, &id, 1) && id == 0xD1 && bmiRead(0x03, &st, 1) && ((st >> 2) & 3) == 1) return true;
  }
  return false;
}
void calibrate() {
  long sum = 0; int n = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < 700) { int16_t r; readGyroZ(r); delay(5); }
  for (int i = 0; i < 300; i++) {
    int16_t r;
    if (readGyroZ(r)) { sum += r; n++; }
    delay(5);
    digitalWrite(LED_PIN, (millis() / 80) % 2);
  }
  if (n >= 250) biasDps = (sum / (float)n) / GYRO_LSB_PER_DPS;
  yawDeg = 0; lastMicros = micros();
  Serial.print(F("Gyro bias ")); Serial.print(biasDps, 3); Serial.print(F(" (")); Serial.print(n); Serial.println(F("/300)"));
  digitalWrite(LED_PIN, HIGH);
}
void updateGyro() {
  unsigned long now = micros(); float dt = (now - lastMicros) / 1000000.0; lastMicros = now;
  int16_t raw;
  if (readGyroZ(raw)) { rateDps = YAW_SIGN * GYRO_SCALE * (raw / GYRO_LSB_PER_DPS - biasDps); yawDeg += rateDps * dt; }
}

// ---------------- ToF ----------------
bool startOne(Side &t) {
  pinMode(t.xshut, INPUT); delay(10);
  t.dev.setAddress(0x29); t.dev.setTimeout(200);
  if (!t.dev.init()) { i2cTimedOut(); return false; }
  t.dev.setAddress(t.addr);
  t.dev.setDistanceMode(VL53L1X::Long);
  t.dev.setMeasurementTimingBudget(TOF_BUDGET_US);
  t.dev.setROISize(16, 8);
  t.dev.startContinuous(TOF_BUDGET_US / 1000);
  t.lastData = millis();
  return true;
}
void setupFront() {                              // front: Short mode and a narrow cone (more precise at short range)
  frontTof.dev.stopContinuous();
  frontTof.dev.setDistanceMode(VL53L1X::Short);
  frontTof.dev.setMeasurementTimingBudget(FRONT_BUDGET_US);
  frontTof.dev.setROISize(FRONT_ROI, FRONT_ROI);
  frontTof.dev.startContinuous(FRONT_BUDGET_US / 1000);
  frontN = 0; frontIdx = 0; frontTof.mm = -1; frontTof.lastData = 0;
}
bool tofStart() {
  pinMode(XSHUT_FRONT, OUTPUT); digitalWrite(XSHUT_FRONT, LOW);
  pinMode(XSHUT_REAR,  OUTPUT); digitalWrite(XSHUT_REAR,  LOW);
  for (int i = 0; i < 2; i++) { pinMode(tofs[i].xshut, OUTPUT); digitalWrite(tofs[i].xshut, LOW); }
  delay(10);
  bool a = startOne(tofs[0]), b = startOne(tofs[1]);
  rearOk  = startOne(rearTof);
  frontOk = startOne(frontTof);
  if (frontOk) setupFront();
  return a && b;
}
bool tofRead(Side &t) {                          // new reading -> t.mm (4000 = nothing in sight)
  if (!t.dev.dataReady()) return false;
  t.dev.read(false);
  if (i2cTimedOut()) return false;
  uint16_t v = t.dev.ranging_data.range_mm;
  t.mm = (v > 0 && v < 4000) ? v : 4000;
  t.lastData = millis();
  return true;
}
int median3(int a, int b, int c) { return max(min(a, b), min(max(a, b), c)); }
void updateTof() {
  bool restart = false;
  for (int i = 0; i < 2; i++) {
    tofs[i].fresh = tofOk && tofRead(tofs[i]);
    if (millis() - tofs[i].lastData > 500) restart = true;
  }
  if (rearOk) tofRead(rearTof);
  // front: only VALID readings, with offset and a median of 3 (if not valid, lastData does not move)
  frontTof.fresh = false;
  if (frontOk && frontTof.dev.dataReady()) {
    frontTof.dev.read(false);
    uint16_t v = frontTof.dev.ranging_data.range_mm;
    if (!i2cTimedOut() && frontTof.dev.ranging_data.range_status == VL53L1X::RangeValid && v > 0 && v < 4000) {
      frontHist[frontIdx] = max((int)v - FRONT_OFFSET_MM, 1);
      frontIdx = (frontIdx + 1) % 3;
      if (frontN < 3) frontN++;
      frontTof.mm = (frontN < 3) ? frontHist[(frontIdx + 2) % 3] : median3(frontHist[0], frontHist[1], frontHist[2]);
      frontTof.fresh = true; frontTof.lastData = millis();
    }
  }
  if (restart && millis() - lastTofRetry >= TOF_RETRY_MS) {   // a restart blocks the loop: no more than once every TOF_RETRY_MS
    lastTofRetry = millis();
    tofOk = tofStart();
    Serial.print(F("!!! TOF RESTART -> ")); Serial.println(tofOk ? F("OK") : F("FAILED"));
    tofs[0].lastData = tofs[1].lastData = millis();
  }
}

// ---------------- map of the straight ----------------
float localYaw() { return yawDeg - heading; }    // heading relative to the straight
void mapReset() {                                // car at (0,0), no pillars
  carX = carY = 0; mapLastOdo = odoCm();
  pCur.used = pNext.used = false;
  backUntilX = -1; pillarWinPrinted = lineWinPrinted = false;
  corridorHalfMm = -1;                           // the corridor width is measured again on every straight
  poseCount = 0; mapResetMs = millis();          // the old positions belong to another map
}
void poseSave() {                                // stores where the car is (at most every 20 ms)
  unsigned long now = millis();
  if (poseCount && now - poses[(poseHead + POSE_N - 1) % POSE_N].t < 20) return;
  poses[poseHead] = Pose{now, carX, carY, yawDeg};
  poseHead = (poseHead + 1) % POSE_N;
  if (poseCount < POSE_N) poseCount++;
}
void poseAt(unsigned long t, float &x, float &y, float &yaw) {   // where the car was at time t
  x = carX; y = carY; yaw = yawDeg;
  for (int k = 1; k <= poseCount; k++) {         // from the newest to the oldest: the first one taken before t
    const Pose &p = poses[(poseHead + POSE_N - k) % POSE_N];
    x = p.x; y = p.y; yaw = p.yaw;
    if ((long)(t - p.t) >= 0) return;
  }
}
void mapUpdate(float yawBefore) {                // moves the car with the encoder and the mean heading
  float o = odoCm(), ds = o - mapLastOdo;
  mapLastOdo = o;
  float h = radians(0.5f * (yawBefore + yawDeg) - heading);
  carX += ds * cos(h); carY += ds * sin(h);
}
void relativeToCar(float px, float py, float &fwd, float &left) {   // map point seen from the car
  float h = radians(localYaw()), dx = px - carX, dy = py - carY;
  fwd  =  dx * cos(h) + dy * sin(h);
  left = -dx * sin(h) + dy * cos(h);
}
float goalFor(int color, float pillarY) {        // red: pass on the right; green: pass on the left (never move closer)
  return color == 1 ? min(carY, pillarY - PIL_TARGET_CM) : max(carY, pillarY + PIL_TARGET_CM);
}
float pillarWindowCm() { return corners == 0 ? PIL_WINDOW_FIRST_CM : PIL_WINDOW_CM; }
bool lineIgnoreActive() { return carX < pillarWindowCm(); }   // inside the window the lines do not start a turn

void onPillarMessage() {                         // puts the pillar of the last message on the map
  if (camPillarColor == 0 || camPillarDist <= 0 || fabs((float)camPillarLat) > PIL_MAX_SIDE_CM) return;
  if (carX >= pillarWindowCm()) {                // past the window: pillars are ignored until the next turn
    if (!pillarWinPrinted) {
      pillarWinPrinted = true;
      Serial.print(F(">> VENTANA DE PILARES CERRADA a ")); Serial.print(carX, 1); Serial.println(F(" cm"));
    }
    return;
  }
  float fwd = camPillarDist + PIL_PILLAR_CM / 2, left = -camPillarLat;   // camera: + = right; map: + = left
  // the picture was taken a moment ago: the pillar is placed from where the car WAS, not from where it is now
  if ((long)(camShotMs - mapResetMs) < 0 || millis() - camShotMs > CAM_MAX_AGE_MS) return;   // picture from before the turn, or too old
  float sx, sy, syaw;
  poseAt(camShotMs, sx, sy, syaw);
  float h = radians(syaw - heading);
  float px = sx + fwd * cos(h) - left * sin(h), py = sy + fwd * sin(h) + left * cos(h);
  MapPillar *slots[2] = { &pCur, &pNext };
  for (int i = 0; i < 2; i++) {                  // already stored? -> refine it (a close measurement counts more)
    MapPillar *p = slots[i];
    float dx = p->x - px, dy = p->y - py;        // squared distance (no hypot)
    if (p->used && p->color == camPillarColor && dx * dx + dy * dy < PIL_SAME_CM * PIL_SAME_CM) {
      float w = (fwd < PIL_NEAR_CM) ? PIL_BLEND_NEAR : PIL_BLEND;
      p->x += w * (px - p->x); p->y += w * (py - p->y); p->hits++;
      return;
    }
  }
  MapPillar fresh = {true, px, py, camPillarColor, 1};
  if (!pCur.used || pCur.hits < PIL_MIN_HITS) {  // a pillar seen only once and not confirmed was noise
    pCur = fresh;
    Serial.print(F(">> PILAR ")); Serial.println(camPillarColor == 1 ? F("ROJO") : F("VERDE"));
  } else if (px > pCur.x + PIL_SAME_CM) pNext = fresh;   // farther away: for later
}

float pillarAim(bool &active) {                  // heading (degrees, relative to the straight) to dodge
  active = false;
  float fwd = 0, left = 0;
  if (pCur.used) {
    relativeToCar(pCur.x, pCur.y, fwd, left);
    if (fwd < -PIL_RETURN_AFTER_CM) {            // the whole car has passed the pillar
      Serial.println(F(">> PILAR LIBRE -> regreso suave al centro"));
      pCur = pNext; pNext.used = false;
      latI = 0; backUntilX = carX + PIL_BACK_CM;
      if (pCur.used) relativeToCar(pCur.x, pCur.y, fwd, left);
    }
  }
  if (!pCur.used || pCur.hits < PIL_MIN_HITS) return 0;
  // in front of the pillar: aim at it; beside it: at the next confirmed one, or stay on the safe side of the current one
  bool beside = fwd < 0;
  const MapPillar *target = (beside && pNext.used && pNext.hits >= PIL_MIN_HITS) ? &pNext : &pCur;
  float goalY = goalFor(target->color, target->y);
  if (beside) goalY = (pCur.color == 1) ? min(goalY, carY) : max(goalY, carY);   // never toward the pillar beside the car
  float toArrive = (target->x - PIL_PILLAR_CM / 2) - carX - PIL_ARRIVE_BEFORE_CM;
  float h = degrees(atan2(goalY - carY, constrain(toArrive, PIL_LOOK_MIN_CM, PIL_LOOK_MAX_CM)));
  active = true;
  return constrain(h, -PIL_MAX_AIM_DEG, PIL_MAX_AIM_DEG);
}

// ---------------- start and parking exit ----------------
void finish(const __FlashStringHelper *why) {    // the only stop
  brake(); servoTo(STEER_CENTER); state = DONE; doneAt = millis(); finalPrinted = false;
  Serial.print(F(">>> ")); Serial.print(why);
  Serial.print(F(" | yaw ")); Serial.print(yawDeg, 1);
  Serial.print(F(" | odo ")); Serial.print(odoCm(), 1); Serial.println(F(" cm"));
}

void beginRun() {                                // starts the laps
  driveBack = false;
  if (dir == 0) {                                // the parking exit did not choose: toward the more open side
    dir = (tofs[0].mm > tofs[1].mm) ? 1 : -1;
    Serial.print(F(">>> DIR FIJA (sin parqueo): ")); Serial.println(dir > 0 ? F("IZQUIERDA") : F("DERECHA"));
  }
  noInterrupts(); encRaw = 0; interrupts();
  while (Serial.available()) Serial.read();      // discard old pictures
  mapReset();
  latI = latDeg = iTerm = 0;
  state = STRAIGHT; phaseStart = lastCtrl = millis(); pwmTarget = RUN_PWM;
  lineArmed = true; lineClear = 0; camFresh = false;
  Serial.println(F(">>> GO (open run)"));
}
void parkAbort(const __FlashStringHelper *why) { // if the parking exit fails, the laps start anyway
  driveBack = false;
  Serial.print(F(">>> PARK fallo (sigo sin parar): ")); Serial.println(why);
  beginRun();
}
void startPark() {
  if (!tofOk) { Serial.println(F(">>> PARK: falta un ToF lateral, salto el parqueo")); beginRun(); return; }
  Serial.println(F(">>> PARQUEO: saliendo del espacio"));
  yawDeg = 0; servoTo(STEER_CENTER);
  driveBack = false; motorOut(0);
  parkStage = PK_WAIT_SIDES; parkStageMs = phaseStart = millis();
  state = PARK;
}
void parkFinish() {
  motorOut(0); driveBack = false; servoTo(STEER_CENTER);
  Serial.print(F(">>> PARQUEO TERMINADO, yaw ")); Serial.println(yawDeg, 1);
  beginRun();
}
void parkChooseDirection() {                     // the turning direction of the WHOLE round is set here
  unsigned long now = millis();
  if (tofs[0].mm <= 0 || now - tofs[0].lastData >= 300 || tofs[1].mm <= 0 || now - tofs[1].lastData >= 300) return;
  if (tofs[0].mm == tofs[1].mm) return;
  bool turnLeft = tofs[0].mm > tofs[1].mm;
  dir = turnLeft ? 1 : -1;
  parkReturnSteer = turnLeft ? STEER_RIGHT_MAX : STEER_LEFT_MAX;
  servoTo(turnLeft ? STEER_LEFT_MAX : STEER_RIGHT_MAX);
  Serial.println(turnLeft ? F("PARK: first turn LEFT") : F("PARK: first turn RIGHT"));
  delay(75);
  driveBack = false; motorOut(PARK_DRIVE_PWM);
  parkStageMs = now; parkStage = PK_FIRST_TURN;
}
void parkUpdateReverse() {                       // backs up to the rear ToF (or by ticks if there is none)
  long traveled = labs(readEncRaw() - parkRevStart);
  unsigned long now = millis();
  bool rearFresh = rearOk && rearTof.mm > 0 && (now - rearTof.lastData < 300);
  bool reached = rearFresh ? (rearTof.mm <= PARK_REAR_STOP_CM * 10) : (traveled >= PARK_REVERSE_TICKS);
  if (reached || traveled >= PARK_REVERSE_MAX_TICKS) {
    Serial.print(F("PARK: reverse done, ticks ")); Serial.print(traveled);
    Serial.print(F(" | rear ")); Serial.println(rearFresh ? rearTof.mm : -1);
    parkFinish();
    return;
  }
  if (traveled != parkLastCount) { parkLastCount = traveled; parkLastPulseMs = now; }
  else if (now - parkLastPulseMs >= PARK_STALL_MS) { parkAbort(F("PARK reverse: no encoder pulses")); return; }
  bool nearEnd = rearFresh ? (rearTof.mm <= (PARK_REAR_STOP_CM + PARK_REAR_SLOW_CM) * 10)
                           : (PARK_REVERSE_TICKS - traveled <= PARK_REVERSE_TICKS / 5);
  if (nearEnd) motorOut(PARK_REVERSE_SLOW_PWM);
}
void parkSteerToZero(bool reversing) {
  float steer = constrain(PARK_KP_HEAD * (-yawDeg) - PARK_KD_HEAD * rateDps, -PARK_MAX_STEER, PARK_MAX_STEER);
  servoTo(reversing ? STEER_CENTER + (int)steer : STEER_CENTER - (int)steer);
}
void runPark() {
  unsigned long now = millis();
  switch (parkStage) {
    case PK_WAIT_SIDES:
      parkChooseDirection();
      if (state == PARK && parkStage == PK_WAIT_SIDES && now - parkStageMs > 3000) parkAbort(F("PARK: no side ToF data"));
      break;
    case PK_FIRST_TURN:
      if (fabs(yawDeg) >= PARK_FIRST_ANGLE_DEG) {
        servoTo(STEER_CENTER);
        parkStraightStart = readEncRaw(); parkStageMs = now; parkStage = PK_DRIVE_STRAIGHT;
        Serial.println(F("PARK: 45 grados. Ruedas centradas."));
      } else if (now - parkStageMs >= PARK_TURN_TIMEOUT_MS) parkAbort(F("PARK: first turn too long"));
      break;
    case PK_DRIVE_STRAIGHT:
      if (labs(readEncRaw() - parkStraightStart) >= PARK_STRAIGHT_TICKS) {
        servoTo(parkReturnSteer); parkStageMs = now; parkStage = PK_RETURN_TURN;
        Serial.println(F("PARK: contravolante"));
      } else if (now - parkStageMs >= PARK_STALL_MS) parkAbort(F("PARK: no encoder pulses (check D3)"));
      break;
    case PK_RETURN_TURN:
      parkSteerToZero(false);
      if (fabs(yawDeg + rateDps * TURN_PREDICT_S) <= PARK_RETURN_TOL_DEG) {
        motorOut(0); servoTo(STEER_CENTER); parkStageMs = now; parkStage = PK_PAUSE;
        Serial.println(F("PARK: heading 0. Stopped before reversing."));
      } else if (now - parkStageMs >= PARK_TURN_TIMEOUT_MS) parkAbort(F("PARK: contravolante too long"));
      break;
    case PK_PAUSE:
      if (now - parkStageMs >= PARK_PAUSE_MS) {
        parkRevStart = readEncRaw(); parkLastCount = 0; parkLastPulseMs = millis();
        driveBack = true; parkStage = PK_REVERSING; motorOut(PARK_REVERSE_PWM);
        Serial.println(F("PARK: retrocedo"));
      }
      break;
    case PK_REVERSING:
      parkSteerToZero(true);
      parkUpdateReverse();
      break;
  }
}
void startRun() {                                // when START is pressed
  Serial.println(F("Calibrating gyro: do NOT touch the car..."));
  servoTo(STEER_CENTER); delay(300);
  calibrate();
  noInterrupts(); encRaw = 0; interrupts();
  while (Serial.available()) Serial.read();
  for (int i = 0; i < 2; i++) { tofs[i].normal = -1; tofs[i].nearCount = 0; }
  pwmTarget = 0; dir = 0; corners = 0; heading = 0; turnEndCm = -1000;
  latDeg = latI = 0; runStart = millis();
  pCur.used = pNext.used = false;
  startPark();
}

// ---------------- main logic (every loop) ----------------
void runTest() {
  bool newPic = camFresh;                        // a new picture arrived
  camFresh = false;
  if (state == PARK) { runPark(); return; }

  // SAFETY: motor on and the encoder does not move -> it hit something: brake, back up UNSTICK_BACK_CM and go on
  unsigned long nowMs = millis();
  long encNow = readEncRaw();
  if (encNow != encLastSeen || pwmNow == 0) { encLastSeen = encNow; encLastChangeMs = nowMs; }
  if ((state == STRAIGHT || state == PRE_TURN) && nowMs - encLastChangeMs > UNSTICK_STALL_MS) {
    Serial.println(F(">>> ATASCO: sin pulsos del encoder -> retrocedo 20 cm"));
    unstickReturn = state; unstickPhase = 0; phaseStart = nowMs;
    brake(); state = UNSTICK;
    return;
  }

  if (state == STRAIGHT) {
    if (newPic) onPillarMessage();
    bool dodging = false;
    float aim = pillarAim(dodging);
    float dt = (millis() - lastCtrl) / 1000.0; lastCtrl = millis();
    bool okL = tofs[0].normal > 0 && tofs[0].mm < SIDE_MAX_MM, okR = tofs[1].normal > 0 && tofs[1].mm < SIDE_MAX_MM;
    if (okL && okR && !dodging && fabs(localYaw()) < 10) {   // learn the half width of the corridor (for the pre-turn)
      float half = (tofs[0].mm + tofs[1].mm) / 2.0;
      corridorHalfMm = (corridorHalfMm < 0) ? half : 0.8 * corridorHalfMm + 0.2 * half;
    }
    float latTarget;
    if (dodging) latTarget = aim;                // dodging: the pillar decides
    else if (okL && okR) {                       // centre of the corridor
      float latErrMm = (tofs[0].mm - tofs[1].mm) / 2.0;
      latI = constrain(latI + KI_LAT * latErrMm * dt, -LAT_I_MAX, LAT_I_MAX);
      latTarget = constrain(K_LAT * latErrMm + latI, -LAT_MAX_DEG, LAT_MAX_DEG);
    } else latTarget = latI;
    if (!dodging && backUntilX > 0 && carX < backUntilX)   // a pillar was just passed: smooth return
      latTarget = constrain(latTarget, -PIL_BACK_MAX_DEG, PIL_BACK_MAX_DEG);
    float slew = (dodging ? LAT_SLEW_DODGE_DPS : LAT_SLEW_DPS) * dt;   // the requested heading changes little by little (faster while dodging)
    latDeg += constrain(latTarget - latDeg, -slew, slew);
    if (tofs[0].mm > 0 && tofs[0].mm < SAFE_WALL_MM) latDeg = -LAT_MAX_DEG;   // safety: very close to the left wall
    if (tofs[1].mm > 0 && tofs[1].mm < SAFE_WALL_MM) latDeg =  LAT_MAX_DEG;   // safety: very close to the right wall
    float err = heading + latDeg - yawDeg;
    if (pwmNow >= RUN_PWM && !dodging) iTerm = constrain(iTerm + KI_HEAD * err * dt, -I_MAX, I_MAX);
    servoTo(STEER_CENTER - (int)((dodging ? KP_DODGE : KP_HEAD) * err + iTerm - (dodging ? PIL_KD_DODGE * rateDps : 0)));
    float odo = odoCm();

    for (int i = 0; i < 2; i++) {                // learn the normal distance of each wall (enables the lane)
      Side &t = tofs[i];
      if (!t.fresh) continue;
      if (t.normal < 0) {
        t.nearCount = (t.mm < ARM_WALL_MM) ? t.nearCount + 1 : 0;
        if (t.nearCount >= ARM_READINGS) t.normal = t.mm;
      } else t.normal = 0.8 * t.normal + 0.2 * t.mm;
    }

    if (!lineIgnoreActive() && !lineWinPrinted) {
      lineWinPrinted = true;
      Serial.print(F(">> VENTANA DE LINEAS CERRADA a ")); Serial.print(carX, 1); Serial.println(F(" cm (lineas activas)"));
    }

    // CORNER = any line from the camera, outside the window
    int cornerLine = -1;
    if (newPic) {
      int rowB = blueFound ? blueRow : -1, rowO = orangeFound ? orangeRow : -1;
      int pick = -1, row = -1;
      if (rowB >= 0 && rowB >= rowO) { pick = 0; row = rowB; }
      else if (rowO >= 0)            { pick = 1; row = rowO; }
      if (!lineArmed) {
        if (pick >= 0) lineClear = 0;
        else if (++lineClear >= LINE_CLEAR_READINGS) lineArmed = true;
      }
      if (pick >= 0 && row >= LINE_TRIGGER_ROW && lineArmed && !lineIgnoreActive() &&
          (corners > 0 || odo >= MIN_DRIVE_CM) && odo - turnEndCm >= IGNORE_AFTER_TURN_CM)
        cornerLine = pick;
    }
    if (cornerLine >= 0) {
      Serial.print(F(">>> CORNER ")); Serial.print(corners + 1);
      Serial.print(cornerLine == 0 ? F(" on BLUE line at ") : F(" on ORANGE line at ")); Serial.print(odo, 1); Serial.println(F(" cm"));
      lineArmed = false; lineClear = 0;
      pCur.used = pNext.used = false;            // the corner changes the straight
      if (corners + 1 >= STOP_CORNER) { finish(F("ESQUINA FINAL -> STOP")); return; }
      state = PRE_TURN; phaseStart = millis(); pwmTarget = RUN_PWM;
    }

  } else if (state == PRE_TURN) {                // heading of the straight by gyroscope; brake when parallel and close
    pwmTarget = RUN_PWM;
    float dt = (millis() - lastCtrl) / 1000.0; lastCtrl = millis();
    bool frontFresh = frontOk && frontTof.mm > 0 && (millis() - frontTof.lastData < FRONT_FRESH_MS);
    int frontMm = frontFresh ? frontTof.mm : 9999;

    // 1) heading goal: the straight. Gentle centring with the outer wall ONLY if the front is far
    const Side &outer = tofs[dir > 0 ? 1 : 0];
    float latTarget = 0;
    if (frontMm > (FRONT_TURN_CM + PRE_STRAIGHTEN_CM) * 10 && corridorHalfMm > 0 && outer.mm > 0 && outer.mm < SIDE_MAX_MM) {
      float latErrMm = (dir > 0) ? (corridorHalfMm - outer.mm) : (outer.mm - corridorHalfMm);
      latTarget = constrain(K_LAT * latErrMm, -PRE_LAT_MAX_DEG, PRE_LAT_MAX_DEG);
    }
    // 2) gentle safety: a very close wall only pushes a little the other way
    if (tofs[0].mm > 0 && tofs[0].mm < SAFE_WALL_MM) latTarget = min(latTarget, -PRE_SAFE_DEG);
    if (tofs[1].mm > 0 && tofs[1].mm < SAFE_WALL_MM) latTarget = max(latTarget, PRE_SAFE_DEG);
    float slew = LAT_SLEW_DPS * dt;
    latDeg += constrain(latTarget - latDeg, -slew, slew);

    // 3) PD steering with the gyroscope toward heading + latDeg (same as on the straight)
    float err = heading + latDeg - yawDeg;
    servoTo(STEER_CENTER - (int)(KP_HEAD * err - PRE_KD * rateDps));

    // 4) brake: front at the distance and parallel by gyroscope; or emergencies
    bool aligned = fabs(heading - yawDeg) <= PRE_ALIGN_DEG && fabs(rateDps) <= PRE_RATE_DPS;
    bool atDistance = frontFresh && frontMm <= FRONT_TURN_CM * 10 && aligned;
    bool veryClose = frontFresh && frontMm <= FRONT_VERY_CLOSE_MM;      // no room left: brake even if not aligned
    bool noFrontSensor = !frontOk && millis() - phaseStart >= LINE_WAIT_S * 1000.0;
    bool timeout = millis() - phaseStart > MAX_PRE_TURN_MS;             // safety net
    if (atDistance || veryClose || noFrontSensor || timeout) {
      Serial.print(F(">>> PRE_TURN listo, frontal ")); Serial.print(frontMm);
      Serial.print(F(" mm, error rumbo ")); Serial.print(yawDeg - heading, 1);
      Serial.print(F(" deg, giro ")); Serial.print(rateDps, 0); Serial.println(F(" deg/s"));
      brake(); state = BRAKE; phaseStart = millis();
    }

  } else if (state == BRAKE) {                   // stopped with the wheels straight
    brake(); servoTo(STEER_CENTER);
    if (millis() - phaseStart >= BRAKE_S * 1000.0) { driveBack = true; state = TURN; phaseStart = millis(); pwmTarget = TURN_PWM; }

  } else if (state == TURN) {                    // 90-degree turn IN REVERSE toward the inner side
    servoTo(dir > 0 ? STEER_RIGHT_MAX : STEER_LEFT_MAX);
    if (dir * (yawDeg + rateDps * TURN_PREDICT_S - heading) >= 90 || millis() - phaseStart > MAX_TURN_MS) {
      heading += dir * 90.0; corners++;
      brake(); servoTo(STEER_CENTER);
      revStartOdo = odoCm(); driveBack = true;
      state = REVERSE; phaseStart = millis(); pwmTarget = REVERSE_PWM;
      Serial.print(F(">>> TURN ")); Serial.print(corners); Serial.print(F(" done at rate ")); Serial.print(rateDps, 0);
      Serial.print(F(" deg/s, yaw ")); Serial.print(yawDeg, 1); Serial.print(F(" -> new heading ")); Serial.println(heading, 0);
    }

  } else if (state == REVERSE) {                 // back up until the rear ToF
    servoTo(STEER_CENTER);
    bool rearFresh = rearOk && rearTof.mm > 0 && (millis() - rearTof.lastData < 300);
    if ((rearFresh ? rearTof.mm <= REAR_STOP_CM * 10 : odoCm() <= revStartOdo - REVERSE_CM) || millis() - phaseStart > MAX_REVERSE_MS) {
      brake(); driveBack = false;
      turnEndCm = odoCm();
      for (int i = 0; i < 2; i++) { tofs[i].normal = -1; tofs[i].nearCount = 0; }
      mapReset();                                // new straight
      latI = latDeg = 0;
      state = STRAIGHT; phaseStart = lastCtrl = millis(); pwmTarget = RUN_PWM;
      Serial.println(F(">>> REVERSE done -> driving on"));
    }

  } else if (state == UNSTICK) {                 // stall: stop, back up UNSTICK_BACK_CM by encoder and go on
    if (unstickPhase == 0) {
      servoTo(STEER_CENTER);
      brake();
      if (millis() - phaseStart >= UNSTICK_PAUSE_MS) {
        unstickStartOdo = odoCm(); unstickPhase = 1; phaseStart = millis();
        pwmTarget = REVERSE_PWM;                 // loop() sets driveBack = true while pwmTarget > 0
        Serial.println(F(">>> ATASCO: retrocedo"));
      }
    } else {
      // backs up straight: the gyro brings the heading to the straight's heading and the turn rate to 0
      float steer = constrain(PARK_KP_HEAD * (heading - yawDeg) - PARK_KD_HEAD * rateDps, -PARK_MAX_STEER, PARK_MAX_STEER);
      servoTo(STEER_CENTER + (int)steer);
      if (odoCm() <= unstickStartOdo - UNSTICK_BACK_CM || millis() - phaseStart > UNSTICK_MAX_MS) {
        brake(); pwmTarget = RUN_PWM; servoTo(STEER_CENTER);
        state = unstickReturn; phaseStart = lastCtrl = millis();
        Serial.println(F(">>> ATASCO: listo -> sigo"));
      }
    }
  }

  if (state == DONE && !finalPrinted && millis() - doneAt > 1000) {
    finalPrinted = true; motorOut(0);
    Serial.print(F(">>> FINAL yaw after 1 s: ")); Serial.print(yawDeg, 1);
    Serial.print(F(" | heading ")); Serial.print(heading, 0);
    Serial.print(F(" | error ")); Serial.print(yawDeg - heading, 1);
    Serial.print(F(" | corners turned ")); Serial.print(corners);
    Serial.print(F(" | time ")); Serial.print((doneAt - runStart) / 1000.0, 1); Serial.println(F(" s"));
  }
}

// ---------------- SETUP / LOOP ----------------
void setup() {
  pinMode(PWMA_PIN, OUTPUT); pinMode(AIN1_PIN, OUTPUT); pinMode(AIN2_PIN, OUTPUT); motorOut(0);
  pinMode(XSHUT_FRONT, OUTPUT); digitalWrite(XSHUT_FRONT, LOW);
  pinMode(XSHUT_REAR,  OUTPUT); digitalWrite(XSHUT_REAR,  LOW);
  pinMode(START_BTN_PIN, INPUT_PULLUP); pinMode(LED_PIN, OUTPUT);
  pinMode(ENC_C1_PIN, INPUT_PULLUP); pinMode(ENC_C2_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_C1_PIN), encoderISR, RISING);
  steering.attach(SERVO_PIN); steering.write(STEER_CENTER);
  Serial.begin(115200); delay(500);              // this port also receives the camera (RX = D0)
  Serial.println(F("\nBOOT - OPEN CHALLENGE + ESQUIVE DE PILARES (compacto)"));
  Wire.begin(); Wire.setClock(100000); Wire.setWireTimeout(25000, true);
  tofs[0].xshut = XSHUT_LEFT;   tofs[0].addr = ADDR_LEFT;
  tofs[1].xshut = XSHUT_RIGHT;  tofs[1].addr = ADDR_RIGHT;
  rearTof.xshut = XSHUT_REAR;   rearTof.addr = ADDR_REAR;
  frontTof.xshut = XSHUT_FRONT; frontTof.addr = ADDR_FRONT;
  for (int i = 0; i < 5 && !tofOk; i++) { tofOk = tofStart(); if (!tofOk) delay(300); }
  Serial.println(bmiStart() ? F("BMI160 OK") : F("WARNING: BMI160 not ready (battery ON first?)"));
  Serial.println(tofOk ? F("Both TOF OK") : F("WARNING: a TOF is missing"));
  Serial.println(rearOk ? F("REAR TOF OK") : F("WARNING: REAR TOF missing (reverse by odometry)"));
  Serial.println(frontOk ? F("FRONT TOF OK (Short, ROI estrecho, mediana 3)") : F("WARNING: FRONT TOF missing (turn by time)"));
  calibrate();
  Serial.println(F("Ready. Press START to run."));
}

void loop() {
  if ((state == WAIT || state == DONE) && digitalRead(START_BTN_PIN) == LOW) {
    delay(30);
    if (digitalRead(START_BTN_PIN) == LOW) { while (digitalRead(START_BTN_PIN) == LOW) delay(5); delay(300); startRun(); }
  }
  readCamera();
  float yawBefore = yawDeg;
  updateGyro();
  mapUpdate(yawBefore);
  poseSave();
  updateTof();
  runTest();

  unsigned long now = millis();
  if (now - lastRamp >= 20) {                    // every 20 ms: speed ramp (the parking exit drives its own motor)
    lastRamp = now;
    if (state != DONE && state != PARK) {
      int target = (state == WAIT || state == BRAKE) ? 0 : pwmTarget;
      driveBack = (state == TURN || state == REVERSE || (state == UNSTICK && pwmTarget > 0));
      if (pwmNow < target) motorOut(min(pwmNow + RAMP_STEP, target));
      else if (pwmNow > target) motorOut(target);
    }
  }
#if LOG_STATUS
  if (state == WAIT && now - lastPrint >= 200) { // waiting: front sensor reading, to calibrate FRONT_OFFSET_MM
    lastPrint = now;
    kv(F("CALIB frontal mm "), frontTof.mm); kv(F("\tvalido hace "), (long)(now - frontTof.lastData)); Serial.println(F(" ms"));
  }
  if (state != WAIT && now - lastPrint >= STATUS_EVERY_MS) {
    lastPrint = now;
    Serial.print(STATE_NAME[state]);
    if (state == PARK) { Serial.print('_'); Serial.print(PARK_NAME[parkStage]); }
    kv(F("\tc "), corners); kv(F("\thead "), (long)heading);
    Serial.print(F("\todo ")); Serial.print(odoCm(), 1);
    Serial.print(F("\tyaw ")); Serial.print(yawDeg, 1);
    kv(F("\tservo "), servoNow);
    Serial.print(F("\tlat ")); Serial.print(latDeg, 1);
    kv(F("\tL "), tofs[0].mm); kv(F("\tR "), tofs[1].mm); kv(F("\tFR "), frontTof.mm); kv(F("\tRA "), rearTof.mm);
    kv(F("\tmapa "), (long)carX); kv(F(","), (long)carY);
    Serial.print(F("\tpilar ")); Serial.print(pCur.used ? (pCur.color == 1 ? 'R' : 'G') : '-');
    if (pCur.used) { Serial.print(pCur.hits); kv(F("@"), (long)pCur.x); kv(F(","), (long)pCur.y); }
    kv(F("\tlineB "), blueFound ? blueRow : -1); kv(F(" O "), orangeFound ? orangeRow : -1);
    Serial.print(lineArmed ? F(" armed") : F(" wait"));
    Serial.print(lineIgnoreActive() ? F(" IGN") : F(" ON"));
    kv(F("\tcam edad "), (long)(now - camShotMs)); kv(F(" perdidos "), camLost);
    kv(F("\tpwm "), pwmNow); Serial.println();
  }
#endif
}