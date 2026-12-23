#pragma once

enum StationState { ST_IDLE, ST_DOCKED, ST_WATERING, ST_SOAKING, ST_DRAINING, ST_RELEASING, ST_FAULT };

void         fsmBegin();
void         fsmUpdate();
StationState fsmState();
const char  *fsmStateName();
