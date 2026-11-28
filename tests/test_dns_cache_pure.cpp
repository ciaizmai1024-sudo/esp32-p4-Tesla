// Host test for dns_cache_pure.h (P0-07). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I. tests/test_dns_cache_pure.cpp
#include <cassert>
#include <cstdio>
#include "dns_cache_pure.h"

// Builds a reply for `name` (dotted) with the given answer TTLs. Answers use name compression.
static size_t buildReply(uint8_t *out, const char *name, uint16_t id, uint8_t rcode, uint8_t flags2,
                         const uint32_t *ttls, uint16_t count) {
  size_t n = 0;
  out[n++] = (uint8_t)(id >> 8); out[n++] = (uint8_t)(id & 0xFF);
  out[n++] = (uint8_t)(0x80 | flags2); out[n++] = rcode;
  out[n++] = 0; out[n++] = 1;
  out[n++] = 0; out[n++] = count;
  out[n++] = 0; out[n++] = 0; out[n++] = 0; out[n++] = 0;
  const size_t qStart = n;
  const char *p = name;
  while (*p) {
    const char *dot = strchr(p, '.');
    const size_t l = dot ? (size_t)(dot - p) : strlen(p);
    out[n++] = (uint8_t)l; memcpy(out + n, p, l); n += l; p += l;
    if (*p == '.') p++;
  }
  out[n++] = 0; out[n++] = 0; out[n++] = 1; out[n++] = 0; out[n++] = 1;
  for (uint16_t i = 0; i < count; ++i) {
    out[n++] = 0xC0; out[n++] = (uint8_t)qStart;  // pointer to the question name
    out[n++] = 0; out[n++] = 1;                    // A
    out[n++] = 0; out[n++] = 1;                    // IN
    const uint32_t t = ttls[i];
    out[n++] = (uint8_t)(t >> 24); out[n++] = (uint8_t)(t >> 16); out[n++] = (uint8_t)(t >> 8); out[n++] = (uint8_t)t;
    out[n++] = 0; out[n++] = 4;
    out[n++] = 10; out[n++] = 0; out[n++] = 0; out[n++] = (uint8_t)(i + 1);
  }
  return n;
}

static void testLifetimeIsSmallestCappedTtl() {
  uint8_t r[320];
  const uint32_t ttls[] = {120, 45, 600};
  size_t n = buildReply(r, "maps.example.com", 1, 0, 0x00, ttls, 3);
  assert(dnsCacheReplyLifetime(r, n) == 45);
  const uint32_t big[] = {3600};
  n = buildReply(r, "maps.example.com", 1, 0, 0x00, big, 1);
  assert(dnsCacheReplyLifetime(r, n) == DNS_CACHE_TTL_MAX_S);  // capped
}

static void testUncacheableReplies() {
  uint8_t r[320];
  const uint32_t ttl[] = {60};
  size_t n = buildReply(r, "a.example.com", 1, 3, 0x00, ttl, 1);       // NXDOMAIN
  assert(dnsCacheReplyLifetime(r, n) == 0);
  n = buildReply(r, "a.example.com", 1, 0, 0x02, ttl, 1);              // TC set
  assert(dnsCacheReplyLifetime(r, n) == 0);
  const uint32_t zero[] = {0};
  n = buildReply(r, "a.example.com", 1, 0, 0x00, zero, 1);             // TTL 0
  assert(dnsCacheReplyLifetime(r, n) == 0);
  n = buildReply(r, "a.example.com", 1, 0, 0x00, ttl, 0);              // no answers
  assert(dnsCacheReplyLifetime(r, n) == 0);
  n = buildReply(r, "a.example.com", 1, 0, 0x00, ttl, 1);
  r[2] &= (uint8_t)~0x80;                                              // a query, not a reply
  assert(dnsCacheReplyLifetime(r, n) == 0);
  assert(dnsCacheReplyLifetime(r, 13) == 0);                           // truncated
}

