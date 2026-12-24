// 信標：全功率 38 kHz（50% duty），發 600 µs、停 600 µs ×20，再停 12 ms（一輪約 36 ms）
// 跟 firmware/station_beacon 一樣的格式，車子收到時「收到比例」約 0.33
// TSOP 的 AGC 會壓掉連續載波，所以要分段發
// shortcut: 用 micros() 在 loop() 裡切換，loop 卡住時脈衝會變長；車子只看比例，影響不大
#include "ir_beacon.h"
#include "config.h"

static const uint32_t MARK_US = 600, SPACE_US = 600, GAP_US = 12000;
static const uint8_t  PULSES  = 20;

static bool     enabled = false;
static uint8_t  step    = 0;      // 0..2*PULSES-1：偶數=發、奇數=停；2*PULSES=長停
static uint32_t stepAt  = 0;

static void carrier(bool on) { ledcWrite(IR_PIN, on ? 128 : 0); }

void irBegin() {
  ledcAttach(IR_PIN, 38000, 8);
  carrier(false);
}

void irEnable(bool on) {
  if (on == enabled) return;
  enabled = on;
  step = 0;
  stepAt = micros();
  carrier(on);
}

void irUpdate() {
  if (!enabled) return;
  uint32_t len = step == 2 * PULSES ? GAP_US : (step % 2 ? SPACE_US : MARK_US);
  if (micros() - stepAt < len) return;
  stepAt += len;
  step = step == 2 * PULSES ? 0 : step + 1;
  carrier(step < 2 * PULSES && step % 2 == 0);
}
