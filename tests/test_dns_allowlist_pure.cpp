// Host test for dns_allowlist_pure.h (no hardware).
// Build: g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I. tests/test_dns_allowlist_pure.cpp
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../dns_allowlist_pure.h"

static int g_checks = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static std::string canon(const char *in, size_t *count = nullptr, size_t *rejected = nullptr) {
  char out[DNS_ALLOW_TEXT_MAX + 1];
  size_t len = 0, c = 0, r = 0;
  bool ok = dnsAllowCanonicalizePure(in, std::strlen(in), out, sizeof(out), &len, &c, &r);
  if (!ok) return "<<fail>>";
  if (count) *count = c;
  if (rejected) *rejected = r;
  return std::string(out, len);
}

// Builds a standard A-record query for `name` (labels, no compression).
static std::vector<uint8_t> make_query(const std::string &name, uint16_t qtype = 1, uint16_t id = 0x1234) {
  std::vector<uint8_t> q = {(uint8_t)(id >> 8), (uint8_t)id, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0};
  size_t s = 0;
  while (s <= name.size()) {
    size_t e = name.find('.', s);
    if (e == std::string::npos) e = name.size();
    size_t l = e - s;
    q.push_back((uint8_t)l);
    for (size_t i = s; i < e; ++i) q.push_back((uint8_t)name[i]);
    if (e >= name.size()) break;
    s = e + 1;
  }
  q.push_back(0);
  q.push_back((uint8_t)(qtype >> 8)); q.push_back((uint8_t)qtype);
  q.push_back(0); q.push_back(1);
  return q;
}

