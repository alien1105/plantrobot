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
#include "comms.h"
#include "odometry.h"

// 所有行為共用的「身體」
struct Body {
  Drive&        drive;
  Mover&        mover;
  LightSensors& light;
  SoilSensor&   soil;
  PirSensor&    pir;
  IrBeacon&     ir;
  Circadian&    circ;
  Link&         link;
  DrainServo&   drain;
  Odometry&     odom;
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
//  跟人互動：看到人 → 停下來打招呼 → 一陣子不理人，繼續做事
//  白天從三種招呼隨機挑一種：扭一扭＋點頭、歪頭看看、開心轉圈圈
//  晚上只會睏睏地動一下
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
      } else {
        switch (random(3)) {
          case 0:
            say("互動：有人！開心扭一扭～");
            seq_ = HAPPY; len_ = sizeof(HAPPY) / sizeof(Act);
            break;
          case 1:
            say("互動：有人？好奇地歪頭看看");
            seq_ = CURIOUS; len_ = sizeof(CURIOUS) / sizeof(Act);
            break;
          default:
            say("互動：有人！！開心到轉圈圈～");
            seq_ = SPIN_JOY; len_ = sizeof(SPIN_JOY) / sizeof(Act);
            break;
        }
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
      case SPIN: {   // 原地轉完整的圈（turnBy 會取最短方向，轉不了 360°，所以另外處理）
        unsigned long ms = fabsf(a.v) * msPerDeg * TURN_SPEED / (float)SLOW_SPEED;
        b_.mover.spin(ms, a.v > 0, SLOW_SPEED);
        break;
      }
    }
  }

  void abort() override { st_ = IDLE; }

