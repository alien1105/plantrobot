/*
 * ESP32-S3 + MG90S 伺服馬達（PlantPet 排水閥）
 * --------------------------------------------------
 * 不需額外函式庫，使用 ESP32 Arduino Core 3.x 內建的 LEDC PWM。
 * （若用 Core 2.x，見檔案最下方的替代寫法）
 *
 * 接線：
 *   MG90S 棕線 (GND)    → 電源 GND，且必須和 ESP32 GND 共地
 *   MG90S 紅線 (VCC)    → 5V（XL6009 調到 5V 輸出），不要接 ESP32 的 3V3
 *   MG90S 橘線 (Signal) → ESP32-S3-CAM 的 G14（左排最下面、5V 正上方）
 *   注意：GOOUUU ESP32-S3-CAM 的 G4~G13、G15~G18 被鏡頭佔用，不能接舵機。
 *   建議在舵機電源端並一顆 470uF 以上電解電容，避免轉動時電壓掉下來讓 ESP32 重開。
 *
 * 序列埠指令（115200 baud，換行結尾）：
 *   o        → 開閥（擋塊離開出水口）
 *   c        → 關閥（擋塊堵住出水口）
 *   0~180    → 直接轉到指定角度（用來校正開/關角度）
 *   d        → 關閉 PWM 讓舵機放鬆（省電、降噪）
 */

const int SERVO_PIN = 14;         // 訊號腳；其他可用：G1, G2, G21, G38~G42, G47

// ---- PWM 參數 ----
const int PWM_FREQ = 50;          // 舵機標準 50 Hz（週期 20 ms）
const int PWM_RES  = 14;          // 14 位元解析度：0~16383
const int MIN_US   = 500;         // MG90S 0° 脈寬（實測可在 500~600 間微調）
const int MAX_US   = 2400;        // MG90S 180° 脈寬（實測可在 2300~2500 間微調）

// ---- 排水閥位置（裝上連桿後自己校正）----
int ANGLE_CLOSED = 20;            // 擋塊推到滑軌頂端、堵住出水口
int ANGLE_OPEN   = 110;           // 擋塊下滑、讓水流出

int currentAngle = -1;
bool attached = false;

// 角度 → duty
uint32_t angleToDuty(int angle) {
  angle = constrain(angle, 0, 180);
  int us = map(angle, 0, 180, MIN_US, MAX_US);
  // duty = 脈寬 / 週期 × 最大值
  return (uint32_t)((uint64_t)us * ((1 << PWM_RES) - 1) / 20000);
}

void servoAttach() {
  if (!attached) {
    ledcAttach(SERVO_PIN, PWM_FREQ, PWM_RES);
    attached = true;
  }
}

void servoDetach() {
  if (attached) {
    ledcDetach(SERVO_PIN);
    attached = false;
    Serial.println("PWM 已關閉，舵機放鬆");
  }
}

// 直接跳到角度
void servoWrite(int angle) {
  servoAttach();
  ledcWrite(SERVO_PIN, angleToDuty(angle));
  currentAngle = constrain(angle, 0, 180);
}

// 平滑移動：每步 1°，stepDelay 毫秒，避免連桿/擋塊被猛撞
void servoMoveSmooth(int target, int stepDelay = 8) {
  target = constrain(target, 0, 180);
  if (currentAngle < 0) {           // 第一次不知道位置，直接到位
    servoWrite(target);
    delay(500);
    return;
  }
  int step = (target > currentAngle) ? 1 : -1;
  while (currentAngle != target) {
    servoWrite(currentAngle + step);
    delay(stepDelay);
  }
}

void valveOpen() {
  Serial.println("開閥");
  servoMoveSmooth(ANGLE_OPEN);
}

void valveClose() {
  Serial.println("關閥");
  servoMoveSmooth(ANGLE_CLOSED);
  // 關閥後保持 PWM，讓舵機持續出力壓住擋塊（防漏水）。
  // 若擋塊本身卡得住、不需出力，可在這裡呼叫 servoDetach() 省電。
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("MG90S 排水閥測試：o=開, c=關, 0~180=角度, d=放鬆");

  servoWrite(ANGLE_CLOSED);   // 開機預設關閥
  delay(500);
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length() == 0) return;

    if (cmd == "o") {
      valveOpen();
    } else if (cmd == "c") {
      valveClose();
    } else if (cmd == "d") {
      servoDetach();
    } else if (isDigit(cmd[0])) {
      int a = cmd.toInt();
      Serial.printf("轉到 %d°\n", a);
      servoMoveSmooth(a);
    } else {
      Serial.println("未知指令");
    }
  }
}

/*
 * ---- 若你的 Arduino ESP32 Core 是 2.x ----
 * ledcAttach / ledcWrite(pin, ...) 是 3.x 的 API。2.x 請改成：
 *
 *   const int CH = 0;
 *   ledcSetup(CH, PWM_FREQ, PWM_RES);
 *   ledcAttachPin(SERVO_PIN, CH);
 *   ledcWrite(CH, duty);
 *   ledcDetachPin(SERVO_PIN);
 *
 * 查版本：Arduino IDE → 工具 → 開發板 → 開發板管理員 → 搜尋 esp32。
 */