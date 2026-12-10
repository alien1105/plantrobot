/*
 * PlantPet 水站 v1
 * 環境：Arduino IDE，esp32 開發板套件 3.x，NodeMCU-32S
 * 架構說明：water_station_firmware_architecture.md
 * 全部非阻塞：loop() 裡不要 delay()，不然 IR 信標會斷。
 */
#include <WiFi.h>
#include "config.h"
#include "pump.h"
#include "ir_beacon.h"
#include "dock_sensor.h"
#include "link.h"
#include "station_fsm.h"

static void ledUpdate() {
  StationState s = fsmState();
  uint32_t t = millis();
  bool on = s == ST_FAULT ? (t / 100) % 2     // 快閃：故障
          : s == ST_IDLE  ? (t / 500) % 2     // 慢閃：等車
          : true;                             // 恆亮：車在站上
  digitalWrite(LED_PIN, on);
}

void setup() {
  pumpBegin();  // 第一件事：水泵 Gate 拉 LOW
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  irBegin();
  dockBegin();
  if (!linkBegin()) Serial.println("[link] ESP-NOW init failed");  // 失敗時每次到站都會 ACK 逾時 → FAULT
  Serial.printf("[station] MAC %s\n", WiFi.macAddress().c_str());  // 填到車子的程式裡
  fsmBegin();
}

void loop() {
  irUpdate();
  dockUpdate();
  pumpUpdate();
  linkUpdate();
  fsmUpdate();
  ledUpdate();
}