private:
  enum Kind { TURN, FWD, BACK, PAUSE, SPIN };
  struct Act { Kind k; float v; };   // TURN / SPIN 單位是度（正＝左），其他是 ms
  static constexpr Act HAPPY[] = {
    {TURN, 15}, {TURN, -30}, {TURN, 30}, {TURN, -15},      // 扭一扭
    {PAUSE, INTERACT_LOOK_MS},                             // 看著你
    {FWD, 150}, {BACK, 150}, {PAUSE, 800},                 // 點點頭
  };
  static constexpr Act CURIOUS[] = {
    {TURN, 20}, {PAUSE, 900}, {TURN, -40}, {PAUSE, 900}, {TURN, 20},   // 左看看、右看看
    {PAUSE, INTERACT_LOOK_MS},
  };
  static constexpr Act SPIN_JOY[] = {
    {PAUSE, 400},                                          // 愣一下
    {SPIN, 360},                                           // 轉一整圈
    {PAUSE, 300}, {TURN, -10}, {TURN, 10},                 // 停下來晃一下（有點暈）
    {PAUSE, INTERACT_LOOK_MS},                             // 看著你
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
//  找水（口渴時不理人）
//    0. 里程計記得水站在哪（停過站、沒被拿起來）→ 走到水站正前方、面向它，直接進 IR 階段
//       那裡整圈都看不到 IR → 記憶作廢，改用下面的方式找
//    1. FTM 階段：遠的時候只知道距離。走一段量一次：
//       變近 → 繼續；變遠 → 掉頭；沒差 → 換個方向（像細菌找食物，有點呆但會到）
//    2. IR 階段：近到 FTM_HANDOFF_CM → 原地轉圈掃 IR → 對準 → 一小步一小步靠近
//       跟丟 → 左右細掃；整圈都沒有 → FTM 可能量太近了，回去用 FTM 再靠近一點
//       （FTM 也用完了才隨便換個地方找）
//       前進很多步還沒壓到開關（卡住）→ 退後重新對準；重試幾次都不行就先放棄
//    3. 到站：水站限位開關被壓 → 水站用 ESP-NOW 通知 → 停車、開排水、回 READY
//    4. 澆水：喝飽（濕度夠）→ 叫水站停；或水站說澆完了
//    5. 排水：等水流光 → 關排水 → 說 BYE → 後退離開
//  連不上水站 Wi-Fi 或 FTM 量不到時，直接用 IR 找（跟以前一樣）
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
    // 找的過程中隨時可能到站（水站通知或車頭開關）
    if (st_ != IDLE && st_ < WATERING && (b_.link.take(MSG_DOCKED) || dockSwitchPressed())) {
      startDocked();
      return;
    }

    switch (st_) {
      case IDLE:
        say("找水：口渴了（濕度 %.0f%%）", b_.soil.percent());
        daze_.reset();
        scans_ = 0; ftmSteps_ = 0; prevDist_ = -1;
        homeSteps_ = 0; fromHome_ = false;
        tryHops_ = 0; retries_ = 0;
        b_.link.clearAll();
        if (b_.odom.homeValid()) { say("找水：我記得水站在哪，先走回去"); st_ = HOME_PLAN; }
        else if (USE_FTM && b_.link.connected()) { say("找水：先用 Wi-Fi 量距離"); startFtmRound(); }
        else { say("找水：連不到水站 Wi-Fi，直接用 IR 找"); startFullScan(); }
        break;

      // ---------- 里程計回站 ----------
      case HOME_PLAN:
        if (!busy()) planHome();
        break;
      case HOME_TURN:
        if (!busy()) { b_.mover.forward(homeHopMs_); st_ = HOME_HOP; }
        break;
      case HOME_HOP:
        if (!busy()) { b_.mover.pause(HOME_PAUSE_MS); st_ = HOME_PLAN; }
        break;
      case HOME_FACE:
        if (!busy()) startFineScan();
        break;

      // ---------- FTM 階段 ----------
      case FTM_REQ:
        if (!busy()) {
          if (b_.link.startFtm()) { ftmT0_ = millis(); st_ = FTM_WAIT; }
          else ftmResult(false, 0);
        }
        break;
      case FTM_WAIT:
        if (b_.link.ftmDone())                     ftmResult(b_.link.ftmOk(), b_.link.ftmCm());
        else if (millis() - ftmT0_ > FTM_TIMEOUT_MS) ftmResult(false, 0);
        break;
      case FTM_TURN:
        if (!busy()) { b_.mover.forward(ftmHopMs_); st_ = FTM_HOP; }
        break;
      case FTM_HOP:
        if (!busy()) startFtmRound();
        break;

      // ---------- IR 階段 ----------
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
          b_.mover.pause(APPROACH_PAUSE_MS);   // 停一下聽 IR（找水不理人，不用等 PIR）
          b_.ir.beginDwell();
          st_ = CHECK;
        }
        break;
      case CHECK:
        if (!busy()) {
          if (tryHops_ >= DOCK_TRY_HOPS) {          // 有沒有看到 IR 都先退：卡著原地轉會轉不動
            say("找水：好像卡住了，退後一點");
            b_.mover.backward(DOCK_BACK_MS, SLOW_SPEED);
            st_ = BACKOFF;
          } else if (b_.ir.dwellRatio() >= IR_SEEN_RATIO) {
            if (b_.ir.steerDeg() != 0) { b_.mover.turnBy(b_.ir.steerDeg()); st_ = AIM; }
            else hop();
          } else {
            say("找水：咦，訊號不見了，左右看看");
            startFineScan();
          }
        }
        break;
      case BACKOFF:
        if (!busy()) {
          tryHops_ = 0;
          if (++retries_ > DOCK_MAX_RETRIES) giveUp("進不了水站");   // 已經退出來了才放棄
          else { say("找水：重新對準（第 %d 次）", retries_); startFineScan(); }
        }
        break;
      case WANDER_TURN:
        if (!busy()) { b_.mover.forward(WANDER_HOP_MS, SLOW_SPEED); st_ = WANDER_HOP; }
        break;
      case WANDER_HOP:
        if (!busy()) { b_.mover.pause(SHORT_THINK_MS); st_ = WANDER_THINK; }
        break;
      case WANDER_THINK:
        if (!busy()) startFullScan();
        break;

      // ---------- 到站之後 ----------
      case WATERING: {
        // 水站還在送 DOCKED → 代表它沒收到 READY，補送
        if (b_.link.take(MSG_DOCKED) && millis() - lastReady_ > READY_RESEND_MS) {
          b_.link.send(MSG_READY); lastReady_ = millis();
        }
        unsigned long t = millis() - waterStart_;
        if (forced_ && t > FORCED_WATER_MS) { thirsty_ = false; forced_ = false; }
        if (!thirsty_) {
          say("找水：喝飽了！（濕度 %.0f%%）請水站停水", b_.soil.percent());
          b_.link.send(MSG_STOP_WATER);
          startDraining();
        } else if (b_.link.take(MSG_WATER_DONE)) {
          say("找水：水站說澆完了（濕度 %.0f%%）", b_.soil.percent());
          startDraining();
        } else if (t > WATER_TIMEOUT_MS) {
          say("找水：等好久都沒澆完…先離開，晚點再來");
          b_.link.send(MSG_STOP_WATER);
          cooldownUntil_ = millis() + WATER_COOLDOWN_MS;
          startDraining();
        }
        break;
      }
      case DRAINING:
        if (millis() - drainStart_ >= DRAIN_WAIT_MS) {
          b_.drain.close();
          b_.link.send(MSG_BYE);
          say("找水：排水關好了，掰掰水站");
          b_.mover.backward(LEAVE_BACK_MS, SLOW_SPEED);
          st_ = LEAVE;
        }
        break;
      case LEAVE:
        if (!busy()) { b_.link.clearAll(); st_ = IDLE; }
        break;
    }
  }

  // 被緊急停止打斷：如果正在澆水，叫水站停，關排水（免得邊走邊滴）
  void abort() override {
    if (st_ == WATERING || st_ == DRAINING) {
      b_.link.send(MSG_STOP_WATER);
      b_.drain.close();
    }
    st_ = IDLE;
  }

