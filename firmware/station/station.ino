/*
 * PlantPet 水站
 * 板子：需要支援 FTM 回應的 ESP32：ESP32-S2 / S3 / C3 / C6（原版 ESP32 不支援 FTM）
 * 環境：Arduino IDE，esp32 開發板套件 3.x
 *
 * 功能：
 *   1. Wi-Fi AP + FTM 回應端：讓車子量距離
 *   2. IR 信標：一直發 38kHz 脈衝串，讓車子在近距離對準
 *   3. ESP-NOW：限位開關被壓 → 通知車子 → 車子回 READY → 開泵澆水
 *      → 車子說 STOP（喝飽）或時間到 → 關泵、回 WATER_DONE → 車子排完水說 BYE
 *
 * 接線（腳位請依實際板子調整）：
 *   IR_LED_PIN → 220Ω → NPN 基極；IR LED + 限流電阻接 5V 與 NPN 集極之間
 *   LIMIT_PIN  → 限位開關 → GND（壓下 = LOW，用內建上拉）
 *   PUMP_PIN   → MOSFET / 繼電器模組 → 水泵（不要直接用 GPIO 推泵）
 */
#include <WiFi.h>
#include <esp_now.h>
#include <atomic>

// ---------- 腳位 ----------
const int IR_LED_PIN = 4;
const int LIMIT_PIN  = 5;
const int PUMP_PIN   = 6;

// ---------- 設定（SSID / 密碼要跟車子 config.h 一樣）----------
const char* AP_SSID    = "PlantPet-Station";
const char* AP_PASS    = "plantpet123";
const int   AP_CHANNEL = 1;
const unsigned long WATER_MAX_MS     = 8000;   // 一次最多澆幾秒（車子沒喊停也會停）← 依泵流量調整
const unsigned long DOCKED_RESEND_MS = 500;

// ---------- 訊息（跟 firmware/plantpet/comms.h 一模一樣，改的話兩邊都要改）----------
enum MsgType : uint8_t {
  MSG_DOCKED     = 1,
  MSG_READY      = 2,
  MSG_STOP_WATER = 3,
  MSG_WATER_DONE = 4,
  MSG_BYE        = 5,
};
struct __attribute__((packed)) LinkPacket {
  uint32_t magic;
  uint8_t  type;
  uint8_t  seq;
};
const uint32_t LINK_MAGIC = 0x504C5054;
const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

std::atomic<uint32_t> flags{0};
uint8_t seqNo = 0;

void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len != (int)sizeof(LinkPacket)) return;
  LinkPacket p;
  memcpy(&p, data, sizeof(p));
  if (p.magic != LINK_MAGIC || p.type == 0 || p.type >= 32) return;
  flags.fetch_or(1u << p.type);
}

bool take(MsgType t) {
  uint32_t bit = 1u << t;
  return (flags.fetch_and(~bit) & bit) != 0;
}

void sendMsg(MsgType t) {
  LinkPacket p{LINK_MAGIC, (uint8_t)t, ++seqNo};
  for (int i = 0; i < 3; i++) esp_now_send(BCAST, (const uint8_t*)&p, sizeof(p));
}

// ---------- IR 信標（非阻塞）：600µs 開/關 × 20 次，再空 12ms ----------
void beaconUpdate() {
  static uint32_t t0 = 0;
  static int phase = 0;              // 0–39：脈衝的開/關；40：空檔
  uint32_t now = micros();
  uint32_t dur = phase < 40 ? 600 : 12000;
  if (now - t0 < dur) return;
  t0 = now;
  phase = (phase + 1) % 41;
  ledcWrite(IR_LED_PIN, (phase < 40 && phase % 2 == 0) ? 128 : 0);
}

// ---------- 限位開關（去彈跳）----------
bool limitPressed() {
  static bool stable = false, lastRaw = false;
  static unsigned long changedAt = 0;
  bool raw = digitalRead(LIMIT_PIN) == LOW;
  if (raw != lastRaw) { lastRaw = raw; changedAt = millis(); }
  if (millis() - changedAt > 50) stable = raw;
  return stable;
}

void pump(bool on) { digitalWrite(PUMP_PIN, on ? HIGH : LOW); }

enum State { IDLE, WAIT_READY, WATERING, DONE } st = IDLE;
unsigned long tState = 0, lastDocked = 0;

void setup() {
  Serial.begin(115200);
  pinMode(LIMIT_PIN, INPUT_PULLUP);
  pinMode(PUMP_PIN, OUTPUT);
  pump(false);
  ledcAttach(IR_LED_PIN, 38000, 8);

  WiFi.mode(WIFI_AP);
  // 最後一個參數 true = 開啟 FTM 回應
  WiFi.softAP(AP_SSID, AP_PASS, AP_CHANNEL, 0, 4, true);

  if (esp_now_init() != ESP_OK) Serial.println("ESP-NOW 初始化失敗");
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = AP_CHANNEL;
  peer.ifidx   = WIFI_IF_AP;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
  esp_now_register_recv_cb(onRecv);

  Serial.println("PlantPet 水站啟動");
}

void loop() {
  beaconUpdate();
  bool pressed = limitPressed();

  switch (st) {
    case IDLE:
      if (pressed) {
        Serial.println("車子到站，通知車子");
        flags.store(0);
        sendMsg(MSG_DOCKED); lastDocked = millis();
        st = WAIT_READY;
      }
      break;

    case WAIT_READY:
      if (!pressed) { st = IDLE; break; }
      if (take(MSG_READY)) {
        Serial.println("車子準備好了，開始澆水");
        pump(true); tState = millis();
        st = WATERING;
      } else if (millis() - lastDocked > DOCKED_RESEND_MS) {
        sendMsg(MSG_DOCKED); lastDocked = millis();     // 車子沒回應就重送
      }
      break;

    case WATERING: {
      bool stop = take(MSG_STOP_WATER);
      bool timeUp = millis() - tState > WATER_MAX_MS;
      if (stop || timeUp || !pressed) {
        pump(false);
        Serial.println(stop ? "車子喝飽了，停水" : timeUp ? "澆水時間到，停水" : "車子離開了，停水");
        sendMsg(MSG_WATER_DONE);
        st = DONE;
      }
      break;
    }

    case DONE:
      // 車子會再等一段時間排水，然後說 BYE 後退；開關放開才回到待機
      if (take(MSG_BYE)) Serial.println("車子說掰掰");
      take(MSG_READY); take(MSG_STOP_WATER);   // 丟掉重複的舊訊息
      if (!pressed) { Serial.println("車子離開了"); st = IDLE; }
      break;
  }
}
