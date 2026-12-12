// Host test for dns_tx_pure.h (P0-08). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/test_dns_tx_pure.cpp
#include <cassert>
#include <cstdio>
#include "dns_tx_pure.h"

static void testServfailRoundTrip() {
  uint8_t out[512];
  const size_t n = dnsTxBuildServfail(0xABCD, "tesla.com", 1, out, sizeof(out));
  assert(n == 12 + 6 + 4 + 1 + 4);  // header + labels + root + type + class
  assert(out[0] == 0xAB && out[1] == 0xCD);
  assert((out[2] & 0x80) != 0);      // response
  assert((out[3] & 0x0F) == 2);      // SERVFAIL
  char name[64];
  uint16_t qtype = 0;
  assert(dnsTxParseReplyQuestion(out, n, name, sizeof(name), &qtype));
  assert(strcmp(name, "tesla.com") == 0 && qtype == 1);
  // A reply without QR is a query, not a reply.
  uint8_t q2[512];
  memcpy(q2, out, n);
  q2[2] = 0x01;
  assert(!dnsTxParseReplyQuestion(q2, n, name, sizeof(name), &qtype));
  // Truncated question is rejected.
  assert(!dnsTxParseReplyQuestion(out, n - 3, name, sizeof(name), &qtype));
  // Output capacity is respected.
  assert(dnsTxBuildServfail(1, "tesla.com", 1, out, 20) == 0);
}

static void testAllocateAndMatch() {
  DnsTxTable t = {};
  const int a = dnsTxAllocate(t, 0x0A00A8C0u, 5353, 0x1234, "tesla.com", 1, 0xBEEF, 1000);
  assert(a >= 0 && t.e[a].txid == 0xBEEF && dnsTxInFlight(t) == 1);
  assert(dnsTxFindReply(t, 0xBEEF, "tesla.com", 1) == a);
  assert(dnsTxFindReply(t, 0xBEEF, "tesla.com", 28) == -1);  // AAAA reply must not match an A query
  assert(t.mismatched == 1);
  assert(dnsTxFindReply(t, 0xBEEE, "tesla.com", 1) == -1);   // unknown ID
  dnsTxRelease(t, a);
  assert(dnsTxInFlight(t) == 0);
}

// Concurrent queries for the same name keep separate IDs and clients.
static void testConcurrentSameName() {
  DnsTxTable t = {};
  const int a = dnsTxAllocate(t, 1, 1000, 7, "maps.example.org", 1, 500, 100);
  const int b = dnsTxAllocate(t, 2, 2000, 7, "maps.example.org", 1, 500, 100);
  assert(a >= 0 && b >= 0 && a != b);
  assert(t.e[a].txid != t.e[b].txid);   // colliding candidate was advanced
  uint8_t wire[2] = {};
  dnsTxWriteWireId(t.e[b], wire);
  const uint16_t encoded = (uint16_t)((wire[0] << 8) | wire[1]);
  assert(encoded != 500 && dnsTxFindReply(t, encoded, "maps.example.org", 1) == b);
  assert(t.e[b].clientAddr == 2 && t.e[b].clientPort == 2000);
}

static void testFullTableCountsDrops() {
  DnsTxTable t = {};
  for (uint16_t i = 0; i < DNS_TX_CAPACITY; ++i)
    assert(dnsTxAllocate(t, 1, 1, i, "a.example.com", 1, (uint16_t)(100 + i), 1000) >= 0);
  assert(dnsTxAllocate(t, 1, 1, 99, "a.example.com", 1, 9, 1000) == -1);
  assert(t.full == 1);
  dnsTxRelease(t, 0);
  assert(dnsTxAllocate(t, 1, 1, 99, "a.example.com", 1, 9, 1000) >= 0);
}

static void testOverlongNameRejected() {
  DnsTxTable t = {};
  char longName[DNS_TX_NAME_MAX + 8];
  memset(longName, 'a', sizeof(longName) - 1);
  longName[sizeof(longName) - 1] = '\0';
  assert(dnsTxAllocate(t, 1, 1, 1, longName, 1, 1, 1000) == -1);
  assert(dnsTxInFlight(t) == 0);
}

// Expiry: oldest deadline first; each expired entry counted once.
static void testExpiryOrder() {
  DnsTxTable t = {};
  const int late = dnsTxAllocate(t, 1, 1, 1, "late.example.com", 1, 10, 3000);
  const int early = dnsTxAllocate(t, 1, 1, 2, "early.example.com", 1, 20, 2000);
  assert(dnsTxNextExpired(t, 1999) == -1);
  assert(dnsTxNextExpired(t, 2500) == early);
  dnsTxRelease(t, early);
  assert(dnsTxNextExpired(t, 2500) == -1);
  assert(dnsTxNextExpired(t, 3000) == late);
  dnsTxRelease(t, late);
  assert(t.timeouts == 2 && dnsTxInFlight(t) == 0);
}

// The millis() counter wraps; deadlines must still order correctly.
static void testWraparound() {
  DnsTxTable t = {};
  const uint32_t base = 0xFFFFFF00u;
  const int s = dnsTxAllocate(t, 1, 1, 1, "wrap.example.com", 1, 5, base + 0x200u);
  assert(dnsTxNextExpired(t, base + 0x100u) == -1);
  assert(dnsTxNextExpired(t, base + 0x200u) == s);  // wrapped past zero, still due
}

int main() {
  testServfailRoundTrip();
  testAllocateAndMatch();
  testConcurrentSameName();
  testFullTableCountsDrops();
  testOverlongNameRejected();
  testExpiryOrder();
  testWraparound();
  std::puts("PASS: DNS transaction table (match by ID and question, concurrency, full table, expiry, wraparound)");
  return 0;
}
