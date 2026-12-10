// 分段 38 kHz：發 600 µs、停 600 µs ×10，再停 50 ms（TSOP AGC 會壓掉連續載波）
// shortcut: 只做「有沒有收到」的簡單信標，車子要分辨水站 ID 時改成 IRremote NEC 碼
#include "ir_beacon.h"
#include "config.h"

static const uint32_t MARK_US = 600, SPACE_US = 600, GAP_US = 50000;
static const uint8_t  PULSES  = 10;

static bool     enabled = false;
static uint8_t  step    = 0;      // 0..2*PULSES-1：偶數=發、奇數=停；2*PULSES=長停
static uint32_t stepAt  = 0;

static void carrier(bool on) { ledcWrite(IR_PIN, on ? 128 : 0); }  // 8-bit，50% duty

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