private:
  // 注意：WATERING 之後的狀態要排在最後（step() 開頭用 st_ < WATERING 判斷）
  enum State {
    IDLE,
    HOME_PLAN, HOME_TURN, HOME_HOP, HOME_FACE,
    FTM_REQ, FTM_WAIT, FTM_TURN, FTM_HOP,
    SCAN_PRETURN, SCAN_TURN, SCAN_DWELL, SPACE_OUT, AIM, HOP, CHECK, BACKOFF,
    WANDER_TURN, WANDER_HOP, WANDER_THINK,
    WATERING, DRAINING, LEAVE
  } st_ = IDLE;

  void updateThirst() {
    float p = b_.soil.percent();
    if (!thirsty_ && p < THIRSTY_PCT) thirsty_ = true;
    else if (thirsty_ && !forced_ && p >= SATISFIED_PCT) thirsty_ = false;
  }

  // ---- 里程計回站：朝進場點走一段、重新算（之後加避障繞路也不影響，位置一直有在記）----
  void planHome() {
    if (!b_.odom.homeValid()) { startFullScan(); return; }
    Goal g = goalFrom(b_.odom.pose(), -HOME_APPROACH_CM, 0);
    if (g.distCm <= HOME_ARRIVE_CM) {
      say("找水：到水站前面了，轉過去看 IR");
      fromHome_ = true;
      b_.mover.turnBy(-b_.odom.pose().thDeg);
      st_ = HOME_FACE;
      return;
    }
    if (++homeSteps_ > HOME_MAX_STEPS) {
      b_.odom.invalidate("走好久還沒到");
      startFullScan();
      return;
    }
    float cm = min(g.distCm, HOME_HOP_CM);
    homeHopMs_ = constrain(cm * 1000.0f / HOME_CM_PER_S, 250.0f, 3000.0f);
    say("找水：離水站前面 %.0f cm，轉 %.0f°", g.distCm, g.turnDeg);
    b_.mover.turnBy(g.turnDeg + daze_.jitter());
    st_ = HOME_TURN;
  }

  // ---- FTM ----
  void startFtmRound() { nSamp_ = 0; fails_ = 0; st_ = FTM_REQ; }

  void ftmResult(bool ok, float cm) {
    if (ok) samp_[nSamp_++] = cm; else fails_++;
    if (nSamp_ < FTM_SAMPLES && fails_ < 3) { st_ = FTM_REQ; return; }
    if (nSamp_ == 0) {
      say("找水：Wi-Fi 量不到距離，改用 IR 找");
      startFullScan();
      return;
    }
    ftmDecide(median(samp_, nSamp_));
  }

  void ftmDecide(float d) {
    if (d <= FTM_HANDOFF_CM) {
      say("找水：距離約 %.0f cm，夠近了，改用 IR 對準", d);
      startFullScan();
      return;
    }
    if (++ftmSteps_ > FTM_MAX_STEPS) {
      say("找水：走好久還是很遠（%.0f cm），直接用 IR 找", d);
      startFullScan();
      return;
    }
    float turn;
    if (prevDist_ < 0) {
      turn = 0;
      say("找水：距離約 %.0f cm，先往前試試", d);
    } else if (d < prevDist_ - FTM_NOISE_CM) {
      turn = daze_.jitter() * 0.5f;                       // 變近了 → 大致保持方向
      say("找水：%.0f → %.0f cm，變近了！繼續", prevDist_, d);
    } else if (d > prevDist_ + FTM_NOISE_CM) {
      turn = 180 + daze_.jitter();                        // 變遠了 → 掉頭
      say("找水：%.0f → %.0f cm，走反了，掉頭", prevDist_, d);
    } else {
      turn = randf(60, 120) * (random(2) ? 1 : -1);       // 沒差 → 換個方向試
      say("找水：%.0f → %.0f cm，好像沒差，換個方向", prevDist_, d);
    }
    prevDist_ = d;
    ftmHopMs_ = d > FTM_FAR_CM ? FTM_HOP_LONG_MS : d > FTM_NEAR_CM ? FTM_HOP_MID_MS : FTM_HOP_SHORT_MS;
    b_.mover.turnBy(turn);
    st_ = FTM_TURN;
  }

  static float median(float* a, int n) {
    for (int i = 1; i < n; i++)                // 插入排序（n 很小）
      for (int j = i; j > 0 && a[j] < a[j - 1]; j--) { float t = a[j]; a[j] = a[j - 1]; a[j - 1] = t; }
    return a[n / 2];
  }

  // ---- IR 掃描 ----
  void startFullScan() {
    if (++scans_ > IR_MAX_SCANS) { giveUp("找不到水站"); return; }
    n_ = 360 / IR_SCAN_STEP_DEG; stepDeg_ = IR_SCAN_STEP_DEG;
    startOff_ = 0; circular_ = true; i_ = 0; tryHops_ = 0;
    if (scans_ == 1) say("找水：轉圈圈找 IR 信標");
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
      if (!circular_) { startFullScan(); return; }   // 細掃也沒有 → 整圈重找
      if (fromHome_) { fromHome_ = false; b_.odom.invalidate("記得的位置看不到水站"); }
      // 整圈都沒看到：FTM 有誤差，可能其實還在 IR 範圍外 → 回去用 FTM 再靠近
      if (USE_FTM && b_.link.connected() && ftmSteps_ < FTM_MAX_STEPS) {
        say("找水：IR 看不到，可能還太遠，再用 Wi-Fi 靠近一點");
        prevDist_ = -1;
        startFtmRound();
      } else {
        wander();
      }
      return;
    }

    fromHome_ = false;                              // 看到了，代表記憶沒錯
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

  void hop() { tryHops_++; b_.mover.forward(APPROACH_HOP_MS, SLOW_SPEED); st_ = HOP; }

  void wander() {
    float a = randf(45, 135) * (random(2) ? 1 : -1);
    say("找水：沒看到水站…換個地方再找");
    b_.mover.turnBy(a);
    st_ = WANDER_TURN;
  }

  void giveUp(const char* why) {
    say("找水：%s，先休息 %lu 秒", why, WATER_COOLDOWN_MS / 1000);
    cooldownUntil_ = millis() + WATER_COOLDOWN_MS;
    b_.mover.stop();
    st_ = IDLE;
  }

  // ---- 到站 ----
  void startDocked() {
    b_.mover.hardStop();
    b_.odom.setHome();                              // 停在站上 → 位置歸零
    b_.drain.open();
    b_.link.send(MSG_READY);
    lastReady_ = waterStart_ = millis();
    say("找水：到站了！停車、打開排水，請水站澆水");
    st_ = WATERING;
  }

  void startDraining() {
    drainStart_ = millis();
    say("找水：等集水盤的水流光（%lu 秒）", DRAIN_WAIT_MS / 1000);
    st_ = DRAINING;
  }

  Daze daze_;
  bool thirsty_ = false, forced_ = false, circular_ = true;
  float ratio_[24] = {0};
  float samp_[FTM_SAMPLES] = {0};
  int n_ = 0, i_ = 0, scans_ = 0, tryHops_ = 0, retries_ = 0, nSamp_ = 0, fails_ = 0, ftmSteps_ = 0;
  float stepDeg_ = 0, startOff_ = 0, pendingTurn_ = 0, prevDist_ = -1;
  unsigned long cooldownUntil_ = 0, waterStart_ = 0, drainStart_ = 0, lastReady_ = 0;
  unsigned long ftmT0_ = 0, ftmHopMs_ = 0, homeHopMs_ = 0;
  int homeSteps_ = 0;
  bool fromHome_ = false;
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
          thinks_ = 0;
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

  // 停下來讓光感穩定；每 PIR_LOOK_EVERY 次才長停，讓 PIR 有機會看到人
  void think() {
    bool look = (thinks_++ % PIR_LOOK_EVERY) == 0;
    b_.mover.pause(look ? LOOK_PAUSE_MS : SHORT_THINK_MS);
    st_ = THINK;
  }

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
  int iter_ = 0, thinks_ = 0;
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
