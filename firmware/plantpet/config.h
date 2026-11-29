#pragma once
// =====================================================================
//  PlantPet 設定檔：腳位、速度、門檻、呆萌度，調參數只要改這裡
//  板子：GOOUUU ESP32-S3　環境：Arduino IDE + esp32 開發板套件 3.x
// =====================================================================
#include <Arduino.h>
#include <stdarg.h>

// ---------------------------------------------------------------------
//  腳位（2026-11-30 版接線）
//  ADC1（GPIO1–10）整排留給類比感測器，之後開 Wi-Fi 也不會壞掉。
//  避開：0/3/45/46（開機腳）、19/20（USB）、26–37（Flash/PSRAM）、43/44（UART0）
// ---------------------------------------------------------------------
// 類比（ADC1）
constexpr int PIN_LDR_FRONT = 1;   // 光敏電阻 AO：車頭
constexpr int PIN_LDR_LEFT  = 2;   // 左
constexpr int PIN_LDR_BACK  = 4;   // 車尾（GPIO3 是開機腳，跳過）
constexpr int PIN_LDR_RIGHT = 5;   // 右
constexpr int PIN_SOIL      = 6;   // 電容式土壤濕度 AO
// GPIO7–10：保留（例如之後量電池電壓）

// TB6612FNG
constexpr int PIN_PWMA = 11, PIN_AIN1 = 12, PIN_AIN2 = 13;   // 左輪
constexpr int PIN_PWMB = 14, PIN_BIN1 = 15, PIN_BIN2 = 16;   // 右輪
constexpr int PIN_STBY = 17;

// 其他數位
constexpr int PIN_PIR      = 18;   // HC-SR501 OUT
constexpr int PIN_IR_RX    = 21;   // IR 接收頭（VS1838B 之類，收到 38kHz 時輸出 LOW）
constexpr int PIN_STOP_BTN = 0;    // 板子上的 BOOT 鍵：按一下＝緊急停止，再按＝恢復
constexpr int PIN_DOCK_SW  = -1;   // 選配：車頭微動開關（接 GND，壓下=LOW）。-1 = 沒裝

// ---------------------------------------------------------------------
//  馬達
// ---------------------------------------------------------------------
constexpr uint32_t PWM_FREQ = 20000;            // 20 kHz，馬達不會嘰嘰叫
constexpr uint8_t  PWM_BITS = 8;
constexpr int      PWM_MAX  = (1 << PWM_BITS) - 1;
constexpr int      MIN_PWM  = 60;               // N20 低於這個轉不動
constexpr bool     INVERT_LEFT  = false;        // 馬達裝反改 true，不用重焊
constexpr bool     INVERT_RIGHT = false;
inline float trimLeft  = 1.00f;                 // 直線跑偏時微調（0.0–1.0）
inline float trimRight = 1.00f;

constexpr int           RAMP_STEP        = 6;   // 每次加減多少 PWM
constexpr unsigned long RAMP_INTERVAL_MS = 5;   // 多久加減一次（避免升壓板掉電重開）
constexpr unsigned long IDLE_STANDBY_MS  = 1000;// 停超過這麼久就讓 TB6612 待機省電

constexpr int CRUISE_SPEED = 110;
constexpr int SLOW_SPEED   = 80;
constexpr int TURN_SPEED   = 100;

// 沒有編碼器，轉角度靠時間估。用序列埠 m → t 校正（轉一圈看準不準，[ ] 調整）
inline float msPerDeg = 6.0f;                   // 在 TURN_SPEED 下轉 1 度要幾 ms
constexpr unsigned long MIN_TURN_MS = 25;       // 小於這個就不轉了

