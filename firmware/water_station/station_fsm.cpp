// 流程見 water_station_firmware_architecture.md 第 2 節；硬體模組只做事，什麼時候做由這裡決定
#include "station_fsm.h"
#include "config.h"
#include "ir_beacon.h"
#include "dock_sensor.h"
#include "pump.h"
#include "link.h"

static const char *NAMES[] = {"IDLE", "DOCKED", "WATERING", "DRAINING", "RELEASING", "FAULT"};

static StationState state = ST_IDLE;
static uint32_t     enteredAt = 0;
static uint32_t     sentAt = 0;       // 上次送 DOCKED / WATER_DONE 的時間
static bool         watered = false;  // 這一趟開過水泵了：FAULT 後要等車子離開，避免澆兩次

static void send(MsgType t) { linkSend(t); sentAt = millis(); }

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

  switch (state) {
    case ST_IDLE:
      if (docked) { linkClear(); send(MSG_DOCKED); go(ST_DOCKED); }
      break;

    case ST_DOCKED:  // 安全規則 1：壓住 + 車子回 READY 才開水泵
      if (!docked) go(ST_FAULT);
      else if (linkTake(MSG_READY)) { pumpStart(WATER_MS); watered = true; go(ST_WATERING); }
      else if (elapsed >= READY_TIMEOUT_MS) {
        Serial.println("[link] 車子沒回 READY（車子要在找水狀態才會回）");
        go(ST_FAULT);
      }
      else if (millis() - sentAt >= RESEND_MS) send(MSG_DOCKED);
      break;

    case ST_WATERING:
      if (!docked) {  // 安全規則 2：車子跑掉就停水，也告訴車子不用等了
        pumpStop();
        send(MSG_WATER_DONE);
        go(ST_FAULT);
      } else if (linkTake(MSG_STOP_WATER) || !pumpRunning()) {  // 喝飽了，或時間到
        pumpStop();
        send(MSG_WATER_DONE);
        go(ST_DRAINING);
      }
      break;

    case ST_DRAINING:  // 車子等水流光、關閥、送 BYE 後倒車；沒收到 BYE 也照樣往下
      if (!docked) go(ST_IDLE);
      else if (linkTake(MSG_BYE) || elapsed >= DRAIN_TIMEOUT_MS) go(ST_RELEASING);
      else if (millis() - sentAt >= RESEND_MS) send(MSG_WATER_DONE);  // 防漏收，車子重複收到沒關係
      break;

    case ST_RELEASING:
      if (!docked) go(ST_IDLE);
      break;

    case ST_FAULT:  // 還沒澆水（例如車子沒回 READY）→ 回 IDLE 重試；澆過了 → 等車子離開
      if (elapsed >= FAULT_RESET_MS && (!watered || !docked)) go(ST_IDLE);
      break;
  }
}

StationState fsmState() { return state; }
const char  *fsmStateName() { return NAMES[state]; }
