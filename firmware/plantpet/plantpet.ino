/*
 * PlantPet 主程式
 * 硬體：GOOUUU ESP32-S3 + TB6612FNG + N20-210 ×2（差速）
 *      光敏電阻 ×4、電容式土壤濕度、HC-SR501 PIR、IR 接收頭、排水舵機
 *      水站：另一片 ESP32（Wi-Fi AP + FTM + ESP-NOW），程式在 firmware/station
 * 環境：Arduino IDE，esp32 開發板套件 3.x
 *
 * 架構：
 *   config.h     腳位與所有參數
 *   motion.h     馬達（非阻塞、平滑加減速）
 *   sensors.h    感測器
 *   circadian.h  日照節律：白天/晚上、今天曬了多久
 *   comms.h      跟水站通訊：Wi-Fi FTM 測距、ESP-NOW 訊息
 *   behaviors.h  行為狀態機：找水／互動／找光／休息
 *   本檔         開機流程、模式、優先權仲裁、序列埠指令
 *
 * 優先權（高 → 低）：
 *   0. 緊急停止（序列埠 x 或空白鍵、BOOT 鍵）── 立刻煞車，什麼都不做
 *   1. 找水（土壤太乾 → FTM 縮短距離 → IR 對準 → 到站排水澆水）── 口渴時不理人
 *   2. 跟人互動（PIR 偵測到人 → 打招呼一下下，再繼續）
 *   3. 找光（亮度不在最適區間；晚上不找、今天曬夠了不追光）
 *   4. 休息（白天偶爾慢慢擺動，晚上睡覺）
 *
 * 序列埠（115200）：按 h 看指令
 */
#include "config.h"
#include "motion.h"
#include "sensors.h"
#include "behaviors.h"
#include <ArduinoOTA.h>
#include <WebServer.h>

// ---------- 硬體物件 ----------
Drive        drive;
Mover        mover(drive);
LightSensors light;
SoilSensor   soil;
PirSensor    pir;
IrBeacon     ir;
StopButton   stopBtn;
Circadian    circ(light);
Link         stationLink;
DrainServo   drain;
Body body{drive, mover, light, soil, pir, ir, circ, stationLink, drain};

// ---------- 行為（陣列順序就是優先權） ----------
WaterBehavior    waterB(body);
InteractBehavior interactB(body);
LightBehavior    lightB(body);
RestBehavior     restB(body);
Behavior* const PRIORITY[] = { &waterB, &interactB, &lightB, &restB };
Behavior* active = nullptr;

// ---------- 模式 ----------
enum class Mode { BOOTING, AUTO, MANUAL, ESTOP };
Mode mode = Mode::BOOTING;

const char* modeName(Mode m) {
  switch (m) {
    case Mode::BOOTING: return "開機暖機";
    case Mode::AUTO:    return "自主";
    case Mode::MANUAL:  return "手動";
    case Mode::ESTOP:   return "緊急停止";
  }
  return "?";
}

void releaseActive() {
  if (active) active->abort();
  active = nullptr;
}

void emergencyStop(const char* why) {
  mover.hardStop();
  releaseActive();
  mode = Mode::ESTOP;
  say("■ 緊急停止（%s）。按 g 或 BOOT 鍵恢復", why);
}

void resume() {
  mover.hardStop();
  releaseActive();
  mode = pir.warmedUp() ? Mode::AUTO : Mode::BOOTING;
  say("▶ 恢復：%s模式", modeName(mode));
}

// ---------- 開機：PIR 暖機時不動，暖完伸個懶腰 ----------
void bootStep() {
  static unsigned long lastMsg = 0;
  static int stage = 0;
  if (!pir.warmedUp()) {
    if (millis() - lastMsg >= 5000) {
      lastMsg = millis();
      say("PIR 暖機中…還要 %lu 秒", pir.warmupLeftMs() / 1000 + 1);
    }
    return;
  }
  switch (stage) {
    case 0: say("睡醒了～伸個懶腰"); mover.turnBy(20, SLOW_SPEED); stage = 1; break;
    case 1: if (!mover.busy()) { mover.turnBy(-20, SLOW_SPEED); stage = 2; } break;
    default:
      if (!mover.busy()) { mode = Mode::AUTO; stage = 0; say("開始自主模式"); }
      break;
  }
}

// ---------- 自主模式：由高到低問誰要控制 ----------
void autoStep() {
  Behavior* winner = nullptr;
  for (Behavior* b : PRIORITY) {
    if (b->wantsControl()) { winner = b; break; }
  }
  if (winner != active) {
    say("[%s] → [%s]", active ? active->name() : "-", winner->name());
    if (active) active->abort();
    mover.stop();
    active = winner;
  }
  active->step();
}

