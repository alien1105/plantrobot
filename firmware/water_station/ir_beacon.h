#pragma once

void irBegin();
void irEnable(bool on);   // 關掉時 LED 立刻熄
void irUpdate();          // 每圈 loop() 呼叫
