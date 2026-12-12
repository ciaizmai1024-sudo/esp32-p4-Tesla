#pragma once
#include <stdint.h>
#include <string.h>

// Pending-query table for the DNS forwarder (P0-08, pure logic).
//
// One upstream socket serves every in-flight query. Each forwarded query gets a
// fresh random transaction ID (caller supplies it, normally from esp_random()).
// A response is accepted only when its ID, its source (checked by the caller),
// and its question (name and type, lowercase as parsed) all match a pending entry.
// Entries that outlive their deadline are answered with SERVFAIL by the caller.
#ifndef DNS_TX_CAPACITY
#define DNS_TX_CAPACITY 16
#endif
#ifndef DNS_TX_NAME_MAX
#define DNS_TX_NAME_MAX 253
#endif

struct DnsTxEntry {
  bool used;
  uint16_t txid;        // ID sent upstream
  uint16_t clientId;    // ID the AP client used; restored on the reply
  uint16_t qtype;
  uint16_t clientPort;
  uint32_t clientAddr;  // IPv4, network byte order as stored by the caller
  uint32_t deadlineMs;
  uint32_t startedMs;
  uint32_t diagSeq;
  char qname[DNS_TX_NAME_MAX + 1];
};

struct DnsTxTable {
  DnsTxEntry e[DNS_TX_CAPACITY];
  uint32_t full = 0;       // queries not forwarded because the table was full
  uint32_t mismatched = 0; // responses whose ID matched but whose question did not
  uint32_t timeouts = 0;   // entries expired without a reply
};

static inline bool dnsTxTxidInUse(const DnsTxTable &t, uint16_t txid) {
  for (uint8_t i = 0; i < DNS_TX_CAPACITY; ++i)
    if (t.e[i].used && t.e[i].txid == txid) return true;
  return false;
}

// Allocates a pending entry. Returns the slot, or -1 when full or the name is too long.
// A colliding candidate ID is advanced until it is unique among pending entries.
static inline int dnsTxAllocate(DnsTxTable &t, uint32_t clientAddr, uint16_t clientPort, uint16_t clientId,
                                const char *qname, uint16_t qtype, uint16_t candidateTxid, uint32_t deadlineMs,
                                uint32_t startedMs = 0, uint32_t diagSeq = 0) {
  if (!qname || strlen(qname) > DNS_TX_NAME_MAX) return -1;
  int slot = -1;
  for (uint8_t i = 0; i < DNS_TX_CAPACITY; ++i)
    if (!t.e[i].used) { slot = i; break; }
  if (slot < 0) {
    t.full++;
    return -1;
  }
  uint16_t txid = candidateTxid;
  for (uint8_t guard = 0; guard < DNS_TX_CAPACITY && dnsTxTxidInUse(t, txid); ++guard) txid++;
  if (dnsTxTxidInUse(t, txid)) return -1;  // unreachable with capacity below 65536
  DnsTxEntry &e = t.e[slot];
  e.used = true;
  e.txid = txid;
  e.clientId = clientId;
  e.qtype = qtype;
  e.clientPort = clientPort;
  e.clientAddr = clientAddr;
  e.deadlineMs = deadlineMs;
  e.startedMs = startedMs;
  e.diagSeq = diagSeq;
  strncpy(e.qname, qname, DNS_TX_NAME_MAX);
  e.qname[DNS_TX_NAME_MAX] = '\0';
  return slot;
}

// Encode the allocated ID, not the original (possibly colliding) candidate.
static inline void dnsTxWriteWireId(const DnsTxEntry &e, uint8_t *wire) {
  wire[0] = (uint8_t)(e.txid >> 8);
  wire[1] = (uint8_t)e.txid;
}

// Finds the entry for a reply. Returns the slot, or -1 when no entry matches the
// ID and question. An ID match with a different question is counted as mismatched.
static inline int dnsTxFindReply(DnsTxTable &t, uint16_t txid, const char *qname, uint16_t qtype) {
  int idHit = -1;
  for (uint8_t i = 0; i < DNS_TX_CAPACITY; ++i) {
    if (!t.e[i].used || t.e[i].txid != txid) continue;
    idHit = i;
    if (t.e[i].qtype == qtype && qname && strcmp(t.e[i].qname, qname) == 0) return i;
  }
  if (idHit >= 0) t.mismatched++;
  return -1;
}

