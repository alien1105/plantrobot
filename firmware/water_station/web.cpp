// 狀態網頁：/ 給網頁，/status 給 JSON，網頁每 2 秒抓一次
// 處理一個請求約幾 ms，那一下 IR 脈衝會變長（可能被車子判錯級一次）；所以只讀不控制、也不要刷太快
#include "web.h"
#include "config.h"
#include "dock_sensor.h"
#include "pump.h"
#include "link.h"
#include "station_fsm.h"
#include <WiFi.h>
#include <WebServer.h>

static WebServer server(80);

// 合併頁：水站自己的 /status ＋ 車子的 /status（車子有開 CORS），各列成一個表格
static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="zh-Hant"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>PlantPet</title>
<style>body{font-family:system-ui,sans-serif;max-width:480px;margin:1rem auto;padding:0 1rem}
table{border-collapse:collapse;width:100%}td{padding:.4rem .5rem;border-bottom:1px solid #ddd}
td:first-child{color:#555;width:40%}.err{color:#b00}</style></head>
<body><h1>PlantPet</h1>
<h2>水站</h2><table id="s1"></table><p class="err" id="e1"></p>
<h2>車子</h2><table id="s2"></table><p class="err" id="e2"></p>
<script>
async function show(url,t,e){
  try{
    const j=await (await fetch(url,{signal:AbortSignal.timeout(1500)})).json();
    const s=document.getElementById(t);s.textContent='';
    for(const k in j){if(k==='裝置')continue;const r=s.insertRow();r.insertCell().textContent=k;r.insertCell().textContent=j[k];}
    document.getElementById(e).textContent='';
  }catch(_){document.getElementById(e).textContent='連不上，重試中…';}
}
function tick(){show('/status','s1','e1');show(')HTML" CAR_STATUS_URL R"HTML(','s2','e2');}
tick();setInterval(tick,2000);
</script></body></html>)HTML";

static const char *msgName(uint8_t t) {
  switch (t) {
    case MSG_READY:      return "READY";
    case MSG_STOP_WATER: return "STOP_WATER";
    case MSG_BYE:        return "BYE";
    default:             return "其他";
  }
}

static void handleStatus() {
  char link[64];
  if (linkLastType() == 0) snprintf(link, sizeof link, "還沒收到過車子的訊息");
  else snprintf(link, sizeof link, "%s（%lu 秒前）", msgName(linkLastType()), (unsigned long)((millis() - linkLastAt()) / 1000));
  char buf[500];
  snprintf(buf, sizeof buf,
    "{\"裝置\":\"水站\",\"狀態\":\"%s\",\"車子到站\":\"%s\",\"水泵\":\"%s\",\"ESP-NOW\":\"%s\","
    "\"Wi-Fi\":\"%d dBm\",\"開機\":\"%lu 秒\"}",
    fsmStateName(), dockIsDocked() ? "是" : "否", pumpRunning() ? "開" : "關",
    link, WiFi.RSSI(), millis() / 1000);
  server.send(200, "application/json; charset=utf-8", buf);
}

void webBegin() {
  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/status", handleStatus);
  server.begin();
}

void webUpdate() { server.handleClient(); }
