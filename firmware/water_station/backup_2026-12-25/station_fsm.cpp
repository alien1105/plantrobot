// 流程見 water_station_firmware_architecture.md 第 2 節；硬體模組只做事，什麼時候做由這裡決定
#include "station_fsm.h"
#include "config.h"
#include "ir_beacon.h"
#include "dock_sensor.h"
#include "pump.h"
#include "link.h"

static const char *NAMES[] = {"IDLE", "DOCKED", "WATERING", "SOAKING", "DRAINING", "RELEASING", "FAULT"};

static StationState state = ST_IDLE;
static uint32_t     enteredAt = 0;
static bool         watered = false;  // 這一趟開過水泵了：FAULT 後要等車子離開，避免澆兩次

static void go(StationState s) {
  Serial.printf("[fsm] %s -> %s\n", NAMES[state], NAMES[s]);
  state = s;
  enteredAt = millis();
  irEnable(s == ST_IDLE || s == ST_FAULT);  // 到站到離站之間關 IR
  if (s == ST_FAULT) pumpStop();
  if (s == ST_IDLE) watered = false;
}

void fsmBegin() { go(ST_IDLE); }

void fsmUpdate() {
  uint32_t elapsed = millis() - enteredAt;
  bool docked = dockIsDocked();

  // 到站後、離站前車子跑掉：不論在哪一步都關水泵進 FAULT
  if (!docked && (state == ST_DOCKED || state == ST_WATERING || state == ST_SOAKING || state == ST_DRAINING)) {
    go(ST_FAULT);
    return;
  }

  switch (state) {
    case ST_IDLE:
      if (docked) { linkSend(MSG_DOCKED, 0); go(ST_DOCKED); }
      break;

    case ST_DOCKED:  // 安全規則 1：壓住 + 車子回 ACK 才開水泵
      if (linkStatus() == LINK_ACKED)       { pumpStart(WATER_MS); watered = true; go(ST_WATERING); }
      else if (linkStatus() == LINK_FAILED) go(ST_FAULT);
      break;

    case ST_WATERING:
      if (!pumpRunning()) go(ST_SOAKING);
      break;

    case ST_SOAKING:
      if (elapsed >= SOAK_MS) { linkTakeDrainDone(); linkSend(MSG_OPEN_DRAIN, DRAIN_SEC); go(ST_DRAINING); }
      break;

    case ST_DRAINING:  // 沒回 DRAIN_DONE 也照樣往下
      if (linkTakeDrainDone() || elapsed >= DRAIN_TIMEOUT_MS) go(ST_RELEASING);
      break;

    case ST_RELEASING:
      if (!docked) go(ST_IDLE);
      break;

    case ST_FAULT:  // 還沒澆水（例如 ACK 逾時）→ 回 IDLE 重試；澆過了 → 等車子離開
      if (elapsed >= FAULT_RESET_MS && (!watered || !docked)) go(ST_IDLE);
      break;
  }
}

StationState fsmState() { return state; }
const char  *fsmStateName() { return NAMES[state]; }
