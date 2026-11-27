// Host test for network_events_pure.h (P0-06). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/test_network_events_pure.cpp
#include <cassert>
#include <cstdio>
#include <cstring>
#include "network_events_pure.h"

static void testEmptyLog() {
  NetEventLog log;
  NetEvent out[8];
  uint32_t missed = 99, next = 99;
  assert(netEventLatestSeq(log) == 0);
  assert(netEventOldestSeq(log) == 1);
  assert(netEventRead(log, 0, out, 8, &missed, &next) == 0);
  assert(missed == 0 && next == 0);
}

static void testOrderAndTypes() {
  NetEventLog log;
  netEventAppend(log, 100, NET_EV_AP_UP, 0, 0);
  netEventAppend(log, 200, NET_EV_STA_DOWN, 15, 0);
  netEventAppend(log, 300, NET_EV_NAPT_ON, 1, 0);
  NetEvent out[8];
  uint32_t missed = 0, next = 0;
  const uint32_t n = netEventRead(log, 0, out, 8, &missed, &next);
  assert(n == 3 && missed == 0 && next == 3);
  assert(out[0].seq == 1 && out[0].type == NET_EV_AP_UP && out[0].ms == 100);
  assert(out[1].seq == 2 && out[1].arg0 == 15);
  assert(out[2].seq == 3 && out[2].ms == 300);
  assert(std::strcmp(netEventTypeName(out[1].type), "STA_DOWN") == 0);
  // Incremental read returns only new events.
  assert(netEventRead(log, 2, out, 8, &missed, &next) == 1 && out[0].seq == 3);
  assert(netEventRead(log, 3, out, 8, &missed, &next) == 0 && next == 3);
}

// Overflow: the newest NET_EVENT_CAPACITY events are retained and the reader is told what it missed.
static void testOverflowReportsMissed() {
  NetEventLog log;
  for (uint32_t i = 0; i < NET_EVENT_CAPACITY + 40; ++i) netEventAppend(log, i, NET_EV_CLIENT_JOIN, (int32_t)i, 0);
  assert(netEventLatestSeq(log) == NET_EVENT_CAPACITY + 40);
  assert(netEventOldestSeq(log) == 41);
  NetEvent out[16];
  uint32_t missed = 0, next = 0;
  uint32_t n = netEventRead(log, 0, out, 16, &missed, &next);
  assert(n == 16 && missed == 40);
  assert(out[0].seq == 41 && out[0].arg0 == 40);
  assert(next == 56);
  // Continuing from the cursor loses nothing further.
  n = netEventRead(log, next, out, 16, &missed, &next);
  assert(n == 16 && missed == 0 && out[0].seq == 57);
}

// A cursor from before a reboot (ahead of the log) restarts cleanly.
static void testStaleCursorRestarts() {
  NetEventLog log;
  netEventAppend(log, 1, NET_EV_AP_UP, 0, 0);
  netEventAppend(log, 2, NET_EV_AP_DOWN, 0, 0);
  NetEvent out[8];
  uint32_t missed = 7, next = 0;
  const uint32_t n = netEventRead(log, 5000, out, 8, &missed, &next);
  // The cursor is ahead of the log: the reader restarts at the oldest event.
  assert(n == 2 && out[0].seq == 1 && out[1].seq == 2);
  assert(missed == 0 && next == 2);
}

// Strict monotonicity across the ring wrap.
static void testSequenceAcrossWrap() {
  NetEventLog log;
  for (uint32_t i = 0; i < 3 * NET_EVENT_CAPACITY; ++i) netEventAppend(log, i, NET_EV_NAPT_OFF, 0, 0);
  const NetEvent &last = log.ring[(netEventLatestSeq(log) - 1u) % NET_EVENT_CAPACITY];
  assert(last.seq == netEventLatestSeq(log));
  assert(netEventOldestSeq(log) == netEventLatestSeq(log) - NET_EVENT_CAPACITY + 1u);
}

static void testLockedRecordUsesGlobalLog() {
  netEventLog = NetEventLog();
  netEventRecord(10, NET_EV_STA_JOIN_REQ);
  netEventRecord(20, NET_EV_STA_JOIN_TIMEOUT);
  assert(netEventLatestSeq(netEventLog) == 2);
  assert(netEventLog.ring[1].type == NET_EV_STA_JOIN_TIMEOUT);
  NetEvent out[4];
  uint32_t missed = 0, next = 0;
  assert(netEventRead(netEventLog, 0, out, 4, &missed, &next) == 2 && next == 2);
}

int main() {
  testEmptyLog();
  testOrderAndTypes();
  testOverflowReportsMissed();
  testStaleCursorRestarts();
  testSequenceAcrossWrap();
  testLockedRecordUsesGlobalLog();
  std::puts("PASS: network event log (order, incremental reads, overflow, stale cursor, wrap, locked record)");
  return 0;
}
