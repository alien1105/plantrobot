#pragma once
// =====================================================================
//  行為層：每個行為是一個小狀態機
//    wantsControl()：我現在想不想控制車子？（主迴圈依優先權問）
//    step()        ：拿到控制權時，每圈呼叫一次（不能 delay）
//    abort()       ：被更高優先權搶走時呼叫，回到初始狀態
//
//  優先權（在 plantpet.ino）：緊急停止 > 找水 > 跟人互動 > 找光 > 休息
//  （找水排在互動前面 → 口渴時不理人）
// =====================================================================
#include "config.h"
#include "motion.h"
#include "sensors.h"
#include "circadian.h"

// 所有行為共用的「身體」
struct Body {
  Drive&        drive;
  Mover&        mover;
  LightSensors& light;
  SoilSensor&   soil;
  PirSensor&    pir;
  IrBeacon&     ir;
  Circadian&    circ;
};

// 前面有人？PIR 只在車子靜止夠久後才算數（車子自己動也會觸發 PIR）
inline bool humanNearby(Body& b) {
  return b.pir.warmedUp() && b.drive.stillFor() >= PIR_STILL_MS && b.pir.high();
}

// ---------------------------------------------------------------------
//  呆萌產生器：誤差一開始大，每用一次就縮小 → 最後收斂到準
// ---------------------------------------------------------------------
class Daze {
public:
  void reset() { amp_ = DAZE_START_DEG; }
  float jitter() {
    float e = randf(-1.0f, 1.0f) * amp_;
    amp_ = max(DAZE_MIN_DEG, amp_ * DAZE_DECAY);
    return e;
  }
  bool spaceOut() const {   // 要不要發呆一下
    return randf(0, 1) < DAZE_SPACEOUT_CHANCE * (amp_ / DAZE_START_DEG);
  }
  unsigned long spaceOutMs() const { return random(SPACEOUT_MIN_MS, SPACEOUT_MAX_MS); }
private:
  float amp_ = DAZE_START_DEG;
};

class Behavior {
public:
  explicit Behavior(Body& b) : b_(b) {}
  virtual ~Behavior() {}
  virtual const char* name() const = 0;
  virtual bool wantsControl() = 0;
  virtual void step() = 0;
  virtual void abort() {}
protected:
  bool busy() const { return b_.mover.busy(); }
  Body& b_;
};

// =====================================================================
//  跟人互動：看到人 → 停下來打招呼（扭一扭、看著你、點點頭）→ 一陣子不理人，繼續做事
//  白天隨機挑一種招呼方式；晚上只會睏睏地動一下
// =====================================================================
class InteractBehavior : public Behavior {
public:
  using Behavior::Behavior;
  const char* name() const override { return "互動"; }

  bool wantsControl() override {
    if (st_ != IDLE) return true;
    return millis() >= ignoreUntil_ && humanNearby(b_);
  }

  void step() override {
    if (st_ == IDLE) {
      if (b_.circ.isNight()) {
        say("互動：（睡眼惺忪）嗯…有人？");
        seq_ = SLEEPY; len_ = sizeof(SLEEPY) / sizeof(Act);
      } else if (random(2)) {
        say("互動：有人！開心扭一扭～");
        seq_ = HAPPY; len_ = sizeof(HAPPY) / sizeof(Act);
      } else {
        say("互動：有人？好奇地歪頭看看");
        seq_ = CURIOUS; len_ = sizeof(CURIOUS) / sizeof(Act);
      }
      idx_ = 0;
      st_ = PLAYING;
    }
    if (busy()) return;
    if (idx_ >= len_) {                 // 演完了
      ignoreUntil_ = millis() + INTERACT_COOLDOWN_MS;
      st_ = IDLE;
      say("互動：好啦，我繼續忙了");
      return;
    }
    const Act& a = seq_[idx_++];
    switch (a.k) {
      case TURN:  b_.mover.turnBy(a.v, SLOW_SPEED); break;
      case FWD:   b_.mover.forward((unsigned long)a.v, SLOW_SPEED); break;
      case BACK:  b_.mover.backward((unsigned long)a.v, SLOW_SPEED); break;
      case PAUSE: b_.mover.pause((unsigned long)a.v); break;
    }
  }

