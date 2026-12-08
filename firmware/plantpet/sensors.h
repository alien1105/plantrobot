#pragma once
// =====================================================================
//  感測層：光敏 ×4、土壤濕度、PIR、IR 信標、停止鍵、（選配）對站開關
// =====================================================================
#include "config.h"

// ---------------------------------------------------------------------
//  4 顆光敏電阻 → 平均亮度 + 最亮方向
//  角度：0° 車頭、+90° 左、180° 車尾、-90° 右（跟 Mover::turnBy 一致）
// ---------------------------------------------------------------------
struct LightReading {
  float v[4];       // 前 左 後 右（已反轉，越大越亮）
  float avg;
  float dirDeg;     // 最亮的方向
  float contrast;   // 0＝四面一樣亮；越接近 1 方向越明確
};

class LightSensors {
public:
  void begin() {
    for (int i = 0; i < 4; i++) analogSetPinAttenuation(PINS[i], ADC_11db);
  }

  LightReading read() const {
    LightReading r{};
    float x = 0, y = 0, sum = 0;
    for (int i = 0; i < 4; i++) {
      long acc = 0;
      for (int k = 0; k < LIGHT_OVERSAMPLE; k++) acc += analogRead(PINS[i]);
      float raw = acc / (float)LIGHT_OVERSAMPLE;
      float v = (4095.0f - raw) * LDR_GAIN[i];     // 模組 AO 越亮越低 → 反轉
      if (v < 0) v = 0;
      r.v[i] = v;
      sum += v;
      x += v * cosf(radians(ANGLES[i]));
      y += v * sinf(radians(ANGLES[i]));
    }
    // 四個方向的向量和：指向最亮的地方
    r.avg      = sum / 4.0f;
    r.dirDeg   = degrees(atan2f(y, x));
    r.contrast = sum > 1.0f ? sqrtf(x * x + y * y) / sum : 0.0f;
    return r;
  }

private:
  static constexpr int   PINS[4]   = {PIN_LDR_FRONT, PIN_LDR_LEFT, PIN_LDR_BACK, PIN_LDR_RIGHT};
  static constexpr float ANGLES[4] = {0.0f, 90.0f, 180.0f, -90.0f};
};

// ---------------------------------------------------------------------
//  土壤濕度：0%（乾）~ 100%（濕），有平滑
// ---------------------------------------------------------------------
class SoilSensor {
public:
  void begin() {
    analogSetPinAttenuation(PIN_SOIL, ADC_11db);
    sample();
    pct_ = lastPct_;
  }
  void update() {
    if (millis() - lastPoll_ < SOIL_POLL_MS) return;
    lastPoll_ = millis();
    sample();
    pct_ = pct_ * 0.8f + lastPct_ * 0.2f;
  }
  float percent() const { return pct_; }
  int raw() const { return raw_; }

private:
  void sample() {
    long acc = 0;
    for (int k = 0; k < 16; k++) acc += analogRead(PIN_SOIL);
    raw_ = acc / 16;
    float p = (SOIL_RAW_DRY - raw_) * 100.0f / (float)(SOIL_RAW_DRY - SOIL_RAW_WET);
    lastPct_ = constrain(p, 0.0f, 100.0f);
  }
  int raw_ = 0;
  float pct_ = 50, lastPct_ = 50;
  unsigned long lastPoll_ = 0;
};

// ---------------------------------------------------------------------
//  PIR（HC-SR501）
// ---------------------------------------------------------------------
class PirSensor {
public:
  void begin() { pinMode(PIN_PIR, INPUT); bootAt_ = millis(); }
  bool warmedUp() const { return millis() - bootAt_ >= PIR_WARMUP_MS; }
  unsigned long warmupLeftMs() const {
    unsigned long e = millis() - bootAt_;
    return e >= PIR_WARMUP_MS ? 0 : PIR_WARMUP_MS - e;
  }
  bool high() const { return digitalRead(PIN_PIR) == HIGH; }
private:
  unsigned long bootAt_ = 0;
};

