#pragma once
#include <stdint.h>

// ---- 訊息（跟車子 plantpet/comms.h 一模一樣，改的話兩邊都要改）----
enum MsgType : uint8_t {
  MSG_DOCKED     = 1,   // 水站 → 車：限位開關被壓下了
  MSG_READY      = 2,   // 車 → 水站：停好了、排水打開了，可以澆水
  MSG_STOP_WATER = 3,   // 車 → 水站：喝飽了，停止澆水
  MSG_WATER_DONE = 4,   // 水站 → 車：澆水結束
  MSG_BYE        = 5,   // 車 → 水站：排水關好，要離開了
};
struct __attribute__((packed)) LinkPacket {
  uint32_t magic;
  uint8_t  type;
  uint8_t  seq;
};
constexpr uint32_t LINK_MAGIC = 0x504C5054;   // "PLPT"

bool     linkBegin();            // 失敗回 false
void     linkSend(MsgType t);    // 廣播，連送 LINK_REPEAT 次；要不要重送由 station_fsm 決定
bool     linkTake(MsgType t);    // 收到過這個訊息？（拿了就清掉）
void     linkClear();            // 清掉之前收到的
uint8_t  linkLastType();         // 最後收到車子的訊息，0 = 開機到現在都沒收到過（網頁顯示用）
uint32_t linkLastAt();           // 收到的時間 millis()
