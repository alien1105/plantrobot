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
// GPIO7：第二顆 IR、GPIO8/9：IMU（見下面）；GPIO10：保留（例如之後量電池電壓）

// TB6612FNG
constexpr int PIN_PWMA = 11, PIN_AIN1 = 12, PIN_AIN2 = 13;   // 左輪
constexpr int PIN_PWMB = 14, PIN_BIN1 = 15, PIN_BIN2 = 16;   // 右輪
constexpr int PIN_STBY = 17;

// 其他數位
constexpr int PIN_PIR      = 18;   // HC-SR501 OUT
constexpr int PIN_IR_RX    = 21;   // IR 接收頭（VS1838B 之類，收到 38kHz 時輸出 LOW）；裝兩顆時這顆放左邊
constexpr int PIN_IR_RX2   = -1;   // 第二顆 IR 接收頭（右邊，建議接 G7）。-1 = 只裝一顆
constexpr int PIN_STOP_BTN = 0;    // 板子上的 BOOT 鍵：按一下＝緊急停止，再按＝恢復
constexpr int PIN_DOCK_SW  = -1;   // 選配：車頭微動開關（接 GND，壓下=LOW）。-1 = 沒裝（水站會用 ESP-NOW 通知，通常不需要）
constexpr int PIN_DRAIN_SERVO = 47; // 排水舵機訊號（SG90 等，舵機電源接 5V 不要接 3.3V）
// 註：GPIO38 / 48 在很多 S3 開發板上接了 RGB LED，所以舵機避開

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
inline float msPerDeg = 21.8f;               // 實測 12/7：5V 供電、TURN_SPEED 100，轉一圈約 7.8 秒（改 TURN_SPEED 要重測）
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
// 找光時的「想一想」：平常短暫停一下讀光感；每走 PIR_LOOK_EVERY 步才長停一次，順便看看有沒有人
// → 不會走太慢，也不會完全看不到人（找水時不理人，所以只用短停）
constexpr unsigned long SHORT_THINK_MS = 1200;
constexpr unsigned long LOOK_PAUSE_MS  = PIR_STILL_MS + 800;   // 長停：最後 0.8 秒 PIR 可信
constexpr int           PIR_LOOK_EVERY = 3;

// 跟人互動（找水時不理人）
constexpr unsigned long INTERACT_LOOK_MS     = 1500;   // 打完招呼「看著你」多久
constexpr unsigned long INTERACT_COOLDOWN_MS = 20000;  // 互動完 20 秒內不再理人，繼續做自己的事

// ---------------------------------------------------------------------
//  日照節律（不需要時鐘，靠光感自己判斷白天/晚上）
//  - 一天曬夠 LIGHT_QUOTA_HOURS 小時就不再追光（太亮還是會躲）
//  - 持續很暗一段時間 → 晚上 → 睡覺，不找光、不晃動
//  - 天亮後日照時數歸零，新的一天
// ---------------------------------------------------------------------
constexpr float         LIGHT_QUOTA_HOURS = 8.0f;          // 金魚草喜歡全日照（至少 6 小時），給 8 小時
// 實測（單顆、有套遮光筒 P-06b，12/7 晚上）：關燈 0、室內開燈約 545、開燈＋手機手電筒約 2230
// INDOOR_MODE：
//   true  → 室內：開燈＝白天、關燈＝晚上；檯燈或手電筒當「太陽」
//   false → 窗邊：用真的日照（LIGHT_LOW / HIGH、DAY_LEVEL 要白天實測後填）
constexpr bool          INDOOR_MODE = true;
constexpr float         NIGHT_LEVEL = 300;                          // 低於這個算暗（關燈 0 與開燈 545 之間）
constexpr float         DAY_LEVEL   = INDOOR_MODE ? 450 : 1000;     // 高於這個才算天亮（室內：開燈就算；窗邊：要比室內燈亮）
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
// 室內：室內燈約 545 → 太暗，會去找檯燈/手電筒；靠近手電筒約 1500–2200 → 剛好
// 窗邊：白天實測後填（LOW＝窗邊無直射、HIGH＝接近陽光直射）
constexpr float LIGHT_LOW  = INDOOR_MODE ? 1500 : 1800;   // 最適亮度區間下限
constexpr float LIGHT_HIGH = INDOOR_MODE ? 3200 : 3200;   // 最適亮度區間上限
constexpr float LIGHT_HYST = 200;    // 遲滯：超出區間再多這麼多才出發，避免在邊界抖
constexpr float LIGHT_FAR  = 1000;   // 離區間這麼遠以上就用最大步伐
// 實測（只開頂燈、單顆轉四向，兩個位置）：對比約 0.09、0.15 → 頂燈也有方向性
// 決定：頂燈也算光，讓車子往房間亮的那側走（像室內植物往亮處長）；只有真的四面一樣亮才隨便走
constexpr float LIGHT_MIN_CONTRAST = 0.06f;   // 低於這個當作「四面差不多亮」，方向不可信
constexpr unsigned long LIGHT_HOP_MIN_MS = 250;  // 接近目標時小步走
constexpr unsigned long LIGHT_HOP_MAX_MS = 900;  // 離很遠時大步走
constexpr int           LIGHT_MAX_ITER   = 25;
constexpr unsigned long LIGHT_COOLDOWN_MS = 120000;  // 找不到就將就，2 分鐘後再試
constexpr unsigned long LIGHT_RESUME_MS   = 60000;   // 被打斷後 1 分鐘內回來，接著原本的進度繼續

