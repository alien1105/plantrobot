#pragma once
#include <stdint.h>

void pumpBegin();             // setup() 第一個呼叫：Gate 先拉 LOW
void pumpStart(uint32_t ms);  // 超過 PUMP_MAX_MS 會被截短
void pumpStop();
void pumpUpdate();
bool pumpRunning();
