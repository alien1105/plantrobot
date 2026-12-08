#pragma once
// =====================================================================
//  里程計：輪子編碼器量「走多遠」、MPU6050 陀螺儀量「轉幾度」
//    - 每次停上水站就歸零（setHome），之後一直記著水站在哪
//    - 車子停著時不累積角度，順便修正陀螺儀零點 → 誤差只跟「動了多少」有關，跟時間無關
//    - 被人拿起來 / 傾斜 → 位置作廢，改回原本的搜尋方式
//  USE_ODOM = false 時整個模組不動作
// =====================================================================
#include "config.h"
#include "motion.h"
#include "nav_math.h"
#include <Wire.h>

// 編碼器中斷（A 相每次變化都算，方向看 B 相）
inline volatile long encCountL = 0;
inline volatile long encCountR = 0;
static void IRAM_ATTR encIsrL() { encCountL = encCountL + ((digitalRead(PIN_ENC_L_A) == digitalRead(PIN_ENC_L_B)) ? -1 : 1); }
static void IRAM_ATTR encIsrR() { encCountR = encCountR + ((digitalRead(PIN_ENC_R_A) == digitalRead(PIN_ENC_R_B)) ? -1 : 1); }

class Odometry {
public:
  explicit Odometry(Drive& d) : d_(d) {}

  // 開機時呼叫，車子要放著不動約 1 秒（量陀螺儀零點）
  void begin() {
    if (!USE_ODOM) return;
    pinMode(PIN_ENC_L_A, INPUT_PULLUP); pinMode(PIN_ENC_L_B, INPUT_PULLUP);
    pinMode(PIN_ENC_R_A, INPUT_PULLUP); pinMode(PIN_ENC_R_B, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_L_A), encIsrL, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_R_A), encIsrR, CHANGE);

    Wire.begin(PIN_IMU_SDA, PIN_IMU_SCL, 400000);
    bool ok = writeReg(0x6B, 0x00)    // 喚醒
           && writeReg(0x1A, 0x03)    // 低通濾波 44Hz
           && writeReg(0x1B, 0x00)    // 陀螺儀 ±250°/s
           && writeReg(0x1C, 0x00);   // 加速度 ±2g
    if (!ok) { say("里程計：找不到 MPU6050，停用"); return; }
    delay(100);
    for (int i = 0; i < 3 && !ready_; i++) ready_ = calibrateBias();
    if (!ready_) { say("里程計：校正時車子一直在動，停用（放好後重開機）"); return; }
    lastUs_ = micros();
    say("里程計：就緒（陀螺儀零點 %.2f°/s），停上水站後開始記位置", bias_);
  }

  void update() {
    if (!ready_) return;
    unsigned long now = micros();
    if (now - lastUs_ < 10000) return;            // 100Hz
    float dt = (now - lastUs_) * 1e-6f;
    lastUs_ = now;

    float ax, ay, az, gz;
    if (!readImu(ax, ay, az, gz)) {
      if (++readFails_ == 20) invalidate("陀螺儀讀不到");
      return;
    }
    readFails_ = 0;

    long l = encCountL, r = encCountR;
    long dl = l - lastL_, dr = r - lastR_;
    lastL_ = l; lastR_ = r;
    if (dl || dr) lastTickMs_ = millis();
    float dist = ((INVERT_ENC_L ? -dl : dl) + (INVERT_ENC_R ? -dr : dr)) * 0.5f / ENC_COUNTS_PER_CM;

    float rate = gz - bias_;
    float dth = 0;
    bool parked = d_.isStill() && millis() - lastTickMs_ > 300;
    if (parked && fabsf(rate) < GYRO_STILL_DPS) bias_ += rate * 0.01f;   // 停著：修零點
    else dth = rate * dt * GYRO_SCALE * GYRO_SIGN;

    integratePose(pose_, dist, dth);
    turned_ += dth;
    checkLift(ax, ay, az);
  }

  // 現在就是水站停靠位置
  void setHome() {
    encCountL = 0;
    encCountR = 0;   // 沒接 IMU 也能歸零，單獨測編碼器用
    lastL_ = lastR_ = 0;
    if (!ready_) return;
    pose_ = Pose{};
    turned_ = 0;
    homeValid_ = true;
  }
  void invalidate(const char* why) {
    if (!homeValid_) return;
    homeValid_ = false;
    say("里程計：%s，位置記憶作廢", why);
  }

  bool ready() const { return ready_; }
  bool homeValid() const { return homeValid_; }
  const Pose& pose() const { return pose_; }
  float turnedDeg() const { return turned_; }     // 歸零後累積轉角（不繞回），校正 GYRO_SCALE 用

private:
  bool writeReg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(IMU_ADDR);
    Wire.write(reg); Wire.write(val);
    return Wire.endTransmission() == 0;
  }

  // 加速度（g）、Z 軸角速度（°/s）
  bool readImu(float& ax, float& ay, float& az, float& gz) {
    Wire.beginTransmission(IMU_ADDR);
    Wire.write(0x3B);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)IMU_ADDR, 14) != 14) return false;
    int16_t v[7];
    for (int i = 0; i < 7; i++) {
      int hi = Wire.read(), lo = Wire.read();
      v[i] = (int16_t)((hi << 8) | lo);
    }
    ax = v[0] / 16384.0f; ay = v[1] / 16384.0f; az = v[2] / 16384.0f;
    gz = v[6] / 131.0f;
    return true;
  }

  bool calibrateBias() {
    float sum = 0, lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 200; i++) {
      float ax, ay, az, gz;
      if (!readImu(ax, ay, az, gz)) return false;
      sum += gz;
      lo = min(lo, gz); hi = max(hi, gz);
      delay(5);
    }
    bias_ = sum / 200;
    return hi - lo < GYRO_STILL_DPS;
  }

  void checkLift(float ax, float ay, float az) {
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    bool odd = fabsf(mag - 1.0f) > LIFT_ACC_G || fabsf(az) < LIFT_TILT_COS * mag;
    if (!odd) { oddSince_ = 0; return; }
    if (!oddSince_) oddSince_ = millis();
    else if (millis() - oddSince_ >= LIFT_CONFIRM_MS) invalidate("被拿起來或傾斜了");
  }

  static constexpr uint8_t IMU_ADDR = 0x68;
  Drive& d_;
  Pose pose_;
  bool ready_ = false, homeValid_ = false;
  float bias_ = 0, turned_ = 0;
  long lastL_ = 0, lastR_ = 0;
  int readFails_ = 0;
  unsigned long lastUs_ = 0, lastTickMs_ = 0, oddSince_ = 0;
};
