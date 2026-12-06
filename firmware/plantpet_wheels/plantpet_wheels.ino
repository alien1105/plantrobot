/*
 * PlantPet 輪子移動控制
 * 硬體：GOOUUU ESP32-S3 + TB6612FNG + N20 減速馬達 ×2（差速驅動）
 * 環境：Arduino IDE，esp32 開發板套件 3.x（使用 ledcAttach / ledcWrite 新 API）
 *
 * 接線（TB6612FNG → ESP32-S3）
 *   PWMA → GPIO11    PWMB → GPIO14
 *   AIN1 → GPIO12    BIN1 → GPIO15
 *   AIN2 → GPIO13    BIN2 → GPIO16
 *   STBY → GPIO17   （2026-11-30 版接線，跟 firmware/plantpet 一致）
 *   VCC  → 3.3V      VM   → 充放電模組 5V
 *   GND  → GND（ESP32、TB6612、電池三者共地）
 *   A01/A02 → 左馬達   B01/B02 → 右馬達
 *
 * 腳位避開：0/3/45/46（開機腳）、19/20（USB）、26–37（Flash / PSRAM）、
 *           並保留 GPIO1–10（ADC1）給光敏電阻與土壤濕度感測器。
 *
 * 序列埠測試（115200）：
 *   w 前進  s 後退  a 原地左轉  d 原地右轉
 *   q 左前弧線  e 右前弧線  x 煞車  c 滑行  z 待機
 *   + / - 調整速度
 */

// ---------- 腳位 ----------
const int AIN1 = 12, AIN2 = 13, PWMA = 11;   // 左輪
const int BIN1 = 15, BIN2 = 16, PWMB = 14;   // 右輪
const int STBY = 17;

// ---------- PWM 設定 ----------
const uint32_t PWM_FREQ = 20000;  // 20 kHz，超出人耳範圍，馬達不會嘰嘰叫
const uint8_t  PWM_BITS = 8;      // 0–255
const int      PWM_MAX  = (1 << PWM_BITS) - 1;

// ---------- 校正參數 ----------
// 馬達裝反時把對應的值改成 true，就不用重新焊線
const bool INVERT_LEFT  = false;
const bool INVERT_RIGHT = false;
// 兩顆 N20 轉速不一定一樣，直線跑偏時微調（0.0–1.0）
float trimLeft  = 1.00;
float trimRight = 1.00;
// N20 低於某個 PWM 會轉不動，給一個最低啟動值
const int MIN_PWM = 60;

int baseSpeed = 100;  // 預設速度（0–255）

// ---------- 底層：單顆馬達 ----------
// speed：-255 ~ 255，正值前進、負值後退、0 煞車
void setMotor(int in1, int in2, int pwmPin, int speed, bool invert, float trim) {
  if (invert) speed = -speed;
  speed = constrain(speed, -PWM_MAX, PWM_MAX);

  if (speed == 0) {               // 短路煞車
    digitalWrite(in1, HIGH);
    digitalWrite(in2, HIGH);
    ledcWrite(pwmPin, 0);
    return;
  }

  int duty = abs(speed) * trim;
  duty = map(duty, 1, PWM_MAX, MIN_PWM, PWM_MAX);  // 把 1–255 映射到可動區間

  digitalWrite(in1, speed > 0 ? HIGH : LOW);
  digitalWrite(in2, speed > 0 ? LOW  : HIGH);
  ledcWrite(pwmPin, duty);
}

// ---------- 中層：兩輪同時控制 ----------
void drive(int left, int right) {
  digitalWrite(STBY, HIGH);
  setMotor(AIN1, AIN2, PWMA, left,  INVERT_LEFT,  trimLeft);
  setMotor(BIN1, BIN2, PWMB, right, INVERT_RIGHT, trimRight);
}

// ---------- 高層：動作 ----------
void forward(int spd = -1)   { if (spd < 0) spd = baseSpeed; drive( spd,  spd); }
void backward(int spd = -1)  { if (spd < 0) spd = baseSpeed; drive(-spd, -spd); }
void spinLeft(int spd = -1)  { if (spd < 0) spd = baseSpeed; drive(-spd,  spd); }  // 原地左轉
void spinRight(int spd = -1) { if (spd < 0) spd = baseSpeed; drive( spd, -spd); }  // 原地右轉
void arcLeft(int spd = -1)   { if (spd < 0) spd = baseSpeed; drive(spd / 2, spd); }
void arcRight(int spd = -1)  { if (spd < 0) spd = baseSpeed; drive(spd, spd / 2); }

void brake() { drive(0, 0); }   // 立刻停（短路煞車）

void coast() {                  // 放空滑行
  digitalWrite(AIN1, LOW); digitalWrite(AIN2, LOW);
  digitalWrite(BIN1, LOW); digitalWrite(BIN2, LOW);
  ledcWrite(PWMA, 0);
  ledcWrite(PWMB, 0);
}

void standby() {                // 進入待機，省電
  coast();
  digitalWrite(STBY, LOW);
}

// 平滑加減速，避免 18650 瞬間大電流造成升壓板掉電重開機
void rampTo(int targetL, int targetR, int stepDelayMs = 5) {
  static int curL = 0, curR = 0;
  while (curL != targetL || curR != targetR) {
    if (curL < targetL) curL++; else if (curL > targetL) curL--;
    if (curR < targetR) curR++; else if (curR > targetR) curR--;
    drive(curL, curR);
    delay(stepDelayMs);
  }
}

// 計時動作：做 ms 毫秒後煞車（趨光掃描、對站微調時好用）
void moveFor(void (*action)(int), int spd, unsigned long ms) {
  action(spd);
  delay(ms);
  brake();
}

// ---------- 初始化 ----------
void setup() {
  Serial.begin(115200);

  pinMode(AIN1, OUTPUT); pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT); pinMode(BIN2, OUTPUT);
  pinMode(STBY, OUTPUT);

  ledcAttach(PWMA, PWM_FREQ, PWM_BITS);
  ledcAttach(PWMB, PWM_FREQ, PWM_BITS);

  standby();
  delay(500);
  Serial.println("PlantPet wheels ready. w/a/s/d/q/e  x=煞車 c=滑行 z=待機 +/-=速度");
}

// ---------- 主迴圈：序列埠遙控測試 ----------
void loop() {
  if (!Serial.available()) return;
  char cmd = Serial.read();

  switch (cmd) {
    case 'w': forward();   break;
    case 's': backward();  break;
    case 'a': spinLeft();  break;
    case 'd': spinRight(); break;
    case 'q': arcLeft();   break;
    case 'e': arcRight();  break;
    case 'x': brake();     break;
    case 'c': coast();     break;
    case 'z': standby();   break;
    case '+': baseSpeed = min(baseSpeed + 20, PWM_MAX); break;
    case '-': baseSpeed = max(baseSpeed - 20, 0);       break;
    case 'r':  // 示範：緩加速前進 → 緩停
      rampTo(baseSpeed, baseSpeed);
      delay(1000);
      rampTo(0, 0);
      break;
    default: return;  // 忽略換行等字元
  }
  Serial.printf("cmd=%c  speed=%d\n", cmd, baseSpeed);
}
