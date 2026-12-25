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

bool linkBegin() {
  // 連電腦熱點：車子也連同一個 → 同頻道，ESP-NOW 才通；沒連上時 ESP-NOW 可能收不到
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // 省電模式會漏收 ESP-NOW
  WiFi.setAutoReconnect(true);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
    Serial.printf("[wifi] 連上熱點，IP %s\n", WiFi.localIP().toString().c_str());
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.config(IPAddress(STATION_IP), IPAddress(HOTSPOT_GW), IPAddress(255, 255, 255, 0), IPAddress(HOTSPOT_GW));
  WiFi.begin(WIFI_SSID, WIFI_PASS);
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
