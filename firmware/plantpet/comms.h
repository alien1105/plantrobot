#pragma once
// =====================================================================
//  跟水站通訊
//    - Wi-Fi：車子和水站都當 STA 連電腦熱點（同頻道 ESP-NOW 才通；OTA 也走這裡）
//      FTM 會量到熱點的距離，所以 config.h 的 USE_FTM 預設關掉
//    - ESP-NOW：互傳短訊息（到站、可以澆水、停止、澆完、離開）
//  ESP-NOW 收到訊息是在 Wi-Fi 的工作執行緒，所以只設旗標，主迴圈再用 take() 拿
// =====================================================================
#include "config.h"
#include <WiFi.h>
#include <esp_now.h>
#include <atomic>

// ---- 訊息（firmware/station/station.ino 有一模一樣的定義，改的話兩邊都要改）----
enum MsgType : uint8_t {
  MSG_DOCKED     = 1,   // 水站 → 車：限位開關被壓下了（沒收到 READY 會每 0.5 秒重送）
  MSG_READY      = 2,   // 車 → 水站：停好了、排水打開了，可以澆水
  MSG_STOP_WATER = 3,   // 車 → 水站：喝飽了，停止澆水
  MSG_WATER_DONE = 4,   // 水站 → 車：澆水結束
  MSG_BYE        = 5,   // 車 → 水站：排水關好，要離開了
};
struct __attribute__((packed)) LinkPacket {
  uint32_t magic;
  uint8_t  type;
  uint8_t  seq;
};
constexpr uint32_t LINK_MAGIC = 0x504C5054;   // "PLPT"

class Link {
public:
  void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);   // 自己換熱點（update()），不讓它一直重連同一個
    WiFi.setSleep(false);   // 省電模式會漏收 ESP-NOW
    WiFi.onEvent(onFtmReport, ARDUINO_EVENT_WIFI_FTM_REPORT);
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
      say("通訊：連上 %s，IP %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    tryNet(0);

    if (esp_now_init() != ESP_OK) { say("通訊：ESP-NOW 初始化失敗"); return; }
    esp_now_peer_info_t peer = {};
    memset(peer.peer_addr, 0xFF, 6);   // 廣播，不用知道水站的 MAC
    peer.channel = 0;                  // 跟著目前連線的頻道
    peer.ifidx   = WIFI_IF_STA;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
    esp_now_register_recv_cb(onRecv);
    ok_ = true;
  }

  bool connected() const { return WiFi.status() == WL_CONNECTED; }

  // 每圈呼叫：照 WIFI_NETS 順序試熱點，連不上 WIFI_TRY_MS 換下一個；斷線後從第 1 個重新試
  // 跟水站（water_station/link.cpp）同一套規則，兩邊才會連到同一個熱點
  void update() {
    if (connected()) { lastOkAt_ = millis(); wasConnected_ = true; return; }
    if (millis() - lastOkAt_ < WIFI_TRY_MS) return;
    int next = wasConnected_ || netIdx_ + 1 >= NET_COUNT ? 0 : netIdx_ + 1;
    wasConnected_ = false;
    tryNet(next);
  }

  void send(MsgType t) {
    if (!ok_) return;
    static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    LinkPacket p{LINK_MAGIC, (uint8_t)t, ++seq_};
    for (int i = 0; i < LINK_REPEAT; i++) esp_now_send(BCAST, (const uint8_t*)&p, sizeof(p));
  }

  // 收到過這個訊息？（拿了就清掉）
  bool take(MsgType t) {
    uint32_t bit = 1u << t;
    return (flags_.fetch_and(~bit) & bit) != 0;
  }
  void clearAll() { flags_.store(0); }

  // ---- FTM 測距 ----
  bool startFtm() {
    if (!connected()) return false;
    ftmDone_ = false;
    return WiFi.initiateFTM(FTM_FRAMES, FTM_BURST_PERIOD);
  }
  bool  ftmDone() const { return ftmDone_; }
  bool  ftmOk()   const { return ftmOk_; }
  float ftmCm()   const { return ftmCm_ - FTM_OFFSET_CM; }

private:
  static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (len != (int)sizeof(LinkPacket)) return;
    LinkPacket p;
    memcpy(&p, data, sizeof(p));
    if (p.magic != LINK_MAGIC || p.type == 0 || p.type >= 32) return;
    flags_.fetch_or(1u << p.type);
  }

  static void onFtmReport(arduino_event_t* e) {
    wifi_event_ftm_report_t* r = &e->event_info.wifi_ftm_report;
    ftmOk_ = (r->status == FTM_STATUS_SUCCESS);
    if (ftmOk_) ftmCm_ = (float)r->dist_est;   // 單位 cm
#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 2, 0)
    free(r->ftm_report_data);                  // 舊版 IDF 要自己釋放報告記憶體
#endif
    ftmDone_ = true;
  }

  static constexpr int NET_COUNT = sizeof(WIFI_NETS) / sizeof(WIFI_NETS[0]);
  int netIdx_ = -1;
  unsigned long lastOkAt_ = 0;
  bool wasConnected_ = false;

  void tryNet(int i) {
    netIdx_ = i;
    const WifiNet& n = WIFI_NETS[i];
    const uint8_t* p = n.prefix;
    if (p[0]) WiFi.config(IPAddress(p[0], p[1], p[2], CAR_HOST), IPAddress(p[0], p[1], p[2], 1),
                          IPAddress(255, 255, 255, 0), IPAddress(p[0], p[1], p[2], 1));
    else      WiFi.config(IPAddress((uint32_t)0), IPAddress((uint32_t)0), IPAddress((uint32_t)0));  // DHCP
    WiFi.begin(n.ssid, n.pass);
    lastOkAt_ = millis();
    say("通訊：試熱點 %d：%s", i + 1, n.ssid);
  }

  bool ok_ = false;
  uint8_t seq_ = 0;
  static inline std::atomic<uint32_t> flags_{0};
  static inline volatile bool  ftmDone_ = false;
  static inline volatile bool  ftmOk_   = false;
  static inline volatile float ftmCm_   = 0;
};