// ---------------------------------------------------------------------
//  土壤濕度（電容式：越乾數值越高）
// ---------------------------------------------------------------------
// 暫定（12/7 實測，3.3V 供電）：空氣中 2477、插在水裡 1435
// 有土之後改用「乾盆土」和「剛澆透的盆土」的 raw 值，範圍會更貼近實際
constexpr int   SOIL_RAW_DRY  = 2477;  // 0%
constexpr int   SOIL_RAW_WET  = 1435;  // 100%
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
constexpr unsigned long APPROACH_HOP_MS   = 500;   // IR 階段朝水站每次走多久
constexpr unsigned long APPROACH_PAUSE_MS = 600;   // 每步停下來聽 IR 多久（找水不理人，不用等 PIR）
// 進站卡住（例如斜斜頂在 V 型開口）：前進這麼多步還沒壓到開關 → 退後、重新對準再進
// 離很遠時觸發也沒關係，只是退一小段再對準一次
constexpr int           DOCK_TRY_HOPS    = 15;     // ← 依實測：IR 開始進場到壓到開關的步數，再多幾步
constexpr unsigned long DOCK_BACK_MS     = 1500;   // 退後多久（目標約 30 cm）← 要實測
constexpr int           DOCK_MAX_RETRIES = 3;      // 重試幾次還進不去就放棄，晚點再來
constexpr unsigned long WANDER_HOP_MS   = 800;
constexpr unsigned long WATER_TIMEOUT_MS  = 120000;  // 到站後等這麼久還沒澆完 → 放棄
constexpr unsigned long READY_RESEND_MS   = 500;
constexpr unsigned long WATER_COOLDOWN_MS = 60000;
constexpr unsigned long LEAVE_BACK_MS     = 700;
constexpr unsigned long FORCED_WATER_MS   = 5000;  // 測試指令 k 時，到站後假裝喝 5 秒
constexpr float         IR_STEER_DEG      = 12;    // 兩顆接收頭時：只有一邊看到就往那邊修這麼多

