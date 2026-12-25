#pragma once
#include <Arduino.h>

#define STATION_ID            1
// ---- 腳位：ESP32-S3（照 2026-12-17 電路圖）----
// 避開：0、3、45、46（開機 strapping）、19/20（USB）、26–37（flash／PSRAM）
// 若板子是 GOOUUU ESP32-S3-CAM：GPIO4–13 被相機佔用，這三支要改（例如 14、21、47）
#define IR_PIN                4        // 38kHz IR 模組 S
#define ENDSTOP_PIN           5        // 限位開關訊號（電路圖：10k/20k 分壓，壓下 ≈ 3.3V）
#define PUMP_PIN              6        // IRLZ44N Gate（10k 下拉到 GND）

// 狀態燈：S3 開發板的板載燈是 RGB（WS2812），核心 3.x 可以直接 digitalWrite(LED_BUILTIN)
#ifdef LED_BUILTIN
#define LED_PIN               LED_BUILTIN
#else
#define LED_PIN               2        // 板子沒有板載燈時，外接 LED（串 330Ω）
#endif

#define ENDSTOP_ACTIVE_LEVEL  LOW      // 實測：壓下 = LOW（原本照電路圖寫 HIGH，是反的）
#define DOCK_CONFIRM_MS       300
#define ACK_TIMEOUT_MS        500
#define ACK_RETRY             3
#define WATER_MS              4000     // 量出流量後再調
#define PUMP_MAX_MS           15000
#define SOAK_MS               20000
#define DRAIN_SEC             8        // 交接文件建議開閥 5–10 s
#define DRAIN_TIMEOUT_MS      30000
#define FAULT_RESET_MS        30000

// Wi-Fi：三個熱點，照順序試，連不上 WIFI_TRY_MS 就換下一個；斷線後從第 1 個重新試
// 水站和車子的清單、順序要一樣（plantpet/config.h 的 WIFI_NETS）：
//   兩邊連到同一個熱點 → 同一個頻道 → ESP-NOW 才收得到；OTA 和網頁也走這個網路
// 熱點要設成 2.4 GHz（ESP32 不支援 5 GHz）
// prefix：熱點網段的前三碼 → 固定 IP（水站 .STATION_HOST、車子 .CAR_HOST、閘道 .1）；{0,0,0} = 不固定（DHCP）
//   Windows 熱點是 192.168.137；手機熱點的網段要自己看（iPhone 是 172.20.10，但只到 .14，要固定 IP 得把下面兩個號碼改小）
struct WifiNet { const char *ssid, *pass; uint8_t prefix[3]; };
const WifiNet WIFI_NETS[] = {
  {"allen",       "20041105",    {192, 168, 137}},
  {"填熱點2名稱", "填熱點2密碼", {0, 0, 0}},
  {"填熱點3名稱", "填熱點3密碼", {0, 0, 0}},
};
#define WIFI_TRY_MS   10000
#define STATION_HOST  50   // 網頁 http://<網段>.50 同時顯示水站和車子（車子要是 .CAR_HOST）
#define CAR_HOST      51   // 要跟 plantpet/config.h 的 CAR_HOST 一樣
#define OTA_HOSTNAME  "plantpet-station"
#define OTA_PASS      "plantpet-ota"   // Arduino IDE 上傳時會問


// const：放在 header 被多個 .cpp include 也不會重複定義
const uint8_t CAR_MAC[6] = {0x00,0x00,0x00,0x00,0x00,0x00}; // 填車子 ESP32-S3 的 MAC
