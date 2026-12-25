#include "link.h"
#include "config.h"
#include <WiFi.h>
#include <esp_now.h>

static Msg      pending;
static uint8_t  tries = 0;
static uint32_t sentAt = 0;
static uint16_t nextSeq = 1;
static volatile LinkStatus status = LINK_IDLE;
static volatile bool       drainDone = false;
static volatile int32_t    lastCarSeq = -1;   // 車子重送同一個 seq 時只回 ACK

static void rawSend(const Msg &m) { esp_now_send(CAR_MAC, (const uint8_t *)&m, sizeof m); }

// 在 WiFi task 跑：只設旗標，不做事
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(Msg) || memcmp(info->src_addr, CAR_MAC, 6) != 0) return;
  Msg m;
  memcpy(&m, data, sizeof m);
  if (m.station_id != STATION_ID) return;

  if (m.type == MSG_ACK) {
    if (status == LINK_PENDING && m.seq == pending.seq) status = LINK_ACKED;
    return;
  }
  rawSend(Msg{STATION_ID, MSG_ACK, m.seq, 0});
  if (m.seq == lastCarSeq) return;
  lastCarSeq = m.seq;
  if (m.type == MSG_DRAIN_DONE) drainDone = true;
}

// ---- 熱點：照 WIFI_NETS 順序試，連不上 WIFI_TRY_MS 換下一個 ----
// 車子用同一份清單和順序，兩邊才會連到同一個熱點（同頻道，ESP-NOW 才通）
static const int NET_COUNT = sizeof(WIFI_NETS) / sizeof(WIFI_NETS[0]);
static int      netIdx = -1;     // 正在試（或連著）第幾個
static uint32_t lastOkAt = 0;    // 最後一次確認連著的時間

static void tryNet(int i) {
  netIdx = i;
  const WifiNet &n = WIFI_NETS[i];
  const uint8_t *p = n.prefix;
  if (p[0]) WiFi.config(IPAddress(p[0], p[1], p[2], STATION_HOST), IPAddress(p[0], p[1], p[2], 1),
                        IPAddress(255, 255, 255, 0), IPAddress(p[0], p[1], p[2], 1));
  else      WiFi.config(IPAddress((uint32_t)0), IPAddress((uint32_t)0), IPAddress((uint32_t)0));  // DHCP
  WiFi.begin(n.ssid, n.pass);
  lastOkAt = millis();
  Serial.printf("[wifi] 試熱點 %d：%s\n", i + 1, n.ssid);
}

static bool wasConnected = false;

static void wifiUpdate() {
  if (WiFi.status() == WL_CONNECTED) { lastOkAt = millis(); wasConnected = true; return; }
  if (millis() - lastOkAt < WIFI_TRY_MS) return;
  // 剛斷線（之前連得上）→ 從第 1 個重新試；試了連不上 → 下一個
  int next = wasConnected || netIdx + 1 >= NET_COUNT ? 0 : netIdx + 1;
  wasConnected = false;
  tryNet(next);
}

bool linkBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);          // 省電模式會漏收 ESP-NOW
  WiFi.setAutoReconnect(false);  // 自己換熱點，不讓它一直重連同一個
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
    Serial.printf("[wifi] 連上 %s，IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  tryNet(0);
  if (esp_now_init() != ESP_OK) return false;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, CAR_MAC, 6);
  peer.channel = 0;      // 跟著熱點的頻道
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) return false;
  esp_now_register_recv_cb(onRecv);
  return true;
}

void linkSend(uint8_t type, uint16_t arg) {
  pending = Msg{STATION_ID, type, nextSeq++, arg};
  tries = 1;
  sentAt = millis();
  status = LINK_PENDING;
  rawSend(pending);
}

void linkUpdate() {
  wifiUpdate();
  if (status != LINK_PENDING || millis() - sentAt < ACK_TIMEOUT_MS) return;
  if (tries >= ACK_RETRY) { status = LINK_FAILED; return; }
  tries++;
  sentAt = millis();
  rawSend(pending);
}

LinkStatus linkStatus() { return status; }

bool linkTakeDrainDone() {
  if (!drainDone) return false;
  drainDone = false;
  return true;
}