  void abort() override { st_ = IDLE; }

private:
  enum Kind { TURN, FWD, BACK, PAUSE };
  struct Act { Kind k; float v; };   // TURN 單位是度，其他是 ms
  static constexpr Act HAPPY[] = {
    {TURN, 15}, {TURN, -30}, {TURN, 30}, {TURN, -15},      // 扭一扭
    {PAUSE, INTERACT_LOOK_MS},                             // 看著你
    {FWD, 150}, {BACK, 150}, {PAUSE, 800},                 // 點點頭
  };
  static constexpr Act CURIOUS[] = {
    {TURN, 20}, {PAUSE, 900}, {TURN, -40}, {PAUSE, 900}, {TURN, 20},   // 左看看、右看看
    {PAUSE, INTERACT_LOOK_MS},
  };
  static constexpr Act SLEEPY[] = {
    {TURN, 6}, {PAUSE, 1200}, {TURN, -6},
  };

  enum State { IDLE, PLAYING } st_ = IDLE;
  const Act* seq_ = nullptr;
  int idx_ = 0, len_ = 0;
  unsigned long ignoreUntil_ = 0;
};

// =====================================================================
//  找水：土壤太乾 → 原地轉圈掃 IR → 對準 → 一小步一小步靠近
//           → 跟丟就左右細掃 → 到站（濕度上升或對站開關）→ 喝飽退出
// =====================================================================
class WaterBehavior : public Behavior {
public:
  using Behavior::Behavior;
  const char* name() const override { return "找水"; }

  bool thirsty() const { return thirsty_; }
  void forceThirsty() { thirsty_ = true; forced_ = true; cooldownUntil_ = 0; }

  bool wantsControl() override {
    updateThirst();
    if (st_ != IDLE) return true;
    return thirsty_ && millis() >= cooldownUntil_;
  }

  void step() override {
    // 前進中或停下確認時，隨時檢查是不是已經到站
    if ((st_ == AIM || st_ == HOP || st_ == CHECK) && arrived()) { startWatering(); return; }

    switch (st_) {
      case IDLE:
        say("找水：口渴了（濕度 %.0f%%），轉圈圈找水站", b_.soil.percent());
        daze_.reset();
        scans_ = 0;
        soilAtStart_ = b_.soil.percent();
        startFullScan();
        break;

      case SCAN_PRETURN:
      case SCAN_TURN:
        if (!busy()) startDwell();
        break;

      case SCAN_DWELL:
        if (!busy()) {
          ratio_[i_++] = b_.ir.dwellRatio();
          if (i_ < n_) { b_.mover.turnBy(stepDeg_); st_ = SCAN_TURN; }
          else evaluateScan();
        }
        break;

      case SPACE_OUT:
        if (!busy()) { b_.mover.turnBy(pendingTurn_); st_ = AIM; }
        break;

      case AIM:
        if (!busy()) hop();
        break;

      case HOP:
        if (!busy()) {
          b_.mover.pause(THINK_PAUSE_MS);   // 停下來聽訊號
          b_.ir.beginDwell();
          st_ = CHECK;
        }
        break;

      case CHECK:
        if (!busy()) {
          float r = b_.ir.dwellRatio();
          if (r >= IR_SEEN_RATIO) {
            if (++hops_ > DOCK_MAX_HOPS) { say("找水：走好久還沒到，重新找"); startFullScan(); }
            else hop();
          } else {
            say("找水：咦，訊號不見了，左右看看");
            startFineScan();
          }
        }
        break;

      case WATERING: {
        unsigned long t = millis() - waterStart_;
        if (forced_ && t > FORCED_WATER_MS) { thirsty_ = false; forced_ = false; }
        if (!thirsty_) {
          say("找水：喝飽了！（濕度 %.0f%%）退出水站", b_.soil.percent());
          leave();
        } else if (t > WATER_TIMEOUT_MS) {
          say("找水：等好久都沒水…先離開，晚點再來");
          cooldownUntil_ = millis() + WATER_COOLDOWN_MS;
          leave();
        }
        break;
      }

      case LEAVE:
        if (!busy()) st_ = IDLE;
        break;

      case WANDER_TURN:
        if (!busy()) { b_.mover.forward(WANDER_HOP_MS, SLOW_SPEED); st_ = WANDER_HOP; }
        break;
      case WANDER_HOP:
        if (!busy()) { b_.mover.pause(THINK_PAUSE_MS); st_ = WANDER_THINK; }
        break;
      case WANDER_THINK:
        if (!busy()) startFullScan();
        break;
    }
  }

