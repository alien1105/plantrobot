#pragma once
#include <Arduino.h>

#define STATION_ID            1
#define IR_PIN                18
#define ENDSTOP_PIN           27
#define PUMP_PIN              26
#define LED_PIN               2
#define ENDSTOP_ACTIVE_LEVEL  LOW      // 實測後確認
#define DOCK_CONFIRM_MS       300
#define ACK_TIMEOUT_MS        500
#define ACK_RETRY             3
#define WATER_MS              4000     // 量出流量後再調
#define PUMP_MAX_MS           15000
#define SOAK_MS               20000
#define DRAIN_SEC             8        // 交接文件建議開閥 5–10 s
#define DRAIN_TIMEOUT_MS      30000
#define FAULT_RESET_MS        30000

// const：放在 header 被多個 .cpp include 也不會重複定義
const uint8_t CAR_MAC[6] = {0x00,0x00,0x00,0x00,0x00,0x00}; // 填車子 ESP32-S3 的 MAC
