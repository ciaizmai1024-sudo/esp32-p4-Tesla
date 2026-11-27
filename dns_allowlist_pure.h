#pragma once
// Pure DNS allowlist policy and wire helpers for the AP-side filter (no Arduino,
// no lwIP). Rules are kept as one newline-separated text blob so they can be
// stored in NVS as-is and matched without allocation.
//
// Semantics (dnsmasq-like, as in the upstream reference project):
//   "example.com"    matches example.com only (exact)
//   "*.example.com"  matches subdomains at any depth, not example.com itself
// Only names that match an allowlist rule are resolved; everything else gets NXDOMAIN.
// This is DNS-only enforcement: direct IP connections and DoH are NOT covered.

#include <stdint.h>
#include <stddef.h>
#include <string.h>

static constexpr size_t DNS_ALLOW_MAX_RULES = 64;
static constexpr size_t DNS_ALLOW_NAME_MAX = 253;
static constexpr size_t DNS_ALLOW_LABEL_MAX = 63;
static constexpr size_t DNS_ALLOW_TEXT_MAX = 2048;   // stored list, excluding NUL

// Navigation domains the car needs for maps and routing (default allowlist).
static const char DNS_ALLOW_NAV_DEFAULT[] =
    "nav-prd-maps.tesla.cn\n"
    "api.map.baidu.com\n"
    "lc.map.baidu.com\n"
    "newvector.map.baidu.com\n"
    "newclient.map.baidu.com\n"
    "mapapip0.bdimg.com\n"
    "automap0.bdimg.com\n"
    "baidunavi.cdn.bcebos.com\n"
    "enlargeroad-view.su.bcebos.com\n"
    "route.map.baidu.com\n"
    "tracknavi.baidu.com\n"
    "lbsnavi.cdn.bcebos.com\n"
    "itsmap3.baidu.com\n"
    "app.navi.baidu.com";

// Connectivity-check domains. Added on request so the car does not mark the hotspot
// as having no internet; not part of the default allowlist.
static const char DNS_ALLOW_CONNCHECK[] =
    "www.tesla.cn\n"
    "tesla.cn\n"
    "www.tesla.com\n"
    "tesla.com\n"
    "connman.vn.cloud.tesla.cn";

// Lowercase ASCII and drop one trailing dot. Returns the normalized length, or 0 if the
// input is empty, too long for `cap`, or contains bytes outside [A-Za-z0-9.-*].
static inline size_t dnsAllowNormalizePure(const char *in, size_t len, char *out, size_t cap) {
  if (!in || !out || cap == 0) return 0;
  while (len > 0 && (in[len - 1] == '.')) --len;  // trailing dots
  if (len == 0 || len + 1 > cap) return 0;
  for (size_t i = 0; i < len; ++i) {
    char c = in[i];
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '*';
    if (!ok) return 0;
    out[i] = c;
  }
  out[len] = '\0';
  return len;
}

