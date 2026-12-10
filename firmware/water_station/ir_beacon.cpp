// 分級信標，一個 frame（約 43 ms）：
//   L3 ×3 → L2 ×3 → L1 ×3 → L0 ×12 → 停 12 ms
//   每個脈衝 = 38 kHz 發 IR_LEVEL_MARK_US[k]、停 600 µs（TSOP AGC 會壓掉連續載波，所以要分段）
// 弱的先發：剛停完 12 ms，TSOP 的增益最高，最容易收到弱訊號。
// 強度靠 duty 調：duty 越小，38 kHz 基頻越弱（約 ∝ sin(π·duty)）。
// 車子越靠近，收得到的級數越弱 → 依收到的最弱一級減速。
// shortcut: 用 micros() 在 loop() 裡切換，loop 卡超過約 150 µs 時脈衝會變長、被車子判錯級；不準時改用硬體 timer 中斷
#include "ir_beacon.h"
#include "config.h"

static const uint32_t SPACE_US = 600, GAP_US = 12000;

static bool     enabled = false;
static int8_t   lvl     = IR_LEVELS - 1;  // 目前在發哪一級；-1 = frame 尾的長停
static uint8_t  pulse   = 0;
static bool     mark    = true;
static uint32_t stepAt  = 0;

static void output() { ledcWrite(IR_PIN, lvl >= 0 && mark ? IR_LEVEL_DUTY[lvl] : 0); }

static uint32_t stepLen() { return lvl < 0 ? GAP_US : mark ? IR_LEVEL_MARK_US[lvl] : SPACE_US; }

static void advance() {
  if (lvl < 0)    { lvl = IR_LEVELS - 1; pulse = 0; mark = true; return; }
  if (mark)       { mark = false; return; }
  mark = true;
  if (++pulse >= IR_LEVEL_PULSES[lvl]) { pulse = 0; lvl--; }
}

void irBegin() {
  ledcAttach(IR_PIN, 38000, 8);
  ledcWrite(IR_PIN, 0);
}

void irEnable(bool on) {
  if (on == enabled) return;
  enabled = on;
  lvl = IR_LEVELS - 1; pulse = 0; mark = true;
  stepAt = micros();
  if (on) output(); else ledcWrite(IR_PIN, 0);
}

void irUpdate() {
  if (!enabled || micros() - stepAt < stepLen()) return;
  stepAt += stepLen();
  advance();
  output();
}
