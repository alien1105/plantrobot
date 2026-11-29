const int AO_PIN = 1;   // AO → GPIO1（ESP32-S3 的 ADC1；舊的 34 在 S3 上不能用）
const int DO_PIN = 7;   // DO → GPIO7（只是測試用，主程式不接 DO）

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(AO_PIN, ADC_11db);
  pinMode(DO_PIN, INPUT);
}

void loop() {
  int ao = analogRead(AO_PIN);   // 0~4095，通常越亮越低
  int d  = digitalRead(DO_PIN);  // LOW = 亮

  Serial.print("AO: ");
  Serial.print(ao);
  Serial.print("\tDO: ");
  Serial.println(d == LOW ? "亮" : "暗");

  delay(200);
}