static inline void dnsTxRelease(DnsTxTable &t, int slot) {
  if (slot >= 0 && slot < DNS_TX_CAPACITY) t.e[slot].used = false;
}

// Returns one expired slot (oldest deadline first) or -1. The caller answers
// SERVFAIL, releases the slot, and calls again until -1.
static inline int dnsTxNextExpired(DnsTxTable &t, uint32_t nowMs) {
  int best = -1;
  for (uint8_t i = 0; i < DNS_TX_CAPACITY; ++i) {
    if (!t.e[i].used) continue;
    if ((int32_t)(nowMs - t.e[i].deadlineMs) < 0) continue;
    if (best < 0 || (int32_t)(t.e[i].deadlineMs - t.e[best].deadlineMs) < 0) best = i;
  }
  if (best >= 0) t.timeouts++;
  return best;
}

static inline uint8_t dnsTxInFlight(const DnsTxTable &t) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < DNS_TX_CAPACITY; ++i) n += t.e[i].used ? 1 : 0;
  return n;
}

// Builds a SERVFAIL reply for a pending entry whose upstream answer never came.
// The question is rebuilt from the stored lowercase name and type. Returns the length, or 0.
static inline size_t dnsTxBuildServfail(uint16_t id, const char *qname, uint16_t qtype,
                                        uint8_t *out, size_t cap) {
  if (!qname || !out || cap < 12) return 0;
  out[0] = (uint8_t)(id >> 8);
  out[1] = (uint8_t)(id & 0xFF);
  out[2] = 0x81;   // QR=1, RD=1
  out[3] = 0x82;   // RA=1, RCODE=2 (SERVFAIL)
  out[4] = 0; out[5] = 1;
  out[6] = 0; out[7] = 0; out[8] = 0; out[9] = 0; out[10] = 0; out[11] = 0;
  size_t n = 12;
  const char *p = qname;
  while (*p) {
    const char *dot = strchr(p, '.');
    const size_t l = dot ? (size_t)(dot - p) : strlen(p);
    if (l == 0 || l > 63 || n + 1 + l >= cap) return 0;
    out[n++] = (uint8_t)l;
    memcpy(out + n, p, l);
    n += l;
    p += l;
    if (*p == '.') p++;
  }
  if (n + 5 > cap) return 0;
  out[n++] = 0;
  out[n++] = (uint8_t)(qtype >> 8);
  out[n++] = (uint8_t)(qtype & 0xFF);
  out[n++] = 0; out[n++] = 1;  // class IN
  return n;
}

// Parses the first question of an upstream reply (QR must be set). Returns false
// for anything malformed, compressed or without a question.
static inline bool dnsTxParseReplyQuestion(const uint8_t *pkt, size_t len, char *name, size_t nameCap,
                                           uint16_t *qtype) {
  if (!pkt || len < 12 || !name || nameCap == 0 || !qtype) return false;
  if (!(pkt[2] & 0x80)) return false;                   // QR must be set
  if (((pkt[2] >> 3) & 0x0F) != 0) return false;        // standard query only
  if (((uint16_t)(pkt[4] << 8) | pkt[5]) < 1) return false;
  size_t off = 12, n = 0;
  while (true) {
    if (off >= len) return false;
    const uint8_t l = pkt[off];
    if (l & 0xC0) return false;                          // compression unsupported here
    off++;
    if (l == 0) break;
    if (l > 63 || off + l > len) return false;
    if (n != 0) { if (n + 1 >= nameCap) return false; name[n++] = '.'; }
    if (n + l >= nameCap) return false;
    for (uint8_t i = 0; i < l; ++i) {
      uint8_t c = pkt[off + i];
      if (c >= 'A' && c <= 'Z') c = (uint8_t)(c - 'A' + 'a');
      name[n++] = (char)c;
    }
    off += l;
  }
  name[n] = '\0';
  if (n == 0 || off + 4 > len) return false;
  *qtype = (uint16_t)((pkt[off] << 8) | pkt[off + 1]);
  return true;
}
