/*
 * PlantPet 水站 v1
 * 環境：Arduino IDE，esp32 開發板套件 3.x，NodeMCU-32S
 * 架構說明：water_station_firmware_architecture.md
 * 全部非阻塞：loop() 裡不要 delay()，不然 IR 信標會斷。
 */
#include <WiFi.h>
#include <ArduinoOTA.h>
#include "config.h"
#include "pump.h"
#include "ir_beacon.h"
#include "dock_sensor.h"
#include "link.h"
#include "station_fsm.h"
#include "web.h"

static void ledUpdate() {
  StationState s = fsmState();
  uint32_t t = millis();
  bool on = s == ST_FAULT ? (t / 100) % 2     // 快閃：故障
          : s == ST_IDLE  ? (t / 500) % 2     // 慢閃：等車
          : true;                             // 恆亮：車在站上
  digitalWrite(LED_PIN, on);
}

// 序列埠測試指令（量流量用）：「p 3000」開水泵 3 秒（仍受 PUMP_MAX_MS 限制）、「s」立刻關
// 注意：手動指令不檢查是否到站
static void serialUpdate() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.startsWith("p ")) {
    uint32_t ms = cmd.substring(2).toInt();
    pumpStart(ms);
    Serial.printf("[pump] on %lu ms\n", (unsigned long)min(ms, (uint32_t)PUMP_MAX_MS));
  } else if (cmd == "s") {
    pumpStop();
    Serial.println("[pump] off");
  }
}

void setup() {
  pumpBegin();  // 第一件事：水泵 Gate 拉 LOW
  Serial.begin(115200);
  Serial.setTimeout(20);  // readStringUntil 不要卡住 loop()
  pinMode(LED_PIN, OUTPUT);
  irBegin();
  dockBegin();
  if (!linkBegin()) Serial.println("[link] ESP-NOW init failed");  // 失敗時每次到站都會 ACK 逾時 → FAULT
  Serial.printf("[station] MAC %s\n", WiFi.macAddress().c_str());  // 填到車子的程式裡

  // OTA：水站連上電腦熱點後，Arduino IDE 選網路埠 plantpet-station（或序列埠印出的 IP）上傳
  // 上傳中 loop() 會停住、水泵計時也停 → 開始前先關水泵和 IR；更新完會自動重開機
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([] { pumpStop(); irEnable(false); Serial.println("[ota] 開始更新，水泵已關"); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("[ota] 失敗 %u\n", e); });
  ArduinoOTA.begin();
  webBegin();   // 狀態網頁 http://plantpet-station.local

  fsmBegin();
}

void loop() {
  ArduinoOTA.handle();
  irUpdate();
  dockUpdate();
  pumpUpdate();
  linkUpdate();
  fsmUpdate();
  ledUpdate();
  serialUpdate();
  webUpdate();
}