  void abort() override { st_ = IDLE; }

private:
  enum State {
    IDLE, SCAN_PRETURN, SCAN_TURN, SCAN_DWELL, SPACE_OUT, AIM, HOP, CHECK,
    WATERING, LEAVE, WANDER_TURN, WANDER_HOP, WANDER_THINK
  } st_ = IDLE;

  void updateThirst() {
    float p = b_.soil.percent();
    if (!thirsty_ && p < THIRSTY_PCT) thirsty_ = true;
    else if (thirsty_ && !forced_ && p >= SATISFIED_PCT) thirsty_ = false;
  }

  bool arrived() const {
    return dockSwitchPressed() || b_.soil.percent() >= soilAtStart_ + SOIL_RISE_PCT;
  }

  // ---- 掃描 ----
  void startFullScan() {
    if (++scans_ > IR_MAX_SCANS) { giveUp(); return; }
    n_ = 360 / IR_SCAN_STEP_DEG; stepDeg_ = IR_SCAN_STEP_DEG;
    startOff_ = 0; circular_ = true; i_ = 0; hops_ = 0;
    startDwell();
  }
  void startFineScan() {
    n_ = 2 * IR_FINE_RANGE_DEG / IR_FINE_STEP_DEG + 1; stepDeg_ = IR_FINE_STEP_DEG;
    startOff_ = -IR_FINE_RANGE_DEG; circular_ = false; i_ = 0;
    b_.mover.turnBy(startOff_);
    st_ = SCAN_PRETURN;
  }
  void startDwell() {
    b_.mover.pause(IR_DWELL_MS);
    b_.ir.beginDwell();
    st_ = SCAN_DWELL;
  }

  // 找「連續看到訊號」最長的一段，對準它的中間
  void evaluateScan() {
    Serial.print("           IR 掃描:");
    for (int k = 0; k < n_; k++) Serial.printf(" %.2f", ratio_[k]);
    Serial.println();

    bool allSeen = true;
    for (int k = 0; k < n_; k++) if (ratio_[k] < IR_SEEN_RATIO) { allSeen = false; break; }

    float centerIdx = -1;
    if (allSeen) {                       // 太近或反射，到處都看得到 → 取最強那格
      int best = 0;
      for (int k = 1; k < n_; k++) if (ratio_[k] > ratio_[best]) best = k;
      centerIdx = best;
    } else {
      int bestStart = -1, bestLen = 0; float bestSum = 0;
      for (int s = 0; s < n_; s++) {
        if (ratio_[s] < IR_SEEN_RATIO) continue;
        int prev = circular_ ? (s - 1 + n_) % n_ : s - 1;
        if (prev >= 0 && ratio_[prev] >= IR_SEEN_RATIO) continue;   // 不是一段的開頭
        int len = 0; float sum = 0;
        for (int k = 0; k < n_; k++) {
          int idx = circular_ ? (s + k) % n_ : s + k;
          if (idx >= n_ || ratio_[idx] < IR_SEEN_RATIO) break;
          len++; sum += ratio_[idx];
        }
        if (len > bestLen || (len == bestLen && sum > bestSum)) {
          bestStart = s; bestLen = len; bestSum = sum;
        }
      }
      if (bestStart >= 0) centerIdx = bestStart + (bestLen - 1) / 2.0f;
    }

    if (centerIdx < 0) {
      if (circular_) wander();
      else startFullScan();             // 細掃也沒有 → 整圈重找
      return;
    }

    float center  = startOff_ + centerIdx * stepDeg_;
    float current = startOff_ + (n_ - 1) * stepDeg_;
    pendingTurn_  = normDeg(center - current) + daze_.jitter();
    say("找水：看到水站了！轉 %.0f°", pendingTurn_);
    if (daze_.spaceOut()) {
      say("找水：（發呆）");
      b_.mover.pause(daze_.spaceOutMs());
      st_ = SPACE_OUT;
    } else {
      b_.mover.turnBy(pendingTurn_);
      st_ = AIM;
    }
  }