// ---------------------------------------------------------------------
//  呆萌度：一開始方向抓不準、偶爾發呆，每做一次就更準，最後收斂
// ---------------------------------------------------------------------
constexpr float DAZE_START_DEG = 50;            // 第一次轉向最多偏 ±50°
constexpr float DAZE_DECAY     = 0.6f;          // 每次誤差乘上 0.6
constexpr float DAZE_MIN_DEG   = 4;             // 最後剩 ±4°（時間估角度本來就有誤差）
constexpr float DAZE_SPACEOUT_CHANCE = 0.30f;   // 一開始 30% 機率發呆，越後面越少
constexpr unsigned long SPACEOUT_MIN_MS = 600;
constexpr unsigned long SPACEOUT_MAX_MS = 1800;

// ---------------------------------------------------------------------
//  PIR（HC-SR501）：偵測人
//  PIR 偵測的是「熱的東西在動」，車子自己動也會觸發，所以只在車子停夠久後才相信它。
//  建議：模組上的時間旋鈕轉到最小（約 3 秒），跳帽用 L（不重複觸發）。
//  PIR 視角很廣（約 110°），想要只看前方，可以在鏡頭兩側加擋片。
// ---------------------------------------------------------------------
constexpr unsigned long PIR_WARMUP_MS = 30000;  // 開機暖機，這段時間車子不動
constexpr unsigned long PIR_STILL_MS  = 4000;   // 停超過這麼久，PIR 的訊號才算數
constexpr unsigned long THINK_PAUSE_MS = PIR_STILL_MS + 800;  // 每走一小段就停下來「想一想」（最後 0.8 秒可以看 PIR）

// 跟人互動（找水時不理人）
constexpr unsigned long INTERACT_LOOK_MS     = 1500;   // 打完招呼「看著你」多久
constexpr unsigned long INTERACT_COOLDOWN_MS = 20000;  // 互動完 20 秒內不再理人，繼續做自己的事

// ---------------------------------------------------------------------
//  日照節律（不需要時鐘，靠光感自己判斷白天/晚上）
//  - 一天曬夠 LIGHT_QUOTA_HOURS 小時就不再追光（太亮還是會躲）
//  - 持續很暗一段時間 → 晚上 → 睡覺，不找光、不晃動
//  - 天亮後日照時數歸零，新的一天
// ---------------------------------------------------------------------
constexpr float         LIGHT_QUOTA_HOURS = 6.0f;          // 每天需要的日照時數（依植物種類調）
constexpr float         NIGHT_LEVEL = 400;                 // 平均亮度低於這個算暗
constexpr float         DAY_LEVEL   = 700;                 // 高於這個算亮
constexpr unsigned long NIGHT_CONFIRM_MS = 20UL * 60 * 1000;  // 暗 20 分鐘才算晚上（不會被影子騙）
constexpr unsigned long DAY_CONFIRM_MS   = 10UL * 60 * 1000;  // 亮 10 分鐘才算天亮
constexpr unsigned long MAX_DAY_MS = 24UL * 60 * 60 * 1000;   // 一直沒天黑（室內燈整天開）也最多 24 小時算一天
constexpr unsigned long CIRCADIAN_POLL_MS = 1000;
constexpr float         CIRCADIAN_TIME_SCALE = 1.0f;       // 測試用：設 60 → 現實 1 分鐘當 1 小時

// ---------------------------------------------------------------------
//  光（數值已反轉：0 = 全暗、4095 = 很亮）
// ---------------------------------------------------------------------
constexpr float LDR_GAIN[4] = {1.0f, 1.0f, 1.0f, 1.0f};  // 前 左 後 右，四顆不一致時校正
constexpr int   LIGHT_OVERSAMPLE = 8;
constexpr float LIGHT_LOW  = 1800;   // 最適亮度區間下限 ← 要實測調整
constexpr float LIGHT_HIGH = 3200;   // 最適亮度區間上限 ← 要實測調整
constexpr float LIGHT_HYST = 200;    // 遲滯：超出區間再多這麼多才出發，避免在邊界抖
constexpr float LIGHT_FAR  = 1000;   // 離區間這麼遠以上就用最大步伐
constexpr float LIGHT_MIN_CONTRAST = 0.05f;   // 四面差不多亮時，方向不可信
constexpr unsigned long LIGHT_HOP_MIN_MS = 250;  // 接近目標時小步走
constexpr unsigned long LIGHT_HOP_MAX_MS = 900;  // 離很遠時大步走
constexpr int           LIGHT_MAX_ITER   = 25;
constexpr unsigned long LIGHT_COOLDOWN_MS = 120000;  // 找不到就將就，2 分鐘後再試
constexpr unsigned long LIGHT_RESUME_MS   = 60000;   // 被打斷後 1 分鐘內回來，接著原本的進度繼續

