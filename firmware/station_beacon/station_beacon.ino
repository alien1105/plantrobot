/*
 * PlantPet 水站 IR 信標
 * 一直發 38kHz 的脈衝串，車上的 IR 接收頭（VS1838B 等）收到時輸出 LOW。
 * 車子不解碼，只看「收到的比例」，所以格式很簡單。
 *
 * 這版是給 ESP32 系列（esp32 core 3.x）用的。水站如果是 Arduino Uno，
 * 改用 IRremote 函式庫一直送任意 NEC 碼也可以。
 *
 * 接線：GPIO → 220Ω → NPN（例如 2N2222/S8050）基極
 *       IR LED（940nm）+ 限流電阻（約 33–47Ω @5V）接在 5V 與 NPN 集極之間
 *       直接用 GPIO 推 IR LED 太弱，射不遠
 */
const int IR_LED_PIN = 4;

void burst(int n) {
  for (int i = 0; i < n; i++) {
    ledcWrite(IR_LED_PIN, 128);   // 50% duty 的 38kHz
    delayMicroseconds(600);
    ledcWrite(IR_LED_PIN, 0);
    delayMicroseconds(600);
  }
}

void setup() {
  ledcAttach(IR_LED_PIN, 38000, 8);
}

void loop() {
  burst(20);   // 約 24ms 的脈衝串
  delay(12);   // 留空檔，讓接收頭的自動增益恢復
}
