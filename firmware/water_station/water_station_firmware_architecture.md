# PlantPet 水站程式架構（v1，2026-12-10；ESP-NOW 於 2026-12-25 改成跟車子同一套格式）

第一版只做三件事：

1. **IR 發送**：一直發信標，讓車上左右兩顆 TSOP38238 找方向。
2. **限位開關觸發 → 水泵運作**：前擋板壓到 Endstop，確認到站後開水泵澆水。
3. **跟車子互相通知**：用 ESP-NOW 告訴車子到站和澆完。排水閥由車子自己控制：到站就打開，水流光才關。

機構見 `water_station_v1.md`，車殼與排水閥見 `plantpet_v6_handoff.md`。
標 **【待定】** 的是還沒決定或還沒實測的項目。

---

## 1. 硬體與接線

水站主控用手上的 **NodeMCU-32S（一般 ESP32）** 就夠了，因為第一版不用 FTM。

| 功能 | 零件 | 水站 ESP32 腳位（建議） | 說明 |
|---|---|---|---|
| IR 發送 | KY-005（IR LED），放在 KY 塔 | GPIO 18 → S | 38 kHz 載波，分段發射 |
| 到站偵測 | icshop Endstop 板（V 座口袋） | GPIO 27 → 綠 SIGNAL | VCC 接 **3.3 V**；觸發是 HIGH 還是 LOW 要實測 |
| 水泵 | 水泵＋邏輯電平 MOSFET 模組 | GPIO 26 → Gate | 水泵另外供電，跟 ESP32 共地 **【水泵型號待定】** |
| 狀態燈 | 板載 LED | GPIO 2 | 用閃法顯示狀態 |

**注意**
- 水泵兩端並一顆飛輪二極體（1N5819），Gate 加 10 kΩ 下拉。這樣開機或當機時水泵不會自己轉。
- 避開 GPIO 0、2（只拿來接 LED）、5、12、15（開機 strapping 腳），以及 34–39（只能輸入）和 6–11（接 flash）。
- 近距離時，如果兩顆 TSOP 會因牆面反射一起收到，就加大 KY-005 的串聯電阻。

**車子這邊**：GOOUUU ESP32-S3，MG90S 接 `VALVE_PIN`（交接文件目前寫 10，以實際接線為準），用 ESP32Servo，`attach(pin, 500, 2500)`。

---

## 2. 流程

```
 [IDLE] IR 信標一直發
    │  Endstop 連續壓住 300 ms
    ▼
 [DOCKED] 每 500 ms 送 DOCKED → 車子停馬達、打開排水閥、回 READY
    │  收到 READY（5 s 都沒收到 → FAULT）
    ▼
 [WATERING] 水泵開，最多 WATER_MS
    │  時間到，或車子送 STOP_WATER（喝飽了）→ 水泵關
    │  （中途 Endstop 放開 → 水泵立刻關 → 送 WATER_DONE → FAULT）
    ▼
 [DRAINING] 每 500 ms 送 WATER_DONE → 車子等水流光（15 s）、關閥、送 BYE
    │  （DRAIN_TIMEOUT_MS 內沒收到 BYE → 照樣往下；車子已經離開 → 直接回 IDLE）
    ▼
 [RELEASING] 等車子離開（Endstop 連續放開 300 ms）
    │
    ▼
 [IDLE]

 [FAULT] 水泵關、狀態燈快閃，30 s 後：
         - 這一趟還沒開過水泵（例如沒等到 READY）→ 回 IDLE，車子還壓著就重送 DOCKED
         - 已經開過水泵 → 等車子離開才回 IDLE，避免同一趟澆兩次
```

**車子只有在「找水」狀態才會回 READY。** 用手推進水站測試時，先在車子的序列埠按 `k`（假裝口渴）。

**IR 什麼時候發**：IDLE 和 FAULT 時一直發。DOCKED 到 RELEASING 這段關掉，比較省電，也不會干擾。

---

## 3. 程式模組

```
water_station/
├── water_station.ino   // setup()、loop()：只呼叫各模組的 update()
├── config.h            // 腳位、時間參數、Wi-Fi
├── ir_beacon.h/.cpp    // IR 信標 on/off
├── dock_sensor.h/.cpp  // Endstop 去彈跳 → docked / undocked
├── pump.h/.cpp         // 水泵：定時開、硬上限、緊急停
├── link.h/.cpp         // ESP-NOW 收發（格式跟車子 comms.h 一樣）
└── station_fsm.h/.cpp  // 狀態機（第 2 節的流程）
```

