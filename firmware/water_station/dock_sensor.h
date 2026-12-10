#pragma once

void dockBegin();
void dockUpdate();
bool dockIsDocked();   // 連續壓住 DOCK_CONFIRM_MS 才算到站，連續放開同樣時間才算離站