static void testStoreLookupAndClientId() {
  DnsCache c = {};
  uint8_t r[320], out[320];
  const uint32_t ttl[] = {60};
  const size_t n = buildReply(r, "maps.example.com", 0x1111, 0, 0x00, ttl, 1);
  assert(dnsCacheStore(c, "maps.example.com", 1, r, n, 1000));
  const int slot = dnsCacheLookup(c, "maps.example.com", 1, 2000);
  assert(slot >= 0);
  const size_t m = dnsCacheCopyFor(c, slot, 0x2222, out, sizeof(out));
  assert(m == n && out[0] == 0x22 && out[1] == 0x22);
  assert(memcmp(out + 2, r + 2, n - 2) == 0);      // only the ID differs
  assert(c.hits == 1);
  // Different type misses.
  assert(dnsCacheLookup(c, "maps.example.com", 28, 2000) < 0);
}

static void testExpiry() {
  DnsCache c = {};
  uint8_t r[320];
  const uint32_t ttl[] = {10};
  const size_t n = buildReply(r, "short.example.com", 1, 0, 0x00, ttl, 1);
  assert(dnsCacheStore(c, "short.example.com", 1, r, n, 0));
  assert(dnsCacheLookup(c, "short.example.com", 1, 9999) >= 0);
  assert(dnsCacheLookup(c, "short.example.com", 1, 10000) < 0);  // expired at exactly the lifetime
  assert(dnsCacheEntries(c) == 0);
}

// Same key replaces; a full cache evicts expired entries before live ones.
static void testReplaceAndEvictionOrder() {
  DnsCache c = {};
  uint8_t r[320];
  const uint32_t ttl[] = {300};
  size_t n = buildReply(r, "keep.example.com", 1, 0, 0x00, ttl, 1);
  assert(dnsCacheStore(c, "keep.example.com", 1, r, n, 0));
  assert(dnsCacheStore(c, "keep.example.com", 1, r, n, 5));   // replace, not a second entry
  assert(dnsCacheEntries(c) == 1);
  const uint32_t shortTtl[] = {1};
  n = buildReply(r, "expired.example.com", 2, 0, 0x00, shortTtl, 1);
  assert(dnsCacheStore(c, "expired.example.com", 1, r, n, 0));
  for (uint16_t i = 0; i < DNS_CACHE_CAPACITY - 2; ++i) {
    char name[32];
    snprintf(name, sizeof(name), "h%u.example.com", (unsigned)i);
    n = buildReply(r, name, 3, 0, 0x00, ttl, 1);
    assert(dnsCacheStore(c, name, 1, r, n, 2000));
  }
  assert(dnsCacheEntries(c) == DNS_CACHE_CAPACITY);
  // At t=5000 the 1 s entry is expired; storing a new name reuses it, keeping the live ones.
  n = buildReply(r, "new.example.com", 4, 0, 0x00, ttl, 1);
  assert(dnsCacheStore(c, "new.example.com", 1, r, n, 5000));
  assert(dnsCacheLookup(c, "keep.example.com", 1, 5000) >= 0);
  assert(dnsCacheLookup(c, "new.example.com", 1, 5000) >= 0);
  assert(c.evicted == 0);
}

static void testFlush() {
  DnsCache c = {};
  uint8_t r[320];
  const uint32_t ttl[] = {60};
  const size_t n = buildReply(r, "maps.example.com", 1, 0, 0x00, ttl, 1);
  assert(dnsCacheStore(c, "maps.example.com", 1, r, n, 0));
  dnsCacheFlush(c);
  assert(dnsCacheLookup(c, "maps.example.com", 1, 1) < 0);
}

int main() {
  testLifetimeIsSmallestCappedTtl();
  testUncacheableReplies();
  testStoreLookupAndClientId();
  testExpiry();
  testReplaceAndEvictionOrder();
  testFlush();
  std::puts("PASS: DNS reply cache (TTL, cacheability, ID rewrite, expiry, replace/evict, flush)");
  return 0;
}