原則：
- **全部非阻塞**，用 `millis()` 計時，不用 `delay()`，不然 IR 信標會斷斷續續。
- 硬體模組只「做事」和「回報」，什麼時候做由 `station_fsm` 決定。

### 3.1 `ir_beacon`

TSOP38238 有自動增益控制（AGC），**連續的 38 kHz 會被它當成雜訊壓掉**，一定要分段發。

- **v1 採用：全功率信標**（LEDC 38 kHz、50% duty，用 `micros()` 計時，不會卡住程式）。
  - 格式：發 600 µs、停 600 µs，重複 20 次，再停 12 ms，一輪約 36 ms。跟 `firmware/station_beacon` 一樣。
  - 車上只看接收頭 OUT 是 LOW 的比例，收到時約 0.33，高於 `IR_SEEN_RATIO`（0.08）就算看到。
  - 兩顆接收頭取比例比較高的那顆。靠近水站時用固定速度 `SLOW_SPEED`。
  - 之前試過分級信標（越近收得到越弱的等級、車子就減速），已經拿掉。
- **之後要分辨水站時**：改用 IRremote 每 100 ms 發一個 NEC 碼（`address = STATION_ID`、`command = 0x01`）。每次發送會卡住程式約 68 ms。

### 3.2 `dock_sensor`

- 「到站」= 連續壓住 300 ms；「離站」= 連續放開 300 ms（已包含 50 ms 去彈跳）。
- 原始電位一變就從序列埠印出 `[dock] raw pin = HIGH/LOW`，用來實測觸發電位。
- 觸發電位寫在 `ENDSTOP_ACTIVE_LEVEL`，實測後設定。

### 3.3 `pump`

- `start(ms)`：開水泵，時間到自動關。`stop()`：立刻關。
- **硬上限 `PUMP_MAX_MS`**：不管誰叫它開，時間到一定關。
- `setup()` 第一行就把 Gate 設成 LOW。
- 先用時間控制水量。水泵確定後量出每秒幾 mL，再換算。**【待定】**
- 序列埠測試指令（115200，結尾要有換行）：`p 3000` 開水泵 3 秒（仍受 `PUMP_MAX_MS` 限制），`s` 立刻關。**這個指令不檢查車子有沒有到站。**

### 3.4 `link`（ESP-NOW）

用**廣播**，不用填對方的 MAC。格式跟車子的 `plantpet/comms.h` 一模一樣，改的話兩邊都要改。

```cpp
struct LinkPacket {
  uint32_t magic;  // 0x504C5054 "PLPT"，不對就丟掉
  uint8_t  type;   // 見下表
  uint8_t  seq;
};
```

| type | 方向 | 意思 |
|---|---|---|
| 1 `DOCKED` | 站 → 車 | 限位開關已壓住 |
| 2 `READY` | 車 → 站 | 停好了、排水閥打開了，可以澆水 |
| 3 `STOP_WATER` | 車 → 站 | 喝飽了，停水 |
| 4 `WATER_DONE` | 站 → 車 | 澆水結束 |
| 5 `BYE` | 車 → 站 | 排水閥關好，要離開了 |

規則：每個訊息連送 3 次。`DOCKED` 和 `WATER_DONE` 沒等到車子回應，每 500 ms 重送。

---

## 4. 安全規則

1. 只有在 **Endstop 壓住**而且**車子回了 READY** 時，才開水泵。這樣可以確定通訊是通的，排水閥也已經打開。
2. 澆水中 Endstop 一放開，水泵立刻關。
3. 水泵有硬上限時間，`pump` 模組自己也會擋一次。
4. `DRAIN_TIMEOUT_MS` 要比車子的 `DRAIN_WAIT_MS`（15 s）長。

---

## 5. `config.h` 參數

```cpp
#define IR_PIN                18
#define ENDSTOP_PIN           27
#define PUMP_PIN              26
#define LED_PIN               2
#define ENDSTOP_ACTIVE_LEVEL  LOW      // 實測：壓下 = LOW
#define DOCK_CONFIRM_MS       300
#define LINK_REPEAT           3
#define RESEND_MS             500
#define READY_TIMEOUT_MS      5000
#define WATER_MS              4000     // 量出流量後再調
#define PUMP_MAX_MS           15000
#define DRAIN_TIMEOUT_MS      30000
#define FAULT_RESET_MS        30000
```

