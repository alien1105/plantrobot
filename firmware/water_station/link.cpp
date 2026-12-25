#include "link.h"
#include "config.h"
#include <WiFi.h>
#include <esp_now.h>
#include <atomic>

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};   // 廣播，不用填車子的 MAC
static std::atomic<uint32_t> flags{0};
static std::atomic<uint32_t> lastAt{0};
static std::atomic<uint8_t>  lastType{0};
static uint8_t seqNo = 0;

// 在 WiFi task 跑：只設旗標，不做事
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != (int)sizeof(LinkPacket)) return;
  LinkPacket p;
  memcpy(&p, data, sizeof p);
  if (p.magic != LINK_MAGIC || p.type == 0 || p.type >= 32) return;
  lastAt = millis();
  lastType = p.type;
  flags.fetch_or(1u << p.type);
}

bool linkBegin() {
  // 連電腦熱點：車子也連同一個 → 同頻道，ESP-NOW 才通；沒連上時 ESP-NOW 可能收不到
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // 省電模式會漏收 ESP-NOW
  WiFi.setAutoReconnect(true);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
    Serial.printf("[wifi] 連上熱點，IP %s，頻道 %d\n", WiFi.localIP().toString().c_str(), (int)WiFi.channel());
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.config(IPAddress(STATION_IP), IPAddress(HOTSPOT_GW), IPAddress(255, 255, 255, 0), IPAddress(HOTSPOT_GW));
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  if (esp_now_init() != ESP_OK) return false;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = 0;      // 跟著熱點的頻道
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) return false;
  return esp_now_register_recv_cb(onRecv) == ESP_OK;
}

void linkSend(MsgType t) {
  LinkPacket p{LINK_MAGIC, (uint8_t)t, ++seqNo};
  for (int i = 0; i < LINK_REPEAT; i++) esp_now_send(BCAST, (const uint8_t *)&p, sizeof p);
}

bool linkTake(MsgType t) {
  uint32_t bit = 1u << t;
  return (flags.fetch_and(~bit) & bit) != 0;
}

void     linkClear()    { flags = 0; }
uint8_t  linkLastType() { return lastType; }
uint32_t linkLastAt()   { return lastAt; }
