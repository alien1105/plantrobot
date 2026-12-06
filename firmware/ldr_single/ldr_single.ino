/*
 * 單顆光敏電阻測試：量數值，用來決定 plantpet/config.h 的光感門檻
 * 接線：模組 VCC → 3.3V（不要接 5V）、GND → GND、AO → G1、DO → G7（DO 可不接）
 *
 * 「亮度」那欄跟主程式用的一樣（已反轉：0 = 全暗、4095 = 很亮），直接填進 config.h
 * 「AO」是模組原始輸出（越亮越低）
 */
const int AO_PIN = 1;   // ESP32-S3 的 ADC1
const int DO_PIN = 7;   // 只是測試用，主程式不接 DO

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(AO_PIN, ADC_11db);
  pinMode(DO_PIN, INPUT);
}

void loop() {
  long acc = 0;
  for (int k = 0; k < 8; k++) acc += analogRead(AO_PIN);   // 讀 8 次平均，跟主程式一樣
  int ao = acc / 8;
  int light = 4095 - ao;
  int d = digitalRead(DO_PIN);   // LOW = 亮

  Serial.printf("亮度（主程式用）: %4d\tAO: %4d\tDO: %s\n", light, ao, d == LOW ? "亮" : "暗");
  delay(300);
}
