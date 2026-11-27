#pragma once
#include <stdint.h>

// Fixed-capacity network command queue (P0-02 prerequisite, pure logic).
//
// Web handlers and other tasks submit intents here; the network owner drains
// them. Commands carry only an enum and small integers. Credentials are never
// queued: a handler writes NVS first, then submits a reference to the new
// generation. No heap, no blocking, no Wi-Fi calls.
#ifndef NET_COMMAND_CAPACITY
#define NET_COMMAND_CAPACITY 8
#endif

enum NetCommandType : uint8_t {
  NET_CMD_NONE = 0,
  NET_CMD_APPLY_AP_CONFIG,     // AP SSID/password changed in NVS
  NET_CMD_APPLY_STA_CONFIG,    // STA SSID/password changed in NVS
  NET_CMD_STA_ENABLE,
  NET_CMD_STA_DISABLE,
  NET_CMD_REFRESH_STATUS,
  NET_CMD_RECOVER_AP,
  NET_CMD_APPLY_DNS_CONFIG,
  NET_CMD_TYPE_COUNT
};

struct NetCommand {
  uint8_t type;
  uint32_t id;      // submitter-assigned, monotonically increasing
  int32_t arg;      // command-specific, e.g. config generation
};

enum NetCommandResult : uint8_t {
  NET_CMD_ACCEPTED = 0,
  NET_CMD_COALESCED,   // identical pending command already queued
  NET_CMD_REJECTED_FULL,
  NET_CMD_REJECTED_INVALID
};

struct NetCommandQueue {
  NetCommand items[NET_COMMAND_CAPACITY];
  uint8_t head = 0;     // next to pop
  uint8_t count = 0;
  uint32_t dropped = 0;     // rejected because full
  uint32_t coalesced = 0;   // duplicates merged into a pending command
  uint8_t highWater = 0;
};

// Submit one command. A pending command with the same type and arg is merged,
// because repeating it cannot change the outcome of the owner's next drain.
static inline NetCommandResult netCommandSubmit(NetCommandQueue &q, uint8_t type, uint32_t id, int32_t arg) {
  if (type == NET_CMD_NONE || type >= NET_CMD_TYPE_COUNT) return NET_CMD_REJECTED_INVALID;
  for (uint8_t i = 0; i < q.count; ++i) {
    const NetCommand &c = q.items[(q.head + i) % NET_COMMAND_CAPACITY];
    if (c.type == type && c.arg == arg) {
      q.coalesced++;
      return NET_CMD_COALESCED;
    }
  }
  if (q.count >= NET_COMMAND_CAPACITY) {
    q.dropped++;
    return NET_CMD_REJECTED_FULL;
  }
  q.items[(q.head + q.count) % NET_COMMAND_CAPACITY] = NetCommand{type, id, arg};
  q.count++;
  if (q.count > q.highWater) q.highWater = q.count;
  return NET_CMD_ACCEPTED;
}

// Pop the oldest command. Returns false when empty.
static inline bool netCommandPop(NetCommandQueue &q, NetCommand &out) {
  if (q.count == 0) return false;
  out = q.items[q.head];
  q.head = (uint8_t)((q.head + 1) % NET_COMMAND_CAPACITY);
  q.count--;
  return true;
}