  void hop() { b_.mover.forward(APPROACH_HOP_MS, SLOW_SPEED); st_ = HOP; }

  void wander() {
    float a = randf(45, 135) * (random(2) ? 1 : -1);
    say("找水：沒看到水站…換個地方再找");
    b_.mover.turnBy(a);
    st_ = WANDER_TURN;
  }

  void giveUp() {
    say("找水：找不到水站，先休息 %lu 秒", WATER_COOLDOWN_MS / 1000);
    cooldownUntil_ = millis() + WATER_COOLDOWN_MS;
    b_.mover.stop();
    st_ = IDLE;
  }

  void startWatering() {
    b_.mover.stop();
    waterStart_ = millis();
    say("找水：到站了，等澆水～");
    st_ = WATERING;
  }

  void leave() { b_.mover.backward(LEAVE_BACK_MS, SLOW_SPEED); st_ = LEAVE; }

  Daze daze_;
  bool thirsty_ = false, forced_ = false, circular_ = true;
  float ratio_[24] = {0};
  int n_ = 0, i_ = 0, scans_ = 0, hops_ = 0;
  float stepDeg_ = 0, startOff_ = 0, pendingTurn_ = 0, soilAtStart_ = 0;
  unsigned long cooldownUntil_ = 0, waterStart_ = 0;
};

// =====================================================================
//  找光：亮度不在最適區間 → 算出方向（太暗朝亮處、太亮背對）
//           → 轉向 → 走一小段 → 停下想一想 → 重複，直到進入區間
//     離目標越近步伐越小；轉向誤差一開始大，越來越準
//     晚上不找光；今天曬夠了就不再追光（但太亮還是會躲）
//     被人打斷後很快回來的話，接著原本的進度（不會又變回很不準）
// =====================================================================
class LightBehavior : public Behavior {
public:
  using Behavior::Behavior;
  const char* name() const override { return "找光"; }

  bool wantsControl() override {
    if (st_ != IDLE) return true;
    if (millis() < cooldownUntil_ || b_.circ.isNight()) return false;
    const LightReading& r = b_.circ.reading();
    // 遲滯：超出區間「再多一點」才出發
    bool tooDark   = r.avg < LIGHT_LOW  - LIGHT_HYST;
    bool tooBright = r.avg > LIGHT_HIGH + LIGHT_HYST;
    return tooBright || (tooDark && !b_.circ.quotaMet());
  }

  void step() override {
    switch (st_) {
      case IDLE: {
        float avg = b_.circ.reading().avg;
        if (millis() - lastActive_ > LIGHT_RESUME_MS) {
          say("找光：%s（亮度 %.0f），出發", avg < LIGHT_LOW ? "好暗" : "太亮了", avg);
          daze_.reset();
          iter_ = 0;
        } else {
          say("找光：繼續找～");
        }
        think();
        break;
      }
      case THINK:
        if (!busy()) senseAndDecide();
        break;
      case SPACE_OUT:
        if (!busy()) { b_.mover.turnBy(pendingTurn_); st_ = TURN; }
        break;
      case TURN:
        if (!busy()) { b_.mover.forward(hopMs_); st_ = HOP; }
        break;
      case HOP:
        if (!busy()) think();
        break;
    }
  }

  void abort() override { st_ = IDLE; lastActive_ = millis(); }

private:
  enum State { IDLE, THINK, SPACE_OUT, TURN, HOP } st_ = IDLE;

  void think() { b_.mover.pause(THINK_PAUSE_MS); st_ = THINK; }   // 停下來讓光感穩定、PIR 可判斷