// ---------- 狀態列印 ----------
void printStatus() {
  const LightReading& r = circ.reading();
  say("模式=%s 行為=%s 輪子 L=%d R=%d", modeName(mode), active ? active->name() : "-", drive.left(), drive.right());
  say("光 左前%.0f 左後%.0f 右後%.0f 右前%.0f | 平均 %.0f（目標 %.0f~%.0f）方向 %.0f° 對比 %.2f",
      r.v[0], r.v[1], r.v[2], r.v[3], r.avg, LIGHT_LOW, LIGHT_HIGH, r.dirDeg, r.contrast);
  say("土壤 %.0f%%（raw %d）口渴=%s | PIR=%s%s 靜止 %lums | IR 比例 %.2f（1:%.2f 2:%.2f）",
      soil.percent(), soil.raw(), waterB.thirsty() ? "是" : "否",
      pir.high() ? "HIGH" : "low", pir.warmedUp() ? "" : "(暖機中)", drive.stillFor(),
      ir.ratio(), ir.ratio1(), ir.ratio2());
  say("熱點 Wi-Fi：%s | 排水：%s", stationLink.connected() ? "已連線" : "未連線", drain.isOpen() ? "開" : "關");
  say("%s | 今天日照 %.1f / %.1f 小時%s | msPerDeg=%.2f",
      circ.isNight() ? "晚上" : "白天", circ.doseHours(), LIGHT_QUOTA_HOURS,
      circ.quotaMet() ? "（夠了）" : "", msPerDeg);
}

// ---------- 狀態網頁：http://<熱點網段>.CAR_HOST（水站 .50 那頁也會一起顯示車子） ----------
// / 給網頁，/status 給 JSON，網頁每 2 秒抓一次；只讀，不能控制車子
WebServer web(80);

// 跟水站 web.cpp 的網頁一樣：把 /status 的每個欄位列成表格
const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="zh-Hant"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>PlantPet</title>
<style>body{font-family:system-ui,sans-serif;max-width:480px;margin:1rem auto;padding:0 1rem}
table{border-collapse:collapse;width:100%}td{padding:.4rem .5rem;border-bottom:1px solid #ddd}
td:first-child{color:#555;width:40%}#err{color:#b00}</style></head>
<body><h1 id="t">PlantPet</h1><table id="s"></table><p id="err"></p>
<script>
async function tick(){
  try{
    const j=await (await fetch('/status')).json();
    document.getElementById('t').textContent=j['裝置'];
    const s=document.getElementById('s');s.textContent='';
    for(const k in j){const r=s.insertRow();r.insertCell().textContent=k;r.insertCell().textContent=j[k];}
    document.getElementById('err').textContent='';
  }catch(e){document.getElementById('err').textContent='連不上，重試中…';}
}
tick();setInterval(tick,2000);
</script></body></html>)HTML";

void webStatus() {
  const LightReading& r = circ.reading();
  char buf[900];
  snprintf(buf, sizeof buf,
    "{\"裝置\":\"車子\",\"模式\":\"%s\",\"行為\":\"%s\",\"輪子\":\"L %d / R %d\","
    "\"亮度\":\"%.0f（目標 %.0f~%.0f）\",\"最亮方向\":\"%.0f°\",\"光感 左前/左後/右後/右前\":\"%.0f / %.0f / %.0f / %.0f\","
    "\"土壤\":\"%.0f%%（raw %d）\",\"口渴\":\"%s\",\"PIR\":\"%s%s\","
    "\"IR 比例\":\"%.2f（1:%.2f 2:%.2f）\",\"排水\":\"%s\","
    "\"晝夜\":\"%s\",\"今天日照\":\"%.1f / %.1f 小時\",\"Wi-Fi\":\"%d dBm\",\"開機\":\"%lu 秒\"}",
    modeName(mode), active ? active->name() : "-", drive.left(), drive.right(),
    r.avg, LIGHT_LOW, LIGHT_HIGH, r.dirDeg, r.v[0], r.v[1], r.v[2], r.v[3],
    soil.percent(), soil.raw(), waterB.thirsty() ? "是" : "否",
    pir.high() ? "HIGH" : "low", pir.warmedUp() ? "" : "（暖機中）",
    ir.ratio(), ir.ratio1(), ir.ratio2(), drain.isOpen() ? "開" : "關",
    circ.isNight() ? "晚上" : "白天", circ.doseHours(), LIGHT_QUOTA_HOURS,
    WiFi.RSSI(), millis() / 1000);
  web.sendHeader("Access-Control-Allow-Origin", "*");   // 讓水站的合併頁讀得到
  web.send(200, "application/json; charset=utf-8", buf);
}

void printHelp() {
  Serial.println(F(
    "\n=== PlantPet 指令 ===\n"
    "  x / 空白  緊急停止（任何時候都有效）\n"
    "  g         恢復自主模式\n"
    "  m         切換手動模式\n"
    "  w a s d   手動：前 左 後 右（每次走一小段會自己停）\n"
    "  t         手動：原地轉一圈，用來校正角度\n"
    "  o         手動：排水舵機 開 / 關\n"
    "  f         量一次到水站的 FTM 距離\n"
    "  [ ]       轉一圈不夠/太多 → msPerDeg -0.2 / +0.2\n"
    "  k         測試：假裝口渴，強制去找水站\n"
    "  n         測試：切換白天 / 晚上\n"
    "  q         測試：今天日照 夠了 / 歸零\n"
    "  p         印出所有感測器狀態\n"
    "  h         顯示這個說明\n"));
}

// ---------- 序列埠指令 ----------
bool ftmTestPending = false;
unsigned long ftmTestAt = 0;

void checkFtmTest() {   // 指令 f 的結果（非阻塞）
  if (!ftmTestPending) return;
  if (stationLink.ftmDone()) {
    ftmTestPending = false;
    if (stationLink.ftmOk()) say("FTM：約 %.0f cm（已扣 FTM_OFFSET_CM）", stationLink.ftmCm());
    else say("FTM：量測失敗");
  } else if (millis() - ftmTestAt > FTM_TIMEOUT_MS) {
    ftmTestPending = false;
    say("FTM：逾時");
  }
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'x': case ' ': emergencyStop("序列埠"); break;
      case 'g': resume(); break;
      case 'm':
        if (mode == Mode::MANUAL) { resume(); }
        else { mover.hardStop(); releaseActive(); mode = Mode::MANUAL; say("手動模式：w a s d / t"); }
        break;
      case 'w': case 'a': case 's': case 'd': case 't':
        if (mode != Mode::MANUAL) { say("先按 m 進手動模式"); break; }
        if (c == 'w') mover.forward(MANUAL_MOVE_MS);
        if (c == 's') mover.backward(MANUAL_MOVE_MS);
        if (c == 'a') mover.turnBy(30);
        if (c == 'd') mover.turnBy(-30);
        if (c == 't') { mover.spin(360 * msPerDeg, true); say("轉一圈（%lums），看是不是剛好回到原位", (unsigned long)(360 * msPerDeg)); }
        break;
      case 'o':
        if (mode != Mode::MANUAL) { say("先按 m 進手動模式"); break; }
        if (drain.isOpen()) drain.close(); else drain.open();
        say("排水：%s", drain.isOpen() ? "開" : "關");
        break;
      case 'f':
        if (ftmTestPending) break;
        if (stationLink.startFtm()) { ftmTestPending = true; ftmTestAt = millis(); say("FTM 量測中…"); }
        else say("FTM：還沒連上水站 Wi-Fi");
        break;
      case '[': msPerDeg = max(1.0f, msPerDeg - 0.2f); say("msPerDeg = %.2f", msPerDeg); break;
      case ']': msPerDeg += 0.2f; say("msPerDeg = %.2f", msPerDeg); break;
      case 'k': waterB.forceThirsty(); say("測試：假裝口渴"); break;
      case 'n': circ.debugToggleNight(); break;
      case 'q': circ.debugToggleQuota(); break;
      case 'p': printStatus(); break;
      case 'h': printHelp(); break;
      default: break;   // 換行等字元忽略
    }
  }
}

