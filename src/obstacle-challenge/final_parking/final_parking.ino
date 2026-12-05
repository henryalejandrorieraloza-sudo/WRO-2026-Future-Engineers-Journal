#include <Arduino.h>
#include <Wire.h>
#include <Servo.h>
#include <VL53L1X.h>
#include <math.h>

// ================= CONFIGURATION =================

// true  = Follow RIGHT wall
// false = Follow LEFT wall
const bool followRightWall = true;

const float WALL_DISTANCE_KP = 0.10f;
const float WALL_HEADING_LIMIT_DEG = 18.0f;

const int TARGET_MM = followRightWall ? 245 : 255;

const uint32_t FINISH_TICKS = 45;
const uint32_t PRE_FOLLOW_REVERSE_TICKS = 400;

const int REAR_STOP_MM = 60;
const int FRONT_STOP_MM = 150;

const byte LEFT_LOCK = 10;
const byte CENTER = 90;
const byte RIGHT_LOCK = 170;

const byte EXIT_LEFT = 45;
const byte EXIT_RIGHT = 145;

const byte FAST_PWM = 50, SCAN_PWM = 25, SLOW_PWM = 20, PARK_PWM = 40;
const int SLOW_JUMP_MM = 150;
bool jumpDetected = false;

// ================= PIN CONFIGURATION =================

const byte PWMA = 6, AIN1 = 7, AIN2 = 8;
const byte SERVO_PIN = 9;
const byte START_PIN = 10;
const byte ENCODER_PIN = 3;

const byte REAR = A0;
const byte FRONT = A1;
const byte RIGHT = A2;
const byte LEFT = A3;

// ================= STATE MACHINE =================

enum Stage {
  IDLE,
  APPROACH,
  SETTLE,
  REVERSE_ARC,
  BACK_UP,
  EXIT_SETTLE,
  EXIT_ARC,
  PRE_FOLLOW_SETTLE,
  PRE_FOLLOW_REVERSE,
  WAIT_WALL,
  FOLLOW,
  FINISH,
  PARK_SETTLE,
  PARK_FIRST,
  PARK_RETURN,
  HALTED
};

Stage stage = IDLE;

Servo steering;

VL53L1X leftTof;
VL53L1X rightTof;
VL53L1X rearTof;
VL53L1X frontTof;

void enter(Stage next);
void beginTickMove(Stage next);

byte gyroAddress, reverseSteer, pwm;

bool ready = false;
bool passing = false;

byte markers = 0;
byte clearSamples = 0;

int background = 0;
int turnSign = 1;

float bias = 0;
float yaw = 0;
float rate = 0;
float target = 0;
float laneI = 0;
float headI = 0;

volatile uint32_t pulses = 0;

uint32_t phaseMs;
uint32_t gyroUs;


uint32_t wallMs;

uint32_t printMs;

uint32_t startTicks;
uint32_t lastTravel;
uint32_t progressMs;

// ================= WALL SELECTION =================

VL53L1X &selectedWall() {
  return followRightWall ? rightTof : leftTof;
}

// ================= ENCODER =================

void encoderISR() {
  ++pulses;
}

uint32_t ticks() {
  noInterrupts();
  uint32_t n = pulses;
  interrupts();
  return n;
}

// ================= MOTOR CONTROL =================

void motor(byte value) {
  pwm = value;
  analogWrite(PWMA, value);
}

void direction(bool forward) {
  digitalWrite(AIN1, forward ? LOW : HIGH);
  digitalWrite(AIN2, forward ? HIGH : LOW);
}

// ================= STATE CONTROL =================

void enter(Stage next) {
  stage = next;
  phaseMs = millis();
}

void stopCar(const __FlashStringHelper *message) {
  motor(0);
  steering.write(CENTER);
  enter(HALTED);
  Serial.println(message);
}

// ================= BMI160 =================