  void senseAndDecide() {
    LightReading r = b_.light.read();
    lastActive_ = millis();
    bool tooDark = r.avg < LIGHT_LOW;

    if (r.avg >= LIGHT_LOW && r.avg <= LIGHT_HIGH) {
      say("找光：這裡剛剛好～（亮度 %.0f，走了 %d 次）", r.avg, iter_);
      finish();
      return;
    }
    if (b_.circ.isNight()) { say("找光：好睏…不找了"); finish(); return; }
    if (tooDark && b_.circ.quotaMet()) { say("找光：今天曬夠了，就停在這"); finish(); return; }
    if (++iter_ > LIGHT_MAX_ITER) {
      say("找光：找不到更好的地方，將就一下");
      cooldownUntil_ = millis() + LIGHT_COOLDOWN_MS;
      finish();
      return;
    }

    float target;
    if (r.contrast < LIGHT_MIN_CONTRAST) {
      target = randf(-180, 180);                       // 四面差不多 → 隨便挑個方向試試
      say("找光：四周都差不多…隨便走走");
    } else {
      target = tooDark ? r.dirDeg : r.dirDeg + 180;    // 太亮就背對光
    }
    float err = tooDark ? LIGHT_LOW - r.avg : r.avg - LIGHT_HIGH;
    hopMs_ = LIGHT_HOP_MIN_MS + (LIGHT_HOP_MAX_MS - LIGHT_HOP_MIN_MS) * constrain(err / LIGHT_FAR, 0.0f, 1.0f);
    pendingTurn_ = normDeg(normDeg(target) + daze_.jitter());

    say("找光：亮度 %.0f 方向 %.0f° 對比 %.2f → 轉 %.0f° 走 %lums",
        r.avg, r.dirDeg, r.contrast, pendingTurn_, hopMs_);

    if (daze_.spaceOut()) {
      say("找光：（發呆）");
      b_.mover.pause(daze_.spaceOutMs());
      st_ = SPACE_OUT;
    } else {
      b_.mover.turnBy(pendingTurn_);
      st_ = TURN;
    }
  }

  // 正常結束：下次重新開始（不接續進度）
  void finish() { st_ = IDLE; lastActive_ = 0; }

  Daze daze_;
  int iter_ = 0;
  float pendingTurn_ = 0;
  unsigned long hopMs_ = 0, cooldownUntil_ = 0, lastActive_ = 0;
};

// =====================================================================
//  休息：白天偶爾慢慢擺動（植物的轉頭運動），晚上睡覺
// =====================================================================
class RestBehavior : public Behavior {
public:
  using Behavior::Behavior;
  const char* name() const override { return "休息"; }
  bool wantsControl() override { return true; }

  void step() override {
    switch (st_) {
      case ENTER:
        b_.mover.stop();
        scheduleNext();
        st_ = IDLE;
        break;
      case IDLE:
        if (REST_NUTATE && !b_.circ.isNight() && millis() >= next_ && !busy()) {
          dir_ = random(2) ? 1 : -1;                        // 先往哪邊擺
          b_.mover.turnBy(dir_ * NUTATE_DEG, SLOW_SPEED);
          st_ = SWING1;
        }
        break;
      case SWING1:                                          // 擺到另一邊
        if (!busy()) { b_.mover.pause(700); st_ = HOLD1; }
        break;
      case HOLD1:
        if (!busy()) { b_.mover.turnBy(-2 * dir_ * NUTATE_DEG, SLOW_SPEED); st_ = SWING2; }
        break;
      case SWING2:
        if (!busy()) { b_.mover.pause(700); st_ = HOLD2; }
        break;
      case HOLD2:                                           // 回正
        if (!busy()) { b_.mover.turnBy(dir_ * NUTATE_DEG, SLOW_SPEED); st_ = SWING3; }
        break;
      case SWING3:
        if (!busy()) { scheduleNext(); st_ = IDLE; }
        break;
    }
  }
  void abort() override { st_ = ENTER; }

private:
  void scheduleNext() { next_ = millis() + random(NUTATE_MIN_MS, NUTATE_MAX_MS); }
  enum State { ENTER, IDLE, SWING1, HOLD1, SWING2, HOLD2, SWING3 } st_ = ENTER;
  int dir_ = 1;
  unsigned long next_ = 0;
};
