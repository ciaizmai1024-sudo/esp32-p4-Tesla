// Host test for network_command_pure.h (P0-02 prerequisite). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/test_network_command_pure.cpp
#include <cassert>
#include <cstdio>
#include "network_command_pure.h"

static void testFifoOrder() {
  NetCommandQueue q;
  assert(netCommandSubmit(q, NET_CMD_STA_ENABLE, 1, 0) == NET_CMD_ACCEPTED);
  assert(netCommandSubmit(q, NET_CMD_APPLY_AP_CONFIG, 2, 7) == NET_CMD_ACCEPTED);
  NetCommand c{};
  assert(netCommandPop(q, c) && c.type == NET_CMD_STA_ENABLE && c.id == 1);
  assert(netCommandPop(q, c) && c.type == NET_CMD_APPLY_AP_CONFIG && c.arg == 7);
  assert(!netCommandPop(q, c));
}

// Repeated identical intents collapse into one pending command.
static void testCoalescesDuplicates() {
  NetCommandQueue q;
  assert(netCommandSubmit(q, NET_CMD_REFRESH_STATUS, 1, 0) == NET_CMD_ACCEPTED);
  assert(netCommandSubmit(q, NET_CMD_REFRESH_STATUS, 2, 0) == NET_CMD_COALESCED);
  assert(q.count == 1 && q.coalesced == 1);
  // Same type with a different generation is a different intent.
  assert(netCommandSubmit(q, NET_CMD_REFRESH_STATUS, 3, 1) == NET_CMD_ACCEPTED);
  assert(q.count == 2);
}

static void testFullQueueCountsDrops() {
  NetCommandQueue q;
  for (int32_t i = 0; i < NET_COMMAND_CAPACITY; ++i)
    assert(netCommandSubmit(q, NET_CMD_APPLY_DNS_CONFIG, (uint32_t)i, i) == NET_CMD_ACCEPTED);
  assert(q.highWater == NET_COMMAND_CAPACITY);
  assert(netCommandSubmit(q, NET_CMD_RECOVER_AP, 99, 0) == NET_CMD_REJECTED_FULL);
  assert(q.dropped == 1 && q.count == NET_COMMAND_CAPACITY);
  // Draining frees space and the oldest command comes out first.
  NetCommand c{};
  assert(netCommandPop(q, c) && c.arg == 0);
  assert(netCommandSubmit(q, NET_CMD_RECOVER_AP, 100, 0) == NET_CMD_ACCEPTED);
  assert(q.count == NET_COMMAND_CAPACITY);
}

static void testInvalidTypesRejected() {
  NetCommandQueue q;
  assert(netCommandSubmit(q, NET_CMD_NONE, 1, 0) == NET_CMD_REJECTED_INVALID);
  assert(netCommandSubmit(q, NET_CMD_TYPE_COUNT, 2, 0) == NET_CMD_REJECTED_INVALID);
  assert(q.count == 0 && q.dropped == 0);
}

// Wraparound of the ring indices across many submit/pop cycles.
static void testRingWrap() {
  NetCommandQueue q;
  NetCommand c{};
  for (uint32_t i = 0; i < 100; ++i) {
    assert(netCommandSubmit(q, NET_CMD_STA_DISABLE, i, (int32_t)i) == NET_CMD_ACCEPTED);
    assert(netCommandPop(q, c) && c.id == i);
  }
  assert(q.count == 0 && q.highWater == 1);
}

int main() {
  testFifoOrder();
  testCoalescesDuplicates();
  testFullQueueCountsDrops();
  testInvalidTypesRejected();
  testRingWrap();
  std::puts("PASS: network command queue (FIFO, coalescing, full-queue drops, invalid types, ring wrap)");
  return 0;
}