// ---------------------------------------------------------------------
//  里程計（N20 編碼器 + MPU6050）：記住水站在哪，口渴時先走回水站前面再用 IR
//  校正步驟見 docs/water_station_nav.md
// ---------------------------------------------------------------------
constexpr bool  USE_ODOM = false;            // 硬體裝好、校正完再改 true
constexpr int   PIN_ENC_L_A = 39, PIN_ENC_L_B = 40;   // 編碼器電源接 3.3V
constexpr int   PIN_ENC_R_A = 41, PIN_ENC_R_B = 42;
constexpr int   PIN_IMU_SDA = 8,  PIN_IMU_SCL = 9;    // MPU6050 平放、固定牢
constexpr float ENC_COUNTS_PER_CM = 100;     // ← 要實測
constexpr bool  INVERT_ENC_L = false;        // 往前推車時兩邊都要是正的
constexpr bool  INVERT_ENC_R = false;
constexpr float GYRO_SCALE = 1.0f;           // ← 轉 10 圈校正
constexpr int   GYRO_SIGN  = 1;              // 左轉時角度要增加，相反就改 -1
constexpr float GYRO_STILL_DPS = 3.0f;       // 停車且角速度小於這個 → 當作雜訊
constexpr float LIFT_ACC_G    = 0.25f;       // 加速度偏離 1g 超過這個
constexpr float LIFT_TILT_COS = 0.9f;        // 或傾斜超過約 25°
constexpr unsigned long LIFT_CONFIRM_MS = 300;  // 持續這麼久 → 判定被拿起來
constexpr float HOME_APPROACH_CM = 60;       // 先走到水站正前方這麼遠（要小於 IR 有效距離）
constexpr float HOME_ARRIVE_CM   = 20;       // 離進場點這麼近就算到
constexpr float HOME_HOP_CM      = 40;       // 每走這麼遠重新算一次方向
constexpr float HOME_CM_PER_S    = 20;       // CRUISE_SPEED 的實際速度 ← 要實測
constexpr unsigned long HOME_PAUSE_MS = 300;
constexpr int   HOME_MAX_STEPS   = 40;

// ---------------------------------------------------------------------
//  跟水站通訊：車子連上水站的 Wi-Fi（水站是 AP + FTM 回應端），訊息用 ESP-NOW
//  station.ino 裡的名稱、密碼、頻道要一樣
// ---------------------------------------------------------------------
constexpr const char* STATION_SSID = "PlantPet-Station";
constexpr const char* STATION_PASS = "plantpet123";
constexpr int         LINK_REPEAT  = 3;           // 重要訊息連送 3 次，防掉包

// ---------------------------------------------------------------------
//  FTM（Wi-Fi 測距）：遠的時候只知道「距離」不知道方向
//  → 走一段、量一次：變近就繼續、變遠就掉頭、沒差就換個方向（像細菌找食物）
//  → 近到 FTM_HANDOFF_CM 以內，交給 IR 對準
// ---------------------------------------------------------------------
constexpr bool          USE_FTM          = true;
constexpr uint8_t       FTM_FRAMES       = 16;    // 每次量測的封包數（16 或 24 較穩）
constexpr uint16_t      FTM_BURST_PERIOD = 2;     // 單位 100ms
constexpr int           FTM_SAMPLES      = 5;     // 量 5 次取中位數
constexpr unsigned long FTM_TIMEOUT_MS   = 1500;
constexpr float         FTM_OFFSET_CM    = 0;     // 校正：放在已知距離量，把多出來的填這裡 ← 要實測
constexpr float         FTM_HANDOFF_CM   = 70;    // 近到這個距離就改用 IR（實測 IR 約 90 cm 內有效，留一點誤差空間）
constexpr float         FTM_NOISE_CM     = 30;    // 變化小於這個當作「沒差」
constexpr float         FTM_FAR_CM       = 400;   // 比這個遠就走大步
constexpr float         FTM_NEAR_CM      = 200;   // 比這個近就走小步，免得一下衝過頭
constexpr unsigned long FTM_HOP_LONG_MS  = 3000;
constexpr unsigned long FTM_HOP_MID_MS   = 1500;
constexpr unsigned long FTM_HOP_SHORT_MS = 800;
constexpr int           FTM_MAX_STEPS    = 30;    // 走這麼多步還沒靠近 → 直接改用 IR 找

// ---------------------------------------------------------------------
//  排水舵機：到站停好 → 打開；澆完水 → 等水流乾淨 → 關上
// ---------------------------------------------------------------------
constexpr int           DRAIN_CLOSED_US = 1000;   // 舵機脈寬（µs）← 實際裝上後調整角度
constexpr int           DRAIN_OPEN_US   = 2000;
constexpr unsigned long DRAIN_WAIT_MS   = 15000;  // 澆完後再等多久讓集水盤的水流光
constexpr bool          DRAIN_RELEASE   = true;   // 轉到位後放鬆，避免舵機一直抖、耗電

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