// ---------------------------------------------------------------------
//  IR 信標接收：每圈取樣，算「輸出為 LOW 的比例」
//  水站發 38kHz 脈衝串（見 firmware/station_beacon），收到時比例約 0.3，沒收到約 0
//  接收頭請套一個遮光筒（像 P-06b），只看前方窄窄的角度，轉圈才分得出方向
//  裝兩顆（中間加隔板）時：channel 0 = 左、1 = 右，ratio() 取比較大的那顆
// ---------------------------------------------------------------------
class IrBeacon {
public:
  void begin() {
    pinMode(PIN_IR_RX, INPUT_PULLUP);
    if (PIN_IR_RX2 >= 0) pinMode(PIN_IR_RX2, INPUT_PULLUP);
    winStart_ = millis();
  }

  void update() {
    samples_++;
    if (digitalRead(PIN_IR_RX) == LOW) lows_[0]++;
    if (PIN_IR_RX2 >= 0 && digitalRead(PIN_IR_RX2) == LOW) lows_[1]++;
    if (millis() - winStart_ >= IR_WINDOW_MS) {
      for (int c = 0; c < 2; c++) {
        last_[c] = samples_ ? (float)lows_[c] / samples_ : 0.0f;
        dwellSum_[c] += last_[c];
        lows_[c] = 0;
      }
      dwellN_++;
      samples_ = 0;
      winStart_ = millis();
    }
  }
  float ratio() const { return max(last_[0], last_[1]); }
  float ratio(int c) const { return last_[c]; }

  // 停在一個角度「聽」一段時間，取平均
  void beginDwell() { dwellSum_[0] = dwellSum_[1] = 0; dwellN_ = 0; }
  float dwellRatio(int c) const { return dwellN_ ? dwellSum_[c] / dwellN_ : last_[c]; }
  float dwellRatio() const { return max(dwellRatio(0), dwellRatio(1)); }

  // 只有一邊看到水站 → 要往那邊修幾度（正＝左）；兩邊一樣或只裝一顆 → 0
  float steerDeg() const {
    if (PIN_IR_RX2 < 0) return 0;
    bool l = dwellRatio(0) >= IR_SEEN_RATIO, r = dwellRatio(1) >= IR_SEEN_RATIO;
    if (l == r) return 0;
    return l ? IR_STEER_DEG : -IR_STEER_DEG;
  }

private:
  unsigned long samples_ = 0, lows_[2] = {0, 0}, winStart_ = 0;
  float last_[2] = {0, 0}, dwellSum_[2] = {0, 0};
  int dwellN_ = 0;
};

// ---------------------------------------------------------------------
//  停止鍵（BOOT 鍵，有去彈跳），pressed() 只在按下那一刻回傳 true
// ---------------------------------------------------------------------
class StopButton {
public:
  void begin() { pinMode(PIN_STOP_BTN, INPUT_PULLUP); }
  bool pressed() {
    bool down = digitalRead(PIN_STOP_BTN) == LOW;
    unsigned long now = millis();
    if (down != lastRaw_) { lastRaw_ = down; changedAt_ = now; }
    if (now - changedAt_ > 30 && down != stable_) {
      stable_ = down;
      return down;
    }
    return false;
  }
private:
  bool lastRaw_ = false, stable_ = false;
  unsigned long changedAt_ = 0;
};

// ---------------------------------------------------------------------
//  選配：車頭對站開關
// ---------------------------------------------------------------------
inline void dockSwitchBegin() {
  if (PIN_DOCK_SW >= 0) pinMode(PIN_DOCK_SW, INPUT_PULLUP);
}
inline bool dockSwitchPressed() {
  return PIN_DOCK_SW >= 0 && digitalRead(PIN_DOCK_SW) == LOW;
}