// A rule is "name" or "*.name". The name needs at least two labels (so a bare TLD
// such as "com" cannot be allowed by accident), each label 1..63 chars of [a-z0-9-]
// without a leading/trailing hyphen, total length <= 253.
static inline bool dnsAllowRuleValidPure(const char *rule, size_t len) {
  if (!rule || len == 0 || len > DNS_ALLOW_NAME_MAX) return false;
  size_t start = 0;
  if (len > 2 && rule[0] == '*' && rule[1] == '.') start = 2;
  const char *name = rule + start;
  const size_t n = len - start;
  if (n == 0 || rule[0] == '.' ) return false;
  size_t labels = 0;
  size_t labelStart = 0;
  for (size_t i = 0; i <= n; ++i) {
    if (i == n || name[i] == '.') {
      const size_t l = i - labelStart;
      if (l == 0 || l > DNS_ALLOW_LABEL_MAX) return false;
      if (name[labelStart] == '-' || name[i - 1] == '-') return false;
      ++labels;
      labelStart = i + 1;
      continue;
    }
    const char c = name[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return labels >= 2;
}

// Parses user text (any of newline, CR, comma, semicolon, space, tab as separators) into
// the canonical list: normalized, validated, de-duplicated, one rule per line, no trailing
// newline. Reports how many entries were kept and how many were rejected. Returns false
// only if the output buffer is too small or the rule count exceeds DNS_ALLOW_MAX_RULES.
static inline bool dnsAllowCanonicalizePure(const char *in, size_t inLen, char *out, size_t outCap,
                                            size_t *outLen, size_t *ruleCount, size_t *rejected) {
  if (outLen) *outLen = 0;
  if (ruleCount) *ruleCount = 0;
  if (rejected) *rejected = 0;
  if (!out || outCap == 0) return false;
  out[0] = '\0';
  size_t used = 0;
  size_t count = 0;
  size_t bad = 0;
  char token[DNS_ALLOW_NAME_MAX + 2];
  char norm[DNS_ALLOW_NAME_MAX + 2];
  size_t t = 0;
  bool overlong = false;
  for (size_t i = 0; i <= inLen; ++i) {
    const char c = (i < inLen) ? in[i] : '\n';
    const bool sep = (c == '\n' || c == '\r' || c == ',' || c == ';' || c == ' ' || c == '\t');
    if (!sep) {
      if (t < sizeof(token) - 1) token[t++] = c;
      else overlong = true;  // keep scanning to the separator, count the token once
      continue;
    }
    if (t == 0 && !overlong) continue;
    if (overlong) { bad++; t = 0; overlong = false; continue; }
    const size_t nl = dnsAllowNormalizePure(token, t, norm, sizeof(norm));
    t = 0;
    if (nl == 0 || !dnsAllowRuleValidPure(norm, nl)) { bad++; continue; }
    // de-duplicate
    bool dup = false;
    size_t pos = 0;
    while (pos < used) {
      const char *e = out + pos;
      const char *eol = strchr(e, '\n');
      const size_t el = eol ? (size_t)(eol - e) : strlen(e);
      if (el == nl && memcmp(e, norm, nl) == 0) { dup = true; break; }
      pos += el + 1;
    }
    if (dup) continue;
    if (count >= DNS_ALLOW_MAX_RULES) return false;
    const size_t need = nl + (used > 0 ? 1 : 0);
    if (used + need + 1 > outCap) return false;
    if (used > 0) out[used++] = '\n';
    memcpy(out + used, norm, nl);
    used += nl;
    out[used] = '\0';
    ++count;
  }
  if (outLen) *outLen = used;
  if (ruleCount) *ruleCount = count;
  if (rejected) *rejected = bad;
  return true;
}

// True if `domain` (already normalized, lowercase, no trailing dot) matches any rule.
static inline bool dnsAllowMatchPure(const char *list, const char *domain) {
  if (!list || !domain || domain[0] == '\0') return false;
  const size_t dl = strlen(domain);
  const char *p = list;
  while (*p) {
    const char *nl = strchr(p, '\n');
    const size_t rl = nl ? (size_t)(nl - p) : strlen(p);
    if (rl >= 3 && p[0] == '*' && p[1] == '.') {
      const char *suffix = p + 1;          // ".example.com"
      const size_t sl = rl - 1;
      if (dl > sl && memcmp(domain + dl - sl, suffix, sl) == 0) return true;
    } else if (rl == dl && memcmp(p, domain, dl) == 0) {
      return true;
    }
    if (!nl) break;
    p = nl + 1;
  }
  return false;
}

// Decision for one query name: allowed when the filter is off, or when the name matches.
static inline bool dnsAllowDecisionPure(bool enabled, const char *list, const char *domain) {
  if (!enabled) return true;
  return dnsAllowMatchPure(list, domain);
}

// Parses the first question of a standard query. Compression pointers are rejected
// (queries do not use them). Writes the lowercase dotted name, the QTYPE and the
// offset just past the question. Returns false for anything malformed or unsupported.
static inline bool dnsAllowParseQuestionPure(const uint8_t *pkt, size_t len, char *name, size_t nameCap,
                                             uint16_t *qtype, size_t *questionEnd) {
  if (!pkt || len < 12 || !name || nameCap == 0) return false;
  const uint16_t flags = (uint16_t)((pkt[2] << 8) | pkt[3]);
  if (flags & 0x8000) return false;           // QR set: not a query
  if (((flags >> 11) & 0x0F) != 0) return false;  // only standard queries
  const uint16_t qd = (uint16_t)((pkt[4] << 8) | pkt[5]);
  if (qd < 1) return false;
  size_t off = 12;
  size_t n = 0;
  while (true) {
    if (off >= len) return false;
    const uint8_t l = pkt[off];
    if (l & 0xC0) return false;               // compression or extended label: unsupported
    off++;
    if (l == 0) break;
    if (l > DNS_ALLOW_LABEL_MAX || off + l > len) return false;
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
  if (n == 0 || n > DNS_ALLOW_NAME_MAX) return false;
  if (off + 4 > len) return false;
  if (qtype) *qtype = (uint16_t)((pkt[off] << 8) | pkt[off + 1]);
  off += 4;
  if (questionEnd) *questionEnd = off;
  return true;
}

// Builds a response that echoes header and first question with the given RCODE and no
// answers. Returns the response length, or 0 if `cap` is too small.
static inline size_t dnsAllowBuildRcodePure(const uint8_t *query, size_t qlen, size_t questionEnd,
                                            uint8_t rcode, uint8_t *out, size_t cap) {
  if (!query || !out || qlen < 12 || questionEnd < 12 || questionEnd > qlen) return 0;
  const size_t n = questionEnd;
  if (cap < n) return 0;
  memcpy(out, query, n);
  const uint8_t opHi = (uint8_t)(query[2] & 0x79);   // keep opcode and RD, clear AA/TC/RA/Z
  out[2] = (uint8_t)(0x80 | opHi);                    // QR=1
  out[3] = (uint8_t)(0x80 | (rcode & 0x0F));          // RA=1 + RCODE
  out[6] = out[7] = out[8] = out[9] = out[10] = out[11] = 0;  // ANCOUNT/NSCOUNT/ARCOUNT
  return n;
}