bool writeBMI(byte reg, byte value) {
  Wire.beginTransmission(gyroAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readBMI(byte reg, byte *data, byte n) {
  Wire.beginTransmission(gyroAddress);
  Wire.write(reg);

  if (Wire.endTransmission(false) ||
      Wire.requestFrom(gyroAddress, n) != n)
    return false;

  for (byte i = 0; i < n; ++i) {
    data[i] = Wire.read();
  }

  return true;
}

bool readRate(float &value) {
  byte b[2];

  if (!readBMI(0x10, b, 2)) return false;

  int16_t raw =
    (int16_t)(((uint16_t)b[1] << 8) | b[0]);

  value = raw / 65.6f;

  return true;
}

bool initGyro() {
  byte id = 0;

  gyroAddress = 0x69;

  if (!readBMI(0, &id, 1) || id != 0xD1) {
    gyroAddress = 0x68;

    if (!readBMI(0, &id, 1) || id != 0xD1)
      return false;
  }

  if (!writeBMI(0x7E, 0x15)) return false;

  delay(100);

  if (!writeBMI(0x42, 0x29)) return false;

  delay(2);

  if (!writeBMI(0x43, 0x02)) return false;

  delay(50);

  Serial.println(F("Calibrating gyro. Keep still."));

  float sum = 0;

  for (int i = 0; i < 250; ++i) {
    float v;

    if (!readRate(v)) return false;

    sum += v;

    delay(5);
  }

  bias = sum / 250;

  return true;
}

void zeroYaw() {
  yaw = 0;
  gyroUs = micros();
}

float sampleYaw(float scale) {
  uint32_t now = micros();
  uint32_t elapsed = now - gyroUs;

  if (elapsed < 5000) return 0;

  float raw;

  if (!readRate(raw)) {

    stopCar(F("Gyro read error."));
    return 0;
  }

  gyroUs = now;

  float dt = min(elapsed, 100000UL) * 0.000001f;

  rate = (raw - bias) * scale;

  yaw += rate * dt;

  return dt;
}

// ================= TOF INITIALIZATION =================

bool configureTof(
  VL53L1X &s,
  bool shortRange,
  uint32_t budget,
  int period
) {
  if (!s.setDistanceMode(
        shortRange ? VL53L1X::Short : VL53L1X::Long
      ) ||
      !s.setMeasurementTimingBudget(budget))
    return false;

  s.startContinuous(period);

  return !s.last_status;
}

bool initTof(
  VL53L1X &s,
  byte pin,
  byte address,
  bool rear
) {
  pinMode(pin, INPUT);

  delay(10);

  s.setTimeout(200);

  if (!s.init()) return false;

  s.setAddress(address);

  return !s.last_status &&
         configureTof(
           s,
           rear,
           rear ? 50000UL : 150000UL,
           rear ? 60 : 160
         );
}

// ================= START RUN =================

void startRun() {
  if (!ready ||
      (stage != IDLE && stage != HALTED))
    return;

  motor(0);

  steering.write(CENTER);

  direction(true);

  // Direction determined exclusively by the boolean.
  reverseSteer =
    followRightWall ? LEFT_LOCK : RIGHT_LOCK;

  // Discard previous front measurement.
  if (frontTof.dataReady()) {
    frontTof.read(false);
  }

  zeroYaw();

  enter(APPROACH);

  Serial.println(
    followRightWall
      ? F("Starting. Following RIGHT wall.")
      : F("Starting. Following LEFT wall.")
  );

  Serial.println(F("Waiting for front sensor."));
}

// ================= BUTTON AND SERIAL =================

void controls() {
  static bool last = HIGH;
  static bool stable = HIGH;

  static uint32_t changed;

  bool raw = digitalRead(START_PIN);

  if (raw != last) {
    last = raw;
    changed = millis();
  }

  if (raw != stable &&
      millis() - changed >= 25) {

    stable = raw;

    if (!stable) startRun();
  }

  while (Serial.available()) {
    char c = Serial.read();

    if (c == 'g' || c == 'G') {
      startRun();
    }

    if (c == 's' || c == 'S') {
      stopCar(F("Manual stop."));
    }
  }
}

// ================= ENCODER MOVEMENTS =================

void beginTickMove(Stage next) {
  startTicks = ticks();

  lastTravel = 0;

  progressMs = millis();

  enter(next);
}

bool reachedTicks(uint32_t goal) {
  uint32_t travel = ticks() - startTicks;

  if (travel >= goal) return true;

  if (travel != lastTravel) {
    lastTravel = travel;
    progressMs = millis();
  }

  else if (millis() - progressMs >= 1500) {
    stopCar(F("Encoder stalled."));
  }

  return false;
}

// ================= FINAL ADVANCE =================

void updateAdvance() {
  if (!reachedTicks(FINISH_TICKS)) return;

  motor(0);

  byte parkSteer =
    followRightWall ? RIGHT_LOCK : LEFT_LOCK;

  steering.write(parkSteer);

  enter(PARK_SETTLE);
}

// ================= START WALL FOLLOWING =================

void startWallFollowing() {
  VL53L1X &wall = selectedWall();

  motor(0);

  steering.write(CENTER);

  wall.stopContinuous();

  if (!configureTof(wall, false, 150000UL, 160)) {
    stopCar(F("Wall sensor setup failed."));
    return;
  }

  // Discard old measurements.
  if (wall.dataReady()) {
    wall.read(false);
  }

  passing = false;

  markers = 0;
  clearSamples = 0;

  background = 0;

  target = 0;
  laneI = 0;
  headI = 0;

  jumpDetected = false;
  enter(WAIT_WALL);

  Serial.println(
    followRightWall
      ? F("Reverse complete. Acquiring RIGHT wall.")
      : F("Reverse complete. Acquiring LEFT wall.")
  );
}

// ================= WALL FOLLOWING =================

void updateWall() {
  VL53L1X &wall = selectedWall();

  bool fresh = wall.dataReady();

  if (wall.last_status) {

    stopCar(F("Wall sensor I2C error."));
    return;
  }

  if (!fresh) return;

  uint16_t mm = wall.read(false);

  if (wall.last_status) {

    stopCar(F("Wall read failed."));
    return;
  }

  auto st = wall.ranging_data.range_status;

  bool clipped =
    st == VL53L1X::RangeValidMinRangeClipped;

  bool valid =
    st == VL53L1X::RangeValid && mm > 0;

  if (!valid && !clipped) {
    clearSamples = 0;
    return;
  }

  uint32_t now = millis();

  float dt = 0;

  if (stage == WAIT_WALL) {
    if (!valid || mm < 80 || mm >= 2500)
      return;

    // Resume faster sampling for steering and short markers.
    wall.stopContinuous();
    if (!configureTof(wall, false, 66000UL, 75)) {
      stopCar(F("Follow sensor setup failed."));
      return;
    }

    enter(FOLLOW);

    Serial.print(F("Wall acquired, mm="));
    Serial.println(mm);
  }

  else {
    dt = min(now - wallMs, 300UL) * 0.001f;
  }

  wallMs = now;

  // ================= MARKER DETECTION =================

  if (passing) {
    if (valid && mm >= 80) {
      ++clearSamples;
    }

    else {
      clearSamples = 0;
    }

    if (clearSamples < 2) return;

    passing = false;
    clearSamples = 0;
  }

  else if (clipped || mm <= 45) {
    ++markers;

    Serial.print(F("Marker "));
    Serial.println(markers);

    steering.write(CENTER);

    if (markers == 2) {
      beginTickMove(FINISH);
      motor(PARK_PWM);
    }

    else {
      passing = true;
      target = yaw;

      laneI = 0;
      headI = 0;
    }

    return;
  }

  // Compare to the last accepted wall baseline, ignoring markers.
  if (!jumpDetected && valid && background > 0 &&
      (long)mm - background >= SLOW_JUMP_MM) {
    jumpDetected = true;
    motor(SLOW_PWM);
    Serial.println(F("Side jump: PWM 25"));
  }

  // ================= DISTANCE CONTROLLER =================

  if (mm >= 2500 ||
      (background &&
       labs((long)mm - background) > 25)) {

    target = 0;
    return;
  }

  background = mm;

  float error =
    followRightWall
      ? TARGET_MM - background
      : background - TARGET_MM;

  laneI += 0.02f * error * dt;

  laneI = constrain(laneI, -8.0f, 8.0f);

  float angle =
    WALL_DISTANCE_KP * error + laneI;

  target = constrain(
    angle,
    -WALL_HEADING_LIMIT_DEG,
    WALL_HEADING_LIMIT_DEG
  );
}

// ================= SETUP =================

void setup() {
  pinMode(PWMA, OUTPUT);

  motor(0);

  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);

  direction(true);

  pinMode(START_PIN, INPUT_PULLUP);
  pinMode(ENCODER_PIN, INPUT_PULLUP);

  attachInterrupt(
    digitalPinToInterrupt(ENCODER_PIN),
    encoderISR,
    RISING
  );

  steering.attach(SERVO_PIN);

  steering.write(CENTER);

  Serial.begin(115200);

  // Disable all ToF sensors before assigning addresses.
  const byte pins[] = {
    REAR, FRONT, RIGHT, LEFT
  };

  for (byte pin : pins) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }

  delay(10);

  Wire.begin();

  Wire.setWireTimeout(5000, true);

  // Initialize all four ToF sensors and the gyro.
  ready =
    initTof(leftTof, LEFT, 0x2A, false) &&
    initTof(rightTof, RIGHT, 0x2B, false) &&
    initTof(rearTof, REAR, 0x2C, true) &&
    initTof(frontTof, FRONT, 0x2D, false) &&
    initGyro();

  // Faster front sensor measurements.
  if (ready) {
    frontTof.stopContinuous();

    ready = configureTof(
      frontTof,
      false,
      66000UL, 75
    );
  }

  Serial.println(
    ready
      ? F("Ready. D10 or g starts. s stops.")
      : F("Sensor initialization failed.")
  );
}

