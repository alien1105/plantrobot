#pragma once
#include <stdint.h>

// 車子那邊要用同一份 Msg 和 type 編號
enum MsgType : uint8_t { MSG_DOCKED = 1, MSG_OPEN_DRAIN = 2, MSG_DRAIN_DONE = 3, MSG_ACK = 4 };

struct __attribute__((packed)) Msg {
  uint8_t  station_id;
  uint8_t  type;
  uint16_t seq;   // 配對 ACK、去除重複
  uint16_t arg;   // 例如排水秒數
};

enum LinkStatus : uint8_t { LINK_IDLE, LINK_PENDING, LINK_ACKED, LINK_FAILED };

bool       linkBegin();                          // 失敗回 false
void       linkSend(uint8_t type, uint16_t arg); // 等 ACK，ACK_TIMEOUT_MS 重送，最多 ACK_RETRY 次
void       linkUpdate();
LinkStatus linkStatus();                         // 最近一次 linkSend 的結果
bool       linkTakeDrainDone();                  // 收到 DRAIN_DONE 回 true 一次
