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

#define ENDSTOP_ACTIVE_LEVEL  HIGH     // 電路圖接法：壓下 = HIGH。改用 Endstop 板當訊號時要實測
#define DOCK_CONFIRM_MS       300
#define ACK_TIMEOUT_MS        500
#define ACK_RETRY             3
#define WATER_MS              4000     // 量出流量後再調
#define PUMP_MAX_MS           15000
#define SOAK_MS               20000
#define DRAIN_SEC             8        // 交接文件建議開閥 5–10 s
#define DRAIN_TIMEOUT_MS      30000
#define FAULT_RESET_MS        30000

// Wi-Fi：水站和車子都連電腦熱點（要跟 plantpet/config.h 的 WIFI_SSID / WIFI_PASS 一樣）
// 連同一個熱點 → 同一個頻道 → ESP-NOW 才收得到；OTA 也走這個網路
// 熱點要設成 2.4 GHz（ESP32 不支援 5 GHz）
#define WIFI_SSID     "allen"
#define WIFI_PASS     "20041105"
#define OTA_HOSTNAME  "plantpet-station"
#define OTA_PASS      "plantpet-ota"   // Arduino IDE 上傳時會問

// IR 分級信標：每級用不同的 duty（=強度）和脈衝長度（車子靠低電位寬度分辨是哪一級）
// 車子那邊的 IR_LEVEL_MARK_US 要跟這裡一樣（firmware/plantpet/config.h）
#define IR_LEVELS 4
const uint8_t  IR_LEVEL_DUTY[IR_LEVELS]    = {128, 40, 12, 3};      // L0 最強（50%）→ L3 最弱【待實測：各級在幾 cm 收得到】
const uint16_t IR_LEVEL_MARK_US[IR_LEVELS] = {600, 900, 1200, 1500};
const uint8_t  IR_LEVEL_PULSES[IR_LEVELS]  = {12, 3, 3, 3};         // L0 多發一點，遠處只收到 L0 時「收到比例」才夠高

// const：放在 header 被多個 .cpp include 也不會重複定義
const uint8_t CAR_MAC[6] = {0x00,0x00,0x00,0x00,0x00,0x00}; // 填車子 ESP32-S3 的 MAC