// ================= MAIN LOOP =================

void loop() {
  controls();

  if (stage == IDLE || stage == HALTED)
    return;

  uint32_t now = millis();

  // ================= WALL FOLLOWING =================

  if (stage == WAIT_WALL) {
    if (now - phaseMs < 250) return;

    if (!pwm) {
      direction(true);
      zeroYaw();
      motor(SCAN_PWM);
    }
    if (sampleYaw(1.007f) > 0) {
      float correction = 2.0f * yaw + 0.12f * rate;
      steering.write(CENTER + (int)round(constrain(correction,-25.0f,25.0f)));
    }
    if (stage == WAIT_WALL) updateWall();
    return;
  }

  if (stage == FOLLOW) {
    updateWall();

    if (stage != FOLLOW) return;

    now = millis();



    float dt = sampleYaw(1.007f);

    if (stage == HALTED) return;

    if (dt > 0) {
      float error = target - yaw;

      if (pwm >= (jumpDetected ? SLOW_PWM : SCAN_PWM)) {
        headI += 4.0f * error * dt;

        headI = constrain(
          headI,
          -25.0f,
          25.0f
        );
      }

      int angle =
        CENTER -
        (int)round(2.0f * error + headI);

      steering.write(
        constrain(angle, LEFT_LOCK, RIGHT_LOCK)
      );
    }



    return;
  }

  // ================= PRE-FOLLOW SETTLE =================

  if (stage == PRE_FOLLOW_SETTLE) {
    if (now - phaseMs < 250) return;

    direction(false);

    beginTickMove(PRE_FOLLOW_REVERSE);

    motor(FAST_PWM);

    return;
  }

  // ================= PRE-FOLLOW REVERSE =================

  if (stage == PRE_FOLLOW_REVERSE) {
    if (reachedTicks(PRE_FOLLOW_REVERSE_TICKS)) {
      startWallFollowing();
    }

    return;
  }

  // ================= FINAL ADVANCE =================

  if (stage == FINISH) {
    updateAdvance();

    return;
  }

  // ================= PARKING SETTLE =================

  if (stage == PARK_SETTLE) {
    if (now - phaseMs < 250) return;

    direction(false);

    zeroYaw();

    enter(PARK_FIRST);
      motor(PARK_PWM);

    return;
  }

  // ================= PARALLEL PARKING =================

  if (stage == PARK_FIRST ||
      stage == PARK_RETURN) {

    if (now - phaseMs >= 5000) {
      stopCar(F("Final parking timed out."));
      return;
    }

    if (!sampleYaw(1.0f)) return;

    if (stage == PARK_FIRST &&
        fabs(yaw) >= 45) {

      turnSign = yaw >= 0 ? 1 : -1;

      steering.write(
        followRightWall ? LEFT_LOCK : RIGHT_LOCK
      );

      enter(PARK_RETURN);
    }

    else if (stage == PARK_RETURN &&
             turnSign * yaw <= 5) {

      stopCar(F("Parking complete."));
    }

    return;
  }

  // ================= GYRO UPDATE =================

  float dt = sampleYaw(1.007f);

  if (stage == HALTED) return;

  // ================= INITIAL FORWARD APPROACH =================

  if (stage == APPROACH) {

  // Maintain straight heading using gyro PD.
  if (dt > 0) {
    float correction =
      2.0f * yaw + 0.12f * rate;

    correction = constrain(
      correction,
      -25.0f,
      25.0f
    );

    steering.write(
      CENTER + (int)round(correction)
    );
  }

  // Continue forward even without a valid measurement.
  motor(FAST_PWM);

  if (!frontTof.dataReady()) return;

  uint16_t mm = frontTof.read(false);

  if (frontTof.last_status) {
    stopCar(F("Front sensor I2C error."));
    return;
  }

  auto status = frontTof.ranging_data.range_status;

  bool valid =
    status == VL53L1X::RangeValid && mm > 0;

  bool clipped =
    status == VL53L1X::RangeValidMinRangeClipped;

  // Only initiate the maneuver upon detecting a close wall.
  if ((valid && mm < FRONT_STOP_MM) || clipped) {
    motor(0);

    steering.write(reverseSteer);

    enter(SETTLE);

    Serial.print(F("Front wall reached: "));
    Serial.println(mm);

    return;
  }

  // Serial diagnostics.
  if (millis() - printMs >= 200) {
    printMs = millis();

    Serial.print(F("Front="));
    Serial.print(mm);

    Serial.print(F(" | Status="));
    Serial.print((int)status);

    Serial.print(F(" | Yaw="));
    Serial.println(yaw);
  }

  return;
}

  // ================= SETTLE BEFORE REVERSE =================

  if (stage == SETTLE) {
    if (now - phaseMs < 250) return;

    direction(false);

    enter(REVERSE_ARC);

    motor(FAST_PWM);

    return;
  }

  // ================= REVERSE 75 DEGREES =================

  if (stage == REVERSE_ARC) {
    if (fabs(yaw) >= 75) {
      turnSign = yaw >= 0 ? 1 : -1;

      motor(0);

      steering.write(CENTER);

      if (rearTof.dataReady()) {
        rearTof.read(false);
      }

      enter(BACK_UP);
    }

    else if (now - phaseMs >= 8000) {
      stopCar(F("Reverse arc timed out."));
    }

    return;
  }

  // ================= REVERSE UNTIL REAR WALL =================

  if (stage == BACK_UP) {
    if (now - phaseMs < 150) return;

    if (now - phaseMs >= 10000) {

      stopCar(F("Rear approach timeout."));
      return;
    }

    if (!rearTof.dataReady()) return;

    uint16_t mm = rearTof.read(false);

    if (
        rearTof.last_status ||
        rearTof.ranging_data.range_status !=
          VL53L1X::RangeValid) {

      stopCar(F("Invalid rear reading."));
    }

    else if (mm <= REAR_STOP_MM) {
      motor(0);

      byte TURN_SERVO =
        reverseSteer == RIGHT_LOCK
          ? EXIT_LEFT
          : EXIT_RIGHT;

      steering.write(TURN_SERVO);

      enter(EXIT_SETTLE);
    }

    else {
      motor(FAST_PWM);
    }

    return;
  }

  // ================= EXIT SETTLE =================

  if (stage == EXIT_SETTLE) {
    if (now - phaseMs < 250) return;

    direction(true);

    enter(EXIT_ARC);

    motor(FAST_PWM);

    return;
  }

  // ================= EXIT TURN TO 180 DEGREES =================

  if (stage == EXIT_ARC) {
    if (turnSign * yaw >= 180) {
      motor(0);

      steering.write(CENTER);

      enter(PRE_FOLLOW_SETTLE);

      Serial.println(
        F("180 reached. Preparing to reverse.")
      );
    }

    else if (now - phaseMs >= 10000) {
      stopCar(F("Exit turn timed out."));
    }

    return;
  }
}