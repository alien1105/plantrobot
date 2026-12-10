// 「穩定 300 ms 才換狀態」已涵蓋 50 ms 去彈跳，所以只做一層
#include "dock_sensor.h"
#include "config.h"

static bool     docked  = false;
static bool     lastRaw = false;
static uint32_t rawSince = 0;

void dockBegin() {
  pinMode(ENDSTOP_PIN, ENDSTOP_ACTIVE_LEVEL == LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
}

void dockUpdate() {
  bool raw = digitalRead(ENDSTOP_PIN) == ENDSTOP_ACTIVE_LEVEL;
  if (raw != lastRaw) { lastRaw = raw; rawSince = millis(); }
  if (raw != docked && millis() - rawSince >= DOCK_CONFIRM_MS) docked = raw;
}

bool dockIsDocked() { return docked; }
