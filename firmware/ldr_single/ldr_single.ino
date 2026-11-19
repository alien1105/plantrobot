const int AO_PIN = 34;  // AO → P34
const int DO_PIN = 35;  // DO → P35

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