int main() {
  // ---- normalize ----
  char buf[300];
  CHECK(dnsAllowNormalizePure("WWW.Tesla.CN.", sizeof("WWW.Tesla.CN.") - 1, buf, sizeof(buf)) == 12);
  CHECK(std::strcmp(buf, "www.tesla.cn") == 0);
  CHECK(dnsAllowNormalizePure("", sizeof("") - 1, buf, sizeof(buf)) == 0);
  CHECK(dnsAllowNormalizePure("a_b.com", sizeof("a_b.com") - 1, buf, sizeof(buf)) == 0);     // underscore not allowed
  CHECK(dnsAllowNormalizePure("a.com", sizeof("a.com") - 1, buf, 3) == 0);                 // output too small

  // ---- rule validation ----
  CHECK(dnsAllowRuleValidPure("tesla.cn", sizeof("tesla.cn") - 1));
  CHECK(dnsAllowRuleValidPure("*.tesla.cn", sizeof("*.tesla.cn") - 1));
  CHECK(dnsAllowRuleValidPure("a-b.c-d.example", sizeof("a-b.c-d.example") - 1));
  CHECK(!dnsAllowRuleValidPure("com", sizeof("com") - 1));              // single label
  CHECK(!dnsAllowRuleValidPure("*.com", sizeof("*.com") - 1));            // wildcard on a single label
  CHECK(!dnsAllowRuleValidPure("-a.com", sizeof("-a.com") - 1));
  CHECK(!dnsAllowRuleValidPure("a-.com", sizeof("a-.com") - 1));
  CHECK(!dnsAllowRuleValidPure("a..com", sizeof("a..com") - 1));
  CHECK(!dnsAllowRuleValidPure("*tesla.com", sizeof("*tesla.com") - 1));
  CHECK(!dnsAllowRuleValidPure("*.", sizeof("*.") - 1));
  CHECK(!dnsAllowRuleValidPure(".tesla.com", sizeof(".tesla.com") - 1));
  CHECK(!dnsAllowRuleValidPure("a_b.com", sizeof("a_b.com") - 1));
  std::string longLabel(64, 'a'); longLabel += ".com";
  CHECK(!dnsAllowRuleValidPure(longLabel.c_str(), longLabel.size()));
  std::string longName;
  for (int i = 0; i < 5; ++i) longName += std::string(60, 'b') + ".";
  longName += "com";                                      // > 253 bytes
  CHECK(!dnsAllowRuleValidPure(longName.c_str(), longName.size()));

  // ---- canonicalize ----
  size_t count = 0, rejected = 0;
  std::string nav = canon(DNS_ALLOW_NAV_DEFAULT, &count, &rejected);
  CHECK(count == 14 && rejected == 0);
  CHECK(nav.find("nav-prd-maps.tesla.cn") == 0);
  CHECK(nav.find('\n') != std::string::npos && nav.back() != '\n');

  std::string mixed = canon(" Tesla.CN ,www.tesla.cn;;com\tbad_name\r\n tesla.cn. *.example.org ", &count, &rejected);
  CHECK(count == 3);            // tesla.cn (dedupe), www.tesla.cn, *.example.org
  CHECK(rejected == 2);         // "com", "bad_name" (tesla.cn duplicate is not rejected)
  CHECK(mixed == "tesla.cn\nwww.tesla.cn\n*.example.org");

  std::string over;
  for (int i = 0; i < 65; ++i) { over += "h" + std::to_string(i) + ".example.com\n"; }
  CHECK(canon(over.c_str()) == "<<fail>>");             // more than 64 rules

  std::string overlong(300, 'x'); overlong += ".com";
  size_t rj = 0;
  std::string ol = canon(("ok.com " + overlong).c_str(), &count, &rj);
  CHECK(count == 1 && rj == 1);                         // overlong token counted once

  char tiny[8];
  size_t tl = 0;
  CHECK(!dnsAllowCanonicalizePure("aaaa.example.com\nbbbb.example.com", 33, tiny, sizeof(tiny), &tl, &count, &rejected));

  // ---- matching ----
  const char *L = nav.c_str();
  CHECK(dnsAllowMatchPure(L, "nav-prd-maps.tesla.cn"));
  CHECK(dnsAllowMatchPure(L, "api.map.baidu.com"));
  CHECK(!dnsAllowMatchPure(L, "map.baidu.com"));          // exact rule, no apex/parent match
  CHECK(!dnsAllowMatchPure(L, "tesla.cn"));
  CHECK(!dnsAllowMatchPure(L, "evil.com"));
  CHECK(!dnsAllowMatchPure(L, "xapi.map.baidu.com.evil.com"));

  const char *W = "*.example.org";
  CHECK(dnsAllowMatchPure(W, "a.example.org"));
  CHECK(dnsAllowMatchPure(W, "a.b.c.example.org"));
  CHECK(!dnsAllowMatchPure(W, "example.org"));            // wildcard excludes apex
  CHECK(!dnsAllowMatchPure(W, "badexample.org"));         // label boundary
  CHECK(!dnsAllowMatchPure(W, "example.org.evil.com"));

  const char *C = "tesla.cn";
  CHECK(dnsAllowMatchPure(C, "tesla.cn"));
  CHECK(!dnsAllowMatchPure(C, "www.tesla.cn"));           // exact rule only
  CHECK(!dnsAllowMatchPure(C, "xtesla.cn"));

  CHECK(!dnsAllowMatchPure("", "tesla.cn"));
  CHECK(!dnsAllowMatchPure(L, ""));

  // ---- decision ----
  CHECK(dnsAllowDecisionPure(false, "", "evil.com"));     // filter off: everything passes
  CHECK(!dnsAllowDecisionPure(true, "", "tesla.cn"));     // empty allowlist blocks all
  CHECK(dnsAllowDecisionPure(true, L, "api.map.baidu.com"));
  CHECK(!dnsAllowDecisionPure(true, L, "ota.vn.cloud.tesla.cn"));
  std::string conn = canon(DNS_ALLOW_CONNCHECK, &count, &rejected);
  CHECK(count == 5 && rejected == 0);
  CHECK(dnsAllowDecisionPure(true, conn.c_str(), "connman.vn.cloud.tesla.cn"));

  // ---- question parsing ----
  char name[300];
  uint16_t qt = 0;
  size_t qe = 0;
  auto q = make_query("WWW.Tesla.cn", 28);
  CHECK(dnsAllowParseQuestionPure(q.data(), q.size(), name, sizeof(name), &qt, &qe));
  CHECK(std::strcmp(name, "www.tesla.cn") == 0 && qt == 28 && qe == q.size());

  auto bad = make_query("a.com");
  bad[2] |= 0x80;                                          // QR set
  CHECK(!dnsAllowParseQuestionPure(bad.data(), bad.size(), name, sizeof(name), &qt, &qe));
  bad = make_query("a.com");
  bad[2] = 0x09;                                           // opcode 1 (IQUERY)
  CHECK(!dnsAllowParseQuestionPure(bad.data(), bad.size(), name, sizeof(name), &qt, &qe));
  bad = make_query("a.com");
  bad[12] = 0xC0; bad[13] = 0x0C;                          // compression pointer in question
  CHECK(!dnsAllowParseQuestionPure(bad.data(), bad.size(), name, sizeof(name), &qt, &qe));
  bad = make_query("a.com");
  bad.resize(bad.size() - 3);                              // truncated QTYPE/QCLASS
  CHECK(!dnsAllowParseQuestionPure(bad.data(), bad.size(), name, sizeof(name), &qt, &qe));
  bad = make_query("a.com");
  bad[4] = 0; bad[5] = 0;                                  // QDCOUNT 0
  CHECK(!dnsAllowParseQuestionPure(bad.data(), bad.size(), name, sizeof(name), &qt, &qe));

  // ---- NXDOMAIN response ----
  auto req = make_query("ota.example.net", 1, 0xBEEF);
  uint8_t resp[512];
  size_t n = dnsAllowBuildRcodePure(req.data(), req.size(), qe = req.size(), 3, resp, sizeof(resp));
  CHECK(n == req.size());
  CHECK(resp[0] == 0xBE && resp[1] == 0xEF);               // ID echoed
  CHECK((resp[2] & 0x80) != 0);                            // QR
  CHECK((resp[3] & 0x0F) == 3);                            // NXDOMAIN
  CHECK((resp[3] & 0x80) != 0);                            // RA
  CHECK(resp[6] == 0 && resp[7] == 0);                     // ANCOUNT 0
  CHECK(std::memcmp(resp + 12, req.data() + 12, req.size() - 12) == 0);  // question echoed
  CHECK(dnsAllowBuildRcodePure(req.data(), req.size(), req.size(), 3, resp, 10) == 0);

  std::printf("dns allowlist pure: OK (%d checks)\n", g_checks);
  return 0;
}
