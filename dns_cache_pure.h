#pragma once
#include <stdint.h>
#include <string.h>

// Bounded reply cache for the DNS forwarder (P0-07, pure logic).
//
// Only successful, untruncated replies with at least one answer are cached. The
// lifetime is the smallest answer TTL, capped at DNS_CACHE_TTL_MAX_S. Entries
// are keyed by lowercase name and type. Cached bytes are returned with the
// client's transaction ID; the TTL fields are not decremented, so a client may
// hold an address for up to the capped lifetime past the upstream TTL.
// The allowlist decision happens before any lookup, so blocked names are never
// served from this cache.
#ifndef DNS_CACHE_CAPACITY
#define DNS_CACHE_CAPACITY 24
#endif
#ifndef DNS_CACHE_REPLY_MAX
#define DNS_CACHE_REPLY_MAX 320
#endif
#ifndef DNS_CACHE_NAME_MAX
#define DNS_CACHE_NAME_MAX 253
#endif
static constexpr uint32_t DNS_CACHE_TTL_MAX_S = 300;

struct DnsCacheEntry {
  bool used;
  uint16_t qtype;
  uint16_t len;
  uint32_t expireMs;
  uint32_t insertSeq;
  char qname[DNS_CACHE_NAME_MAX + 1];
  uint8_t reply[DNS_CACHE_REPLY_MAX];
};

struct DnsCache {
  DnsCacheEntry e[DNS_CACHE_CAPACITY];
  uint32_t seq = 0;
  uint32_t hits = 0;
  uint32_t misses = 0;
  uint32_t stored = 0;
  uint32_t evicted = 0;
};

// Skips one (possibly compressed) name. Returns false on malformed input.
static inline bool dnsCacheSkipName(const uint8_t *p, size_t len, size_t &off) {
  while (true) {
    if (off >= len) return false;
    const uint8_t l = p[off];
    if ((l & 0xC0) == 0xC0) {  // compression pointer ends the name
      if (off + 2 > len) return false;
      off += 2;
      return true;
    }
    if (l & 0xC0) return false;  // extended label types are not used
    off++;
    if (l == 0) return true;
    if (off + l > len) return false;
    off += l;
  }
}

// Returns the cache lifetime in seconds for a reply, or 0 when it must not be cached.
static inline uint32_t dnsCacheReplyLifetime(const uint8_t *r, size_t len) {
  if (!r || len < 12) return 0;
  if (!(r[2] & 0x80)) return 0;          // must be a reply
  if (r[2] & 0x02) return 0;             // TC: truncated, the client must retry over TCP
  if ((r[3] & 0x0F) != 0) return 0;      // only NOERROR is cached
  const uint16_t qd = (uint16_t)((r[4] << 8) | r[5]);
  const uint16_t an = (uint16_t)((r[6] << 8) | r[7]);
  if (qd < 1 || an < 1) return 0;
  size_t off = 12;
  for (uint16_t i = 0; i < qd; ++i) {
    if (!dnsCacheSkipName(r, len, off)) return 0;
    if (off + 4 > len) return 0;
    off += 4;
  }
  uint32_t minTtl = 0xFFFFFFFFu;
  for (uint16_t i = 0; i < an; ++i) {
    if (!dnsCacheSkipName(r, len, off)) return 0;
    if (off + 10 > len) return 0;
    const uint32_t ttl = ((uint32_t)r[off + 4] << 24) | ((uint32_t)r[off + 5] << 16) |
                         ((uint32_t)r[off + 6] << 8) | (uint32_t)r[off + 7];
    const uint16_t rdlen = (uint16_t)((r[off + 8] << 8) | r[off + 9]);
    off += 10;
    if (off + rdlen > len) return 0;
    off += rdlen;
    if (ttl < minTtl) minTtl = ttl;
  }
  if (minTtl == 0 || minTtl == 0xFFFFFFFFu) return 0;
  return minTtl > DNS_CACHE_TTL_MAX_S ? DNS_CACHE_TTL_MAX_S : minTtl;
}

static inline void dnsCacheFlush(DnsCache &c) {
  for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i) c.e[i].used = false;
}

// Returns the slot of a live entry, or -1. Expired entries are dropped here.
static inline int dnsCacheLookup(DnsCache &c, const char *qname, uint16_t qtype, uint32_t nowMs) {
  for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i) {
    DnsCacheEntry &e = c.e[i];
    if (!e.used || e.qtype != qtype || strcmp(e.qname, qname) != 0) continue;
    if ((int32_t)(nowMs - e.expireMs) >= 0) {
      e.used = false;
      break;
    }
    c.hits++;
    return i;
  }
  c.misses++;
  return -1;
}

// Copies a cached reply with the client's transaction ID. Returns the length, or 0.
static inline size_t dnsCacheCopyFor(const DnsCache &c, int slot, uint16_t clientId, uint8_t *out, size_t cap) {
  if (slot < 0 || slot >= DNS_CACHE_CAPACITY || !c.e[slot].used) return 0;
  const DnsCacheEntry &e = c.e[slot];
  if (e.len > cap || e.len < 12) return 0;
  memcpy(out, e.reply, e.len);
  out[0] = (uint8_t)(clientId >> 8);
  out[1] = (uint8_t)(clientId & 0xFF);
  return e.len;
}

// Stores a validated upstream reply. Evicts expired entries first, then the oldest.
static inline bool dnsCacheStore(DnsCache &c, const char *qname, uint16_t qtype,
                                 const uint8_t *reply, size_t len, uint32_t nowMs) {
  if (!qname || strlen(qname) > DNS_CACHE_NAME_MAX || len > DNS_CACHE_REPLY_MAX) return false;
  const uint32_t lifetime = dnsCacheReplyLifetime(reply, len);
  if (lifetime == 0) return false;
  int slot = -1;
  // Replace an existing entry for the same key first.
  for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i)
    if (c.e[i].used && c.e[i].qtype == qtype && strcmp(c.e[i].qname, qname) == 0) { slot = i; break; }
  if (slot < 0)
    for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i)
      if (!c.e[i].used) { slot = i; break; }
  if (slot < 0)
    for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i)
      if ((int32_t)(nowMs - c.e[i].expireMs) >= 0) { slot = i; break; }
  if (slot < 0) {
    slot = 0;
    for (uint8_t i = 1; i < DNS_CACHE_CAPACITY; ++i)
      if (c.e[i].insertSeq < c.e[slot].insertSeq) slot = i;
    c.evicted++;
  }
  DnsCacheEntry &e = c.e[slot];
  e.used = true;
  e.qtype = qtype;
  e.len = (uint16_t)len;
  e.expireMs = nowMs + lifetime * 1000u;
  e.insertSeq = ++c.seq;
  strncpy(e.qname, qname, DNS_CACHE_NAME_MAX);
  e.qname[DNS_CACHE_NAME_MAX] = '\0';
  memcpy(e.reply, reply, len);
  c.stored++;
  return true;
}

static inline uint8_t dnsCacheEntries(const DnsCache &c) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < DNS_CACHE_CAPACITY; ++i) n += c.e[i].used ? 1 : 0;
  return n;
}