腳位以 `config.h` 為準。

---

## 5.1 OTA（無線更新程式）

- 水站和車子都連**電腦熱點**（兩邊 `config.h` 的 `WIFI_SSID` / `WIFI_PASS` 要一樣）。連同一個熱點就在同一個頻道，ESP-NOW 才收得到。
- 熱點要設成 **2.4 GHz**（ESP32 不支援 5 GHz）。Windows：設定 → 網路 → 行動熱點 → 網路頻帶選 2.4 GHz。
- 熱點沒開或沒連上時，ESP-NOW 可能收不到 → 到站時等不到 READY → FAULT。
- 兩邊都關掉 Wi-Fi 省電模式（`setSleep(false)`），不然會漏收 ESP-NOW。
- **第一次一定要用 USB 燒**，之後才能無線更新：
  1. 開電腦熱點，等水站、車子連上（序列埠會印出 IP）。
  2. Arduino IDE →「工具 → 連接埠」選網路埠 `plantpet-station`（水站）或車子的 `OTA_HOSTNAME`。
  3. 上傳，密碼是各自 `config.h` 的 `OTA_PASS`。
- 找不到網路埠的話，用序列埠印出的 IP（Windows 熱點通常是 `192.168.137.x`）。
- 車子的 FTM 會量到熱點（電腦）的距離，所以 `USE_FTM` 改成 `false`。
- 上傳時 `loop()` 會停住，所以開始前水站會關水泵和 IR，車子會緊急停止、關排水。更新完成會自動重開機；失敗的話車子停在 ESTOP，按 `g` 恢復。
- 分區用預設的就有 OTA（兩個 1.25 MB 的 app 區），目前程式約用 75%。
- 密碼寫在 `config.h`，repo 公開的話任何知道密碼、連得上 AP 的人都能燒程式，要的話自己改掉。

## 5.2 狀態網頁

- 用開熱點的電腦打開瀏覽器，輸入 **`http://192.168.137.50`**，同一頁會一起顯示水站和車子。
- IP 是固定的：水站 `192.168.137.50`，車子 `192.168.137.51`。Windows 熱點的網段是 192.168.137.x，電腦本身是 `.1`。
  - 要改 IP 的話，水站改 `config.h` 的 `STATION_IP` / `CAR_STATUS_URL`，車子改 `config.h` 的 `CAR_IP`，兩邊要對得上。
- 車子自己的網頁 `http://192.168.137.51` 也還在，只顯示車子。
- 網頁每 2 秒更新一次，只能看、不能控制。車子沒連上時，車子那一欄會顯示「連不上，重試中…」。
  - 水站顯示：狀態機、車子到站沒、水泵、ESP-NOW、Wi-Fi 訊號、開機時間。
  - 車子顯示：和序列埠 `p` 印出的內容一樣。
- 程式在水站的 `web.cpp`，以及車子的 `plantpet.ino`（`webStatus()`）。
- 水站每處理一個請求會卡幾 ms，那一下的 IR 脈衝會變長，車子可能判錯一次等級。網頁不要開好幾個分頁一直刷新。

## 6. 開發順序

1. **Endstop**：序列埠印出壓下／放開，確認觸發電位。
2. **水泵**：用序列埠指令開關，量流量，測硬上限。
3. **IR 發送**：車上兩顆 TSOP 收，量左右判斷的範圍。
4. **ESP-NOW**：車子按 `k` 進找水狀態，壓下 Endstop，確認收到 READY、舵機轉動。
5. 整個流程串起來實測。

---

## 7. 待確認

- 水泵型號、供電電壓、流量；軟管怎麼固定在盆口上方。
- Endstop 板的觸發電位。
- KY-005 能不能插進 KY 塔原本放 KY-022 的插槽。
- 車子 MG90S 實際接的腳位，以及 `CLOSE_DEG`。

## 8. 之後再加（第一版不做）

- WiFi FTM 遠距離測距（水站要換成 ESP32-C3／S3）。
- 車子主動送「要水」、IR 只在需要時才開。
- 水桶水位、廢水瓶滿水偵測（2 L 瓶躺著只能裝約 0.6 L）。
- IR 近距離降功率（近處全功率 IR 會被牆面反射，到處都收得到）。
