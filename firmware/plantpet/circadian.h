#pragma once
// =====================================================================
//  日照節律：沒有時鐘，靠光感自己判斷
//    - 白天 / 晚上（持續暗一段時間才算晚上，避免被影子或關燈一下騙到）
//    - 今天累積了多少「足夠亮」的時間，夠了就不追光
//  也負責定時讀光感，其他行為直接拿最新讀值，不用各自再讀
// =====================================================================
#include "config.h"
#include "sensors.h"

class Circadian {
public:
  explicit Circadian(LightSensors& l) : light_(l) {}

  void begin() { last_ = light_.read(); lastPoll_ = millis(); }

  void update() {
    unsigned long now = millis();
    if (now - lastPoll_ < CIRCADIAN_POLL_MS) return;
    double dt = (now - lastPoll_) * (double)CIRCADIAN_TIME_SCALE;
    lastPoll_ = now;
    last_ = light_.read();

    dayMs_ += dt;
    if (!night_) {
      darkMs_ = last_.avg < NIGHT_LEVEL ? darkMs_ + dt : 0;
      if (darkMs_ >= NIGHT_CONFIRM_MS) {
        night_ = true; brightMs_ = 0;
        say("🌙 天黑了，晚安（今天曬了 %.1f 小時）", doseHours());
      }
      if (last_.avg >= LIGHT_LOW) {
        bool was = quotaMet();
        doseMs_ += dt;
        if (!was && quotaMet()) say("☀ 今天曬夠了（%.1f 小時），不追光了", doseHours());
      }
      if (dayMs_ >= MAX_DAY_MS) newDay("一整天都沒天黑，當作新的一天");
    } else {
      brightMs_ = last_.avg > DAY_LEVEL ? brightMs_ + dt : 0;
      if (brightMs_ >= DAY_CONFIRM_MS) { night_ = false; darkMs_ = 0; newDay("🌅 天亮了，早安"); }
    }
  }

  const LightReading& reading() const { return last_; }
  bool  isNight()   const { return night_; }
  bool  quotaMet()  const { return doseHours() >= LIGHT_QUOTA_HOURS; }
  float doseHours() const { return doseMs_ / 3600000.0; }

  // ---- 測試用 ----
  void debugToggleNight() {
    night_ = !night_; darkMs_ = brightMs_ = 0;
    if (night_) say("（測試）切換成晚上"); else newDay("（測試）切換成白天");
  }
  void debugToggleQuota() {
    doseMs_ = quotaMet() ? 0 : LIGHT_QUOTA_HOURS * 3600000.0;
    say("（測試）今天日照 = %.1f 小時", doseHours());
  }

private:
  void newDay(const char* msg) { doseMs_ = 0; dayMs_ = 0; say("%s", msg); }

  LightSensors& light_;
  LightReading last_{};
  bool night_ = false;
  double doseMs_ = 0, darkMs_ = 0, brightMs_ = 0, dayMs_ = 0;
  unsigned long lastPoll_ = 0;
};
