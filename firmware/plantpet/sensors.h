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
//  車頭兩顆並排、朝同方向：各自算比例，取比較高的那顆（任一顆收到就算看到）
//  水站發 38kHz 脈衝串（見 firmware/station_beacon），收到時比例約 0.3，沒收到約 0
//  接收頭請套一個遮光筒（像 P-06b），只看前方窄窄的角度，轉圈才分得出方向
// ---------------------------------------------------------------------
// 中斷：量每個 LOW 的寬度，對到哪一級就記一次
// 放在 class 外：IRAM_ATTR 不能用在 header 裡的 inline 函式（連結會出錯）
static volatile uint16_t irLevelHits[IR_LEVELS] = {};
static volatile uint32_t irFellAt = 0;
static void IRAM_ATTR irOnEdge() {
  uint32_t now = micros();
  if (digitalRead(PIN_IR_RX) == LOW) { irFellAt = now; return; }
  uint32_t w = now - irFellAt;
  for (int k = 0; k < IR_LEVELS; k++)
    if (w + IR_LEVEL_TOL_US >= IR_LEVEL_MARK_US[k] && w <= IR_LEVEL_MARK_US[k] + IR_LEVEL_TOL_US) { irLevelHits[k]++; return; }
}

class IrBeacon {
public:
  void begin() {
    pinMode(PIN_IR_RX, INPUT_PULLUP);
<<<<<<< HEAD
    if (PIN_IR_RX2 >= 0) pinMode(PIN_IR_RX2, INPUT_PULLUP);
    winStart_ = millis();
=======
    winStart_ = millis();
    attachInterrupt(digitalPinToInterrupt(PIN_IR_RX), irOnEdge, CHANGE);
>>>>>>> 1f8d5a6220224bcb8162190def085a03480dc0e7
  }

  void update() {
    samples_++;
    if (digitalRead(PIN_IR_RX) == LOW) lows1_++;
    if (PIN_IR_RX2 >= 0 && digitalRead(PIN_IR_RX2) == LOW) lows2_++;
    if (millis() - winStart_ >= IR_WINDOW_MS) {
      r1_ = samples_ ? (float)lows1_ / samples_ : 0.0f;
      r2_ = samples_ ? (float)lows2_ / samples_ : 0.0f;
      last_ = max(r1_, r2_);
      dwellSum_ += last_;
      dwellN_++;
      samples_ = lows1_ = lows2_ = 0;
      winStart_ = millis();
    }
  }
  float ratio() const { return last_; }
  float ratio1() const { return r1_; }   // 個別看兩顆，除錯用
  float ratio2() const { return r2_; }
  bool seen() const { return last_ >= IR_SEEN_RATIO; }

  // 停在一個角度「聽」一段時間，取平均
  void beginDwell() {
    dwellSum_ = 0; dwellN_ = 0;
    for (int k = 0; k < IR_LEVELS; k++) irLevelHits[k] = 0;
  }
  float dwellRatio() const { return dwellN_ ? dwellSum_ / dwellN_ : last_; }

  // 這次停下來聽到的最弱一級：0 = 只收到最強的（遠）… 3 = 最弱的也收到（很近）；-1 = 都沒收到
  int dwellLevel() const {
    for (int k = IR_LEVELS - 1; k >= 0; k--) if (irLevelHits[k] >= IR_LEVEL_MIN_HITS) return k;
    return -1;
  }

private:
  unsigned long samples_ = 0, lows1_ = 0, lows2_ = 0, winStart_ = 0;
  float last_ = 0, r1_ = 0, r2_ = 0, dwellSum_ = 0;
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
