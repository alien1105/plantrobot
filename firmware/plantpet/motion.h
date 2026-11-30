#pragma once
// =====================================================================
//  移動層：全部「非阻塞」（不用 delay），主迴圈每圈呼叫 update()
//    Drive：直接控制 TB6612，負責平滑加減速、煞車、待機
//    Mover：「走 500ms」「轉 90°」「停 3 秒」這種有時間長度的動作
// =====================================================================
#include "config.h"

class Drive {
public:
  void begin() {
    pinMode(PIN_AIN1, OUTPUT); pinMode(PIN_AIN2, OUTPUT);
    pinMode(PIN_BIN1, OUTPUT); pinMode(PIN_BIN2, OUTPUT);
    pinMode(PIN_STBY, OUTPUT);
    ledcAttach(PIN_PWMA, PWM_FREQ, PWM_BITS);
    ledcAttach(PIN_PWMB, PWM_FREQ, PWM_BITS);
    hardStop();
  }

  // 設定目標速度（-255~255），update() 會慢慢加減速過去
  void setTarget(int left, int right) {
    tgtL_ = constrain(left,  -PWM_MAX, PWM_MAX);
    tgtR_ = constrain(right, -PWM_MAX, PWM_MAX);
  }

  // 緊急煞車：不經過減速，立刻短路煞車
  void hardStop() {
    tgtL_ = tgtR_ = curL_ = curR_ = 0;
    output(0, 0);
    stillSince_ = millis();
  }

  void update() {
    unsigned long now = millis();
    if (now - lastStep_ >= RAMP_INTERVAL_MS) {
      lastStep_ = now;
      int nl = approach(curL_, tgtL_);
      int nr = approach(curR_, tgtR_);
      if (nl != curL_ || nr != curR_) {
        curL_ = nl; curR_ = nr;
        output(curL_, curR_);
        if (curL_ == 0 && curR_ == 0) stillSince_ = now;
      }
    }
    // 停夠久就進待機省電
    if (isStill() && !standby_ && now - stillSince_ >= IDLE_STANDBY_MS) {
      digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, LOW);
      digitalWrite(PIN_BIN1, LOW); digitalWrite(PIN_BIN2, LOW);
      ledcWrite(PIN_PWMA, 0); ledcWrite(PIN_PWMB, 0);
      digitalWrite(PIN_STBY, LOW);
      standby_ = true;
    }
  }

  bool isStill() const { return curL_ == 0 && curR_ == 0 && tgtL_ == 0 && tgtR_ == 0; }
  // 已經靜止多久（ms）；還在動就回傳 0。PIR 用這個判斷能不能信
  unsigned long stillFor() const { return isStill() ? millis() - stillSince_ : 0; }
  int left()  const { return curL_; }
  int right() const { return curR_; }

private:
  static int approach(int cur, int tgt) {
    if (cur < tgt) return min(cur + RAMP_STEP, tgt);
    if (cur > tgt) return max(cur - RAMP_STEP, tgt);
    return cur;
  }

  void output(int l, int r) {
    digitalWrite(PIN_STBY, HIGH);
    standby_ = false;
    setMotor(PIN_AIN1, PIN_AIN2, PIN_PWMA, l, INVERT_LEFT,  trimLeft);
    setMotor(PIN_BIN1, PIN_BIN2, PIN_PWMB, r, INVERT_RIGHT, trimRight);
  }

  // speed：-255~255，正＝前進，0＝短路煞車
  static void setMotor(int in1, int in2, int pwmPin, int speed, bool invert, float trim) {
    if (invert) speed = -speed;
    if (speed == 0) {
      digitalWrite(in1, HIGH); digitalWrite(in2, HIGH);
      ledcWrite(pwmPin, 0);
      return;
    }
    int duty = map(abs(speed), 1, PWM_MAX, MIN_PWM, PWM_MAX) * trim;  // 1–255 映射到可動區間
    digitalWrite(in1, speed > 0 ? HIGH : LOW);
    digitalWrite(in2, speed > 0 ? LOW  : HIGH);
    ledcWrite(pwmPin, constrain(duty, 0, PWM_MAX));
  }

  int curL_ = 0, curR_ = 0, tgtL_ = 0, tgtR_ = 0;
  unsigned long lastStep_ = 0, stillSince_ = 0;
  bool standby_ = false;
};

// ---------------------------------------------------------------------
//  排水舵機（50Hz PWM，用 ledc 直接控制，不需要 Servo 函式庫）
// ---------------------------------------------------------------------
class DrainServo {
public:
  void begin() {
    ledcAttach(PIN_DRAIN_SERVO, 50, 14);   // 50Hz、14-bit
    close();
  }
  void open()  { write(DRAIN_OPEN_US);   open_ = true;  }
  void close() { write(DRAIN_CLOSED_US); open_ = false; }
  bool isOpen() const { return open_; }

  void update() {   // 轉到位後放鬆
    if (DRAIN_RELEASE && releaseAt_ && millis() >= releaseAt_) {
      ledcWrite(PIN_DRAIN_SERVO, 0);
      releaseAt_ = 0;
    }
  }

private:
  void write(int us) {
    ledcWrite(PIN_DRAIN_SERVO, (uint32_t)us * 16384UL / 20000UL);
    releaseAt_ = millis() + 700;
  }
  bool open_ = false;
  unsigned long releaseAt_ = 0;
};

// ---------------------------------------------------------------------

class Mover {
public:
  explicit Mover(Drive& d) : d_(d) {}

  void forward (unsigned long ms, int spd = CRUISE_SPEED) { run( spd,  spd, ms); }
  void backward(unsigned long ms, int spd = CRUISE_SPEED) { run(-spd, -spd, ms); }
  void spin(unsigned long ms, bool toLeft, int spd = TURN_SPEED) {
    if (toLeft) run(-spd, spd, ms); else run(spd, -spd, ms);
  }
  // 原地轉 deg 度（正＝左轉、負＝右轉），會自動取最短方向
  void turnBy(float deg, int spd = TURN_SPEED) {
    deg = normDeg(deg);
    unsigned long ms = fabsf(deg) * msPerDeg * TURN_SPEED / (float)spd;
    if (ms < MIN_TURN_MS) { pause(0); return; }
    spin(ms, deg > 0, spd);
  }
  void pause(unsigned long ms) { run(0, 0, ms); }

  void stop()     { active_ = false; d_.setTarget(0, 0); }  // 平順停下
  void hardStop() { active_ = false; d_.hardStop(); }       // 立刻煞死

  // 動作還沒做完，或輪子還沒完全停下 → busy
  bool busy() const { return active_ || !d_.isStill(); }

  void update() {
    if (active_ && millis() - t0_ >= dur_) {
      active_ = false;
      d_.setTarget(0, 0);
    }
    d_.update();
  }

private:
  void run(int l, int r, unsigned long ms) {
    d_.setTarget(l, r);
    t0_ = millis(); dur_ = ms; active_ = true;
  }
  Drive& d_;
  bool active_ = false;
  unsigned long t0_ = 0, dur_ = 0;
};
