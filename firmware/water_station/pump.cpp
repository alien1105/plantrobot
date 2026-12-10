#include "pump.h"
#include "config.h"

static bool     running = false;
static uint32_t startAt = 0, runMs = 0;

void pumpBegin() {
  digitalWrite(PUMP_PIN, LOW);
  pinMode(PUMP_PIN, OUTPUT);
  digitalWrite(PUMP_PIN, LOW);
}

void pumpStart(uint32_t ms) {
  runMs = min(ms, (uint32_t)PUMP_MAX_MS);  // 硬上限：誰叫都擋
  startAt = millis();
  running = true;
  digitalWrite(PUMP_PIN, HIGH);
}

void pumpStop() {
  digitalWrite(PUMP_PIN, LOW);
  running = false;
}

void pumpUpdate() {
  if (running && millis() - startAt >= runMs) pumpStop();
}

bool pumpRunning() { return running; }