// =====================================================================
void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  randomSeed(esp_random());

  drive.begin();
  light.begin();
  soil.begin();
  pir.begin();
  ir.begin();
  stopBtn.begin();
  dockSwitchBegin();
  circ.begin();
  drain.begin();
  stationLink.begin();

  // OTA：上傳中 loop() 會停住（馬達計時也停）→ 開始前先緊急停止、關排水；失敗的話停在 ESTOP，按 g 恢復
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([] { emergencyStop("OTA 更新"); drain.close(); });
  ArduinoOTA.onError([](ota_error_t e) { say("OTA 失敗（%u）", e); });
  ArduinoOTA.begin();

  web.on("/", [] { web.send_P(200, "text/html; charset=utf-8", WEB_PAGE); });
  web.on("/status", webStatus);
  web.begin();

  delay(300);
  say("PlantPet 開機！按 h 看指令");
}

void loop() {
  ArduinoOTA.handle();
  stationLink.update();   // 熱點斷線或連不上 → 換下一個
  web.handleClient();
  // 底層每圈都要跑（馬達計時、加減速、IR 取樣、土壤平滑）
  mover.update();
  ir.update();
  soil.update();
  circ.update();
  drain.update();
  checkFtmTest();

  // 0. 停止指令最優先
  handleSerial();
  if (stopBtn.pressed()) {
    if (mode == Mode::ESTOP) resume(); else emergencyStop("BOOT 鍵");
  }

  switch (mode) {
    case Mode::ESTOP:   return;          // 什麼都不做
    case Mode::MANUAL:  return;          // 只聽序列埠
    case Mode::BOOTING: bootStep(); return;
    case Mode::AUTO:    autoStep(); return;
  }
}