// ---------------------------------------------------------------------
//  土壤濕度（電容式：越乾數值越高）
// ---------------------------------------------------------------------
constexpr int   SOIL_RAW_DRY  = 2900;  // 放在空氣中的讀值 ← 要實測
constexpr int   SOIL_RAW_WET  = 1300;  // 插在水裡的讀值   ← 要實測
constexpr float THIRSTY_PCT   = 30;    // 低於這個就口渴
constexpr float SATISFIED_PCT = 60;    // 高於這個就喝飽
constexpr unsigned long SOIL_POLL_MS = 500;

// ---------------------------------------------------------------------
//  IR 信標 / 水站
// ---------------------------------------------------------------------
constexpr unsigned long IR_WINDOW_MS   = 50;     // 每 50ms 算一次「收到比例」
constexpr float         IR_SEEN_RATIO  = 0.08f;  // 比例超過這個算有看到水站
constexpr int           IR_SCAN_STEP_DEG  = 30;  // 原地轉圈掃描：每 30° 停一次（共 12 格）
constexpr int           IR_FINE_STEP_DEG  = 15;  // 跟丟時左右細掃
constexpr int           IR_FINE_RANGE_DEG = 60;
constexpr unsigned long IR_DWELL_MS    = 300;    // 每格停多久聽訊號
constexpr int           IR_MAX_SCANS   = 4;      // 轉幾圈都找不到就放棄
constexpr unsigned long APPROACH_HOP_MS = 500;   // 朝水站每次走多久
constexpr int           DOCK_MAX_HOPS   = 40;
constexpr unsigned long WANDER_HOP_MS   = 800;
constexpr float         SOIL_RISE_PCT   = 8;     // 濕度上升這麼多 → 判定水站在澆水了（已到站）
constexpr unsigned long WATER_TIMEOUT_MS  = 120000;
constexpr unsigned long WATER_COOLDOWN_MS = 60000;
constexpr unsigned long LEAVE_BACK_MS     = 700;
constexpr unsigned long FORCED_WATER_MS   = 5000;  // 測試指令 k 時，到站後假裝喝 5 秒

// ---------------------------------------------------------------------
//  休息時的「轉頭運動」（circumnutation）
//  真的植物白天莖尖會慢慢左右畫圈擺動，這裡模仿：白天休息時偶爾慢慢左晃、右晃、回正
//  晚上睡覺不動
// ---------------------------------------------------------------------
constexpr bool          REST_NUTATE = true;
constexpr float         NUTATE_DEG  = 12;
constexpr unsigned long NUTATE_MIN_MS = 20000;
constexpr unsigned long NUTATE_MAX_MS = 45000;

constexpr unsigned long MANUAL_MOVE_MS = 400;    // 手動模式每按一次走多久（會自己停）

// ---------------------------------------------------------------------
//  小工具
// ---------------------------------------------------------------------
// 角度換到 (-180, 180]
inline float normDeg(float d) {
  while (d > 180.0f)   d -= 360.0f;
  while (d <= -180.0f) d += 360.0f;
  return d;
}

inline float randf(float a, float b) {
  return a + (b - a) * (random(0, 10001) / 10000.0f);
}

// 序列埠日誌：[  12.3s] 訊息
inline void say(const char* fmt, ...) {
  char buf[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.printf("[%7.1fs] %s\n", millis() / 1000.0f, buf);
}
