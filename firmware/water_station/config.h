#pragma once
#include <Arduino.h>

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
#define LINK_REPEAT           3        // 每個訊息連送幾次，防掉包
#define RESEND_MS             500      // 沒等到車子回應，隔多久重送
#define READY_TIMEOUT_MS      5000     // 送 DOCKED 後等車子回 READY 多久，沒等到 → FAULT
#define WATER_MS              4000     // 量出流量後再調
#define PUMP_MAX_MS           15000
#define DRAIN_TIMEOUT_MS      30000    // 等車子送 BYE 的上限；要比車子的 DRAIN_WAIT_MS（15 s）長
#define FAULT_RESET_MS        30000

// Wi-Fi：水站和車子都連電腦熱點（要跟 plantpet/config.h 的 WIFI_SSID / WIFI_PASS 一樣）
// 連同一個熱點 → 同一個頻道 → ESP-NOW 才收得到；OTA 也走這個網路
// 熱點要設成 2.4 GHz（ESP32 不支援 5 GHz）
#define WIFI_SSID     "allen"
#define WIFI_PASS     "20041105"
// 固定 IP：Windows 熱點的網段是 192.168.137.x（電腦是 .1）
// 網頁 http://192.168.137.50 同時顯示水站和車子；車子的 IP 要跟 plantpet/config.h 的 CAR_IP 一樣
#define STATION_IP      192,168,137,50
#define HOTSPOT_GW      192,168,137,1
#define CAR_STATUS_URL  "http://192.168.137.51/status"
#define OTA_HOSTNAME  "plantpet-station"
#define OTA_PASS      "plantpet-ota"   // Arduino IDE 上傳時會問
