#pragma once
// AP-side DNS allowlist: answers port 53 for AP clients. Allowed names are resolved
// through the STA uplink; everything else gets NXDOMAIN. Policy and wire helpers live in
// dns_allowlist_pure.h. Enforcement is DNS-only: hardcoded IPs and DoH are not covered.
#include "dns_allowlist_pure.h"
#include "dns_tx_pure.h"
#include "dns_cache_pure.h"
#include "network_recovery_pure.h"
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "dhcpserver/dhcpserver.h"
#include "dhcpserver/dhcpserver_options.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static constexpr uint32_t DNS_ALLOW_UPSTREAM_TIMEOUT_MS = 1200;
static constexpr uint8_t DNS_ALLOW_RECENT_CAPACITY = 8;

struct DnsAllowRecent {
  char domain[DNS_ALLOW_NAME_MAX + 1];
  uint32_t count;
  uint32_t lastMs;
};

static SemaphoreHandle_t gDnsAllowMutex = nullptr;
static bool gDnsAllowLoaded = false;
static bool gDnsAllowEnabled = true;
static char gDnsAllowRules[DNS_ALLOW_TEXT_MAX + 1] = {};
static uint32_t gDnsAllowBlockedTotal = 0;
static uint32_t gDnsAllowAnsweredTotal = 0;
static uint32_t gDnsAllowUpstreamFail = 0;
static DnsAllowRecent gDnsAllowRecent[DNS_ALLOW_RECENT_CAPACITY] = {};
static uint8_t gDnsAllowRecentCount = 0;
static bool gDnsAllowTaskStarted = false;
static TaskHandle_t gDnsAllowTaskHandle = nullptr;
// Bumped on every saved policy change; the responder flushes its reply cache on change.
static uint32_t gDnsPolicyGen = 0;
static uint32_t gDnsApGeneration = 0;
static uint32_t gDnsOversizedQueries = 0;

static void dnsAllowLockInit() {
  if (!gDnsAllowMutex) gDnsAllowMutex = xSemaphoreCreateMutex();
}

// Bounded lock: a missing or stuck mutex must not hang the responder or an HTTP
// handler. Callers fail closed (SERVFAIL/503) instead of waiting forever.
static const TickType_t DNS_ALLOW_LOCK_TICKS = pdMS_TO_TICKS(200);
static bool dnsAllowLock() {
  dnsAllowLockInit();
  return gDnsAllowMutex != nullptr && xSemaphoreTake(gDnsAllowMutex, DNS_ALLOW_LOCK_TICKS) == pdTRUE;
}
static void dnsAllowUnlock() {
  xSemaphoreGive(gDnsAllowMutex);
}

// Must be called with gDnsAllowMutex held.
static void dnsAllowLoadLocked() {
  if (gDnsAllowLoaded) return;
  gDnsAllowLoaded = true;
  Preferences p;
  bool haveRules = false;
  if (p.begin("dnsallow", true)) {
    gDnsAllowEnabled = p.getUChar("en", 1) != 0;
    String stored = p.getString("rules", "");
    p.end();
    if (stored.length() > 0 && stored.length() <= DNS_ALLOW_TEXT_MAX) {
      size_t len = 0, count = 0, rejected = 0;
      if (dnsAllowCanonicalizePure(stored.c_str(), stored.length(), gDnsAllowRules, sizeof(gDnsAllowRules),
                                   &len, &count, &rejected) && count > 0) {
        haveRules = true;
      }
    }
  }
  if (!haveRules) {
    size_t len = 0, count = 0, rejected = 0;
    dnsAllowCanonicalizePure(DNS_ALLOW_NAV_DEFAULT, sizeof(DNS_ALLOW_NAV_DEFAULT) - 1, gDnsAllowRules,
                             sizeof(gDnsAllowRules), &len, &count, &rejected);
  }
}

// Copies the current policy out under the mutex so the packet path never holds it long.
static bool dnsAllowSnapshot(bool &enabled, char *rules, size_t cap) {
  if (!dnsAllowLock()) return false;
  dnsAllowLoadLocked();
  enabled = gDnsAllowEnabled;
  strncpy(rules, gDnsAllowRules, cap - 1);
  rules[cap - 1] = '\0';
  dnsAllowUnlock();
  return true;
}

static void dnsAllowRecordBlocked(const char *domain) {
  if (!dnsAllowLock()) return;  // counters are best-effort; the NXDOMAIN answer still goes out
  gDnsAllowBlockedTotal++;
  uint8_t slot = DNS_ALLOW_RECENT_CAPACITY;
  for (uint8_t i = 0; i < gDnsAllowRecentCount; ++i) {
    if (strcmp(gDnsAllowRecent[i].domain, domain) == 0) { slot = i; break; }
  }
  if (slot == DNS_ALLOW_RECENT_CAPACITY) {
    if (gDnsAllowRecentCount < DNS_ALLOW_RECENT_CAPACITY) {
      slot = gDnsAllowRecentCount++;
    } else {
      // Replace the least recently seen entry.
      slot = 0;
      for (uint8_t i = 1; i < DNS_ALLOW_RECENT_CAPACITY; ++i)
        if (gDnsAllowRecent[i].lastMs < gDnsAllowRecent[slot].lastMs) slot = i;
    }
    strncpy(gDnsAllowRecent[slot].domain, domain, DNS_ALLOW_NAME_MAX);
    gDnsAllowRecent[slot].domain[DNS_ALLOW_NAME_MAX] = '\0';
    gDnsAllowRecent[slot].count = 0;
  }
  gDnsAllowRecent[slot].count++;
  gDnsAllowRecent[slot].lastMs = millis();
  dnsAllowUnlock();
}

// ── Forwarding (P0-08) ─────────────────────────────────────────────
// One upstream socket and a pending-transaction table replace the old
// per-query socket and blocking wait. The responder never waits for upstream:
// queries are sent, replies are matched by ID and question, and unanswered
// entries get SERVFAIL at their deadline.
static WiFiUDP gDnsUp;
static bool gDnsUpOpen = false;
static DnsTxTable gDnsTx;
static DnsCache gDnsCache;
// L0 recovery for the responder (P0-09). Owned by the responder task only.
static RecoveryState gDnsRecovery;
static bool gDnsFaultSeen = false;

// Sends one client query upstream. Returns true when the reply will be delivered
// later by dnsAllowPumpUpstream(). Returns false when the query cannot be forwarded.
static bool dnsAllowForwardAsync(IPAddress upstream, const uint8_t *q, size_t qlen,
                                 const char *name, uint16_t qtype, IPAddress client, uint16_t clientPort,
                                 uint32_t diagSeq) {
  if (!gDnsUpOpen) gDnsUpOpen = gDnsUp.begin(0);
  if (!gDnsUpOpen) return false;
  const uint16_t clientId = (uint16_t)((q[0] << 8) | q[1]);
  const uint16_t txid = (uint16_t)esp_random();
  const uint32_t startedMs = millis();
  const uint32_t deadline = startedMs + DNS_ALLOW_UPSTREAM_TIMEOUT_MS;
  const int slot = dnsTxAllocate(gDnsTx, (uint32_t)client, clientPort, clientId, name, qtype, txid,
                                 deadline, startedMs, diagSeq);
  if (slot < 0) return false;
  uint8_t fwd[512];
  memcpy(fwd, q, qlen);
  // Allocation may advance the candidate ID to avoid a collision.
  dnsTxWriteWireId(gDnsTx.e[slot], fwd);
  const bool sent = gDnsUp.beginPacket(upstream, 53) && gDnsUp.write(fwd, qlen) == qlen && gDnsUp.endPacket();
  if (!sent) {
    // Reopen the upstream socket on the next query; a stale socket must not stick.
    dnsTxRelease(gDnsTx, slot);
    if (!dnsTxInFlight(gDnsTx)) {
      gDnsUp.stop();
      gDnsUpOpen = false;
    }
    return false;
  }
  return true;
}

// Delivers upstream replies whose ID and question match a pending client query.
// Bounded work per call so client traffic is never starved.
static void dnsAllowPumpUpstream(WiFiUDP &udp) {
  if (!gDnsUpOpen) return;
  const IPAddress upstream = WiFi.dnsIP(0);
  for (uint8_t budget = 0; budget < 4; ++budget) {
    const int n = gDnsUp.parsePacket();
    if (n <= 0) return;
    uint8_t resp[512];
    const IPAddress src = gDnsUp.remoteIP();
    const uint16_t srcPort = gDnsUp.remotePort();
    const int got = (n <= (int)sizeof(resp)) ? gDnsUp.read(resp, n) : 0;
    gDnsUp.flush();
    if (got < 12 || src != upstream || srcPort != 53) continue;
    char name[DNS_ALLOW_NAME_MAX + 2];
    uint16_t qtype = 0;
    if (!dnsTxParseReplyQuestion(resp, (size_t)got, name, sizeof(name), &qtype)) continue;
    const uint16_t txid = (uint16_t)((resp[0] << 8) | resp[1]);
    const int slot = dnsTxFindReply(gDnsTx, txid, name, qtype);
    if (slot < 0) continue;
    const DnsTxEntry e = gDnsTx.e[slot];
    dnsTxRelease(gDnsTx, slot);
    const uint8_t rcode = (uint8_t)(resp[3] & 0x0F);
    char cnameChain[NETWORK_DIAG_CNAME_MAX] = {};
    (void)networkDiagCnameChain(resp, (size_t)got, e.qname, cnameChain, sizeof(cnameChain));
    const uint32_t responseMs = millis();
    networkDiagUpdateRecord(e.diagSeq, rcode == 0 ? NETWORK_DIAG_UPSTREAM : NETWORK_DIAG_UPSTREAM_RCODE,
                            rcode, responseMs - e.startedMs, 0, cnameChain);
    dnsCacheStore(gDnsCache, e.qname, e.qtype, resp, (size_t)got, responseMs);
    resp[0] = (uint8_t)(e.clientId >> 8);
    resp[1] = (uint8_t)(e.clientId & 0xFF);
    udp.beginPacket(IPAddress((uint32_t)e.clientAddr), e.clientPort);
    udp.write(resp, (size_t)got);
    udp.endPacket();
    gDnsAllowAnsweredTotal++;
    recoveryReportOutcome(gDnsRecovery, RECOVERY_FAULT_DNS, true, millis());
  }
}

// Answers SERVFAIL for every pending query past its deadline.
static void dnsAllowExpirePending(WiFiUDP &udp) {
  int slot;
  while ((slot = dnsTxNextExpired(gDnsTx, millis())) >= 0) {
    const DnsTxEntry e = gDnsTx.e[slot];
    dnsTxRelease(gDnsTx, slot);
    const uint32_t now = millis();
    networkDiagUpdateRecord(e.diagSeq, NETWORK_DIAG_TIMEOUT, 2, now - e.startedMs, 0, nullptr);
    uint8_t out[512];
    const size_t olen = dnsTxBuildServfail(e.clientId, e.qname, e.qtype, out, sizeof(out));
    gDnsAllowUpstreamFail++;
    gDnsFaultSeen = true;  // a pending query timed out: a possible stuck upstream socket
    if (olen == 0) continue;
    udp.beginPacket(IPAddress((uint32_t)e.clientAddr), e.clientPort);
    udp.write(out, olen);
    udp.endPacket();
  }
}

// Answers one client query. Local answers (NXDOMAIN, SERVFAIL) are sent here;
// forwarded queries are answered later from the pump.
static void dnsAllowHandle(WiFiUDP &udp, IPAddress client, uint16_t clientPort,
                           const uint8_t *q, size_t qlen) {
  char name[DNS_ALLOW_NAME_MAX + 2];
  uint16_t qtype = 0;
  size_t qend = 0;
  if (!dnsAllowParseQuestionPure(q, qlen, name, sizeof(name), &qtype, &qend)) return;
  const uint32_t diagSeq = networkDiagAppendDns(millis(), (uint32_t)client, clientPort,
                                                 qtype, name, NETWORK_DIAG_PENDING);

  bool enabled = true;
  static char rules[DNS_ALLOW_TEXT_MAX + 1];
  uint8_t out[512];
  size_t olen = 0;
  if (!dnsAllowSnapshot(enabled, rules, sizeof(rules))) {
    // Policy unavailable: fail closed rather than forwarding unfiltered.
    networkDiagUpdateRecord(diagSeq, NETWORK_DIAG_POLICY_FAIL, 2, 0, 0, nullptr);
    olen = dnsAllowBuildRcodePure(q, qlen, qend, 2, out, sizeof(out));  // SERVFAIL
  } else if (!dnsAllowDecisionPure(enabled, rules, name)) {
    olen = dnsAllowBuildRcodePure(q, qlen, qend, 3, out, sizeof(out));  // NXDOMAIN
    networkDiagUpdateRecord(diagSeq, NETWORK_DIAG_BLOCKED, 3, 0, 0, nullptr);
    dnsAllowRecordBlocked(name);
  } else {
    const uint16_t clientId = (uint16_t)((q[0] << 8) | q[1]);
    const int hit = dnsCacheLookup(gDnsCache, name, qtype, millis());
    const size_t hitLen = dnsCacheCopyFor(gDnsCache, hit, clientId, out, sizeof(out));
    if (hitLen > 0) {
      gDnsAllowAnsweredTotal++;
      char cnameChain[NETWORK_DIAG_CNAME_MAX] = {};
      (void)networkDiagCnameChain(out, hitLen, name, cnameChain, sizeof(cnameChain));
      const uint8_t rcode=(uint8_t)(out[3]&0x0F);
      networkDiagUpdateRecord(diagSeq,NETWORK_DIAG_CACHE,rcode,0,0,cnameChain);
      olen = hitLen;
    } else {
      const IPAddress upstream = WiFi.dnsIP(0);
      const bool hasUpstream=wifiBootStaIpv4Ready() && upstream!=IPAddress(0,0,0,0);
      if (hasUpstream && dnsAllowForwardAsync(upstream, q, qlen, name, qtype, client, clientPort, diagSeq)) {
        return;  // answered by dnsAllowPumpUpstream() or dnsAllowExpirePending()
      }
      networkDiagUpdateRecord(diagSeq,hasUpstream?NETWORK_DIAG_SEND_FAIL:NETWORK_DIAG_NO_UPSTREAM,2,0,0,nullptr);
      gDnsAllowUpstreamFail++;
      olen = dnsAllowBuildRcodePure(q, qlen, qend, 2, out, sizeof(out));  // SERVFAIL
    }
  }
  if (olen == 0) return;
  udp.beginPacket(client, clientPort);
  udp.write(out, olen);
  udp.endPacket();
}

static void dnsAllowTask(void *) {
  WiFiUDP udp;
  bool bound = false;
  uint8_t burst = 0;
  uint32_t seenPolicyGen = 0, seenApGen = 0, seenStaDrops = 0, seenIpLoss = 0;
  IPAddress cacheUpstream;
  for (;;) {
    if (++burst >= 8) { burst = 0; vTaskDelay(1); }
    const uint32_t apGen = __atomic_load_n(&gDnsApGeneration, __ATOMIC_ACQUIRE);
    const uint32_t staDrops = __atomic_load_n(&p4NetworkStaDisconnectEvents, __ATOMIC_RELAXED);
    const uint32_t ipLoss = __atomic_load_n(&p4NetworkStaIpLossEvents, __ATOMIC_RELAXED);
    const uint32_t policyGen = __atomic_load_n(&gDnsPolicyGen, __ATOMIC_ACQUIRE);
    const IPAddress upstreamNow = WiFi.dnsIP(0);
    if (apGen != seenApGen || staDrops != seenStaDrops || ipLoss != seenIpLoss ||
        policyGen != seenPolicyGen || upstreamNow != cacheUpstream) {
      if (apGen != seenApGen && bound) { udp.stop(); bound = false; }
      gDnsUp.stop();
      gDnsUpOpen = false;
      gDnsFaultSeen = false;
      for (auto &entry : gDnsTx.e) {
        if (!entry.used) continue;
        networkDiagUpdateRecord(entry.diagSeq, NETWORK_DIAG_CONTEXT_CHANGED, 0,
                                millis() - entry.startedMs, 0, nullptr);
        entry.used = false;
      }
      dnsCacheFlush(gDnsCache);
      seenApGen = apGen;
      seenStaDrops = staDrops;
      seenIpLoss = ipLoss;
      seenPolicyGen = policyGen;
      cacheUpstream = upstreamNow;
    }
    if (!bound) {
      const IPAddress apAddress=WiFi.softAPIP();
      if ((WiFi.getMode() & WIFI_MODE_AP) && apAddress != IPAddress(0,0,0,0)) bound = udp.begin(apAddress,53);
      if (!bound) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
    }
    // Upstream replies and deadlines first, so answers are not held behind new queries.
    dnsAllowPumpUpstream(udp);
    dnsAllowExpirePending(udp);
    // Do not close the shared socket while other queries await replies.
    if (gDnsFaultSeen && !dnsTxInFlight(gDnsTx)) {
      gDnsFaultSeen = false;
      const uint32_t now = millis();
      if (recoveryDecide(gDnsRecovery, RECOVERY_FAULT_DNS, now, true) == RECOVERY_ACT_DNS_SOCKET) {
        // L0: drop the upstream socket; the next forwarded query reopens it.
        recoveryRecordAttempt(gDnsRecovery, RECOVERY_FAULT_DNS, now);
        gDnsUp.stop();
        gDnsUpOpen = false;
      }
    }
    const int n = udp.parsePacket();
    if (n > 512) {
      udp.clear(); // Arduino keeps unread datagrams in rx_buffer.
      __atomic_add_fetch(&gDnsOversizedQueries, 1u, __ATOMIC_RELAXED);
    }
    if (n <= 0 || n > 512) { vTaskDelay(pdMS_TO_TICKS(1)); continue; }
    uint8_t q[512];
    const int got = udp.read(q, n);
    IPAddress client = udp.remoteIP();
    const uint16_t port = udp.remotePort();
    // Only AP clients (same /24 as the soft-AP address) are served.
    const IPAddress ap = WiFi.softAPIP();
    if (got < 12 || client[0] != ap[0] || client[1] != ap[1] || client[2] != ap[2]) continue;
    dnsAllowHandle(udp, client, port, q, (size_t)got);
  }
}

// Starts the responder once. Safe to call repeatedly.
static void dnsAllowStart() {
  dnsAllowLockInit();
  if (gDnsAllowTaskStarted) return;
  const BaseType_t created = xTaskCreatePinnedToCore(
      dnsAllowTask, "dnsAllow", 8192, nullptr, 1, &gDnsAllowTaskHandle, 0);
  gDnsAllowTaskStarted = created == pdPASS;
  if (!gDnsAllowTaskStarted)
    Serial.println("[P4-CAN DNS] responder task creation failed; next AP start will retry");
}

// DHCP is deliberately NOT touched here. Stopping and reconfiguring the soft-AP DHCP
// server on every AP start broke client address assignment on hardware. Clients that
// should use the filter set their DNS to the AP address manually.
static void dnsAllowOnApStarted() {
  __atomic_add_fetch(&gDnsApGeneration, 1u, __ATOMIC_RELEASE);
  dnsAllowStart();
  Serial.printf("[P4-CAN DNS] responder on %s:53 (DHCP unchanged)\n", WiFi.softAPIP().toString().c_str());
}

// Setters. Return false with a short reason in `err` on invalid input.
static bool dnsAllowSet(bool enabled, const char *text, size_t textLen, const char **err) {
  char canon[DNS_ALLOW_TEXT_MAX + 1];
  size_t len = 0, count = 0, rejected = 0;
  if (!dnsAllowCanonicalizePure(text, textLen, canon, sizeof(canon), &len, &count, &rejected)) {
    if (err) *err = "too many rules (max 64) or list too long";
    return false;
  }
  if (rejected > 0) {
    if (err) *err = "invalid rule (use example.com or *.example.com; names need two labels)";
    return false;
  }
  if (enabled && count == 0) {
    if (err) *err = "enabled allowlist needs at least one rule";
    return false;
  }
  // Persist first, then publish to RAM, both under the lock. A failed NVS write
  // leaves the running policy unchanged, so RAM and flash never diverge.
  if (!dnsAllowLock()) {
    if (err) *err = "busy, retry";
    return false;
  }
  Preferences p;
  bool saved = false;
  if (p.begin("dnsallow", false)) {
    saved = p.putUChar("en", enabled ? 1 : 0) == sizeof(uint8_t) &&
            p.putString("rules", String(canon)) == len;
    p.end();
  }
  if (saved) {
    dnsAllowLoadLocked();
    gDnsAllowEnabled = enabled;
    memcpy(gDnsAllowRules, canon, len + 1);
    __atomic_add_fetch(&gDnsPolicyGen, 1u, __ATOMIC_RELEASE);
  }
  dnsAllowUnlock();
  if (!saved && err) *err = "NVS write failed";
  return saved;
}

static bool dnsAllowAddConnectivity(const char **err) {
  char cur[DNS_ALLOW_TEXT_MAX + 1];
  bool enabled = true;
  if (!dnsAllowSnapshot(enabled, cur, sizeof(cur))) {
    if (err) *err = "busy, retry";
    return false;
  }
  String merged = String(cur);
  if (merged.length() > 0) merged += '\n';
  merged += DNS_ALLOW_CONNCHECK;
  return dnsAllowSet(enabled, merged.c_str(), merged.length(), err);
}

static String dnsAllowStatusJson() {
  bool enabled = true;
  char rules[DNS_ALLOW_TEXT_MAX + 1];
  DnsAllowRecent recent[DNS_ALLOW_RECENT_CAPACITY];
  uint8_t recentCount = 0;
  uint32_t blocked = 0, answered = 0, upstreamFail = 0;
  if (!dnsAllowLock()) return String("{\"ok\":false,\"error\":\"busy, retry\"}");
  dnsAllowLoadLocked();
  enabled = gDnsAllowEnabled;
  strncpy(rules, gDnsAllowRules, sizeof(rules) - 1);
  rules[sizeof(rules) - 1] = '\0';
  recentCount = gDnsAllowRecentCount;
  memcpy(recent, gDnsAllowRecent, sizeof(recent));
  blocked = gDnsAllowBlockedTotal;
  answered = gDnsAllowAnsweredTotal;
  upstreamFail = gDnsAllowUpstreamFail;
  dnsAllowUnlock();

  size_t ruleCount = 0;
  for (const char *p = rules; *p; ++p) if (*p == '\n') ++ruleCount;
  if (rules[0]) ++ruleCount;

  String j = "{\"ok\":true,\"enabled\":";
  j += enabled ? "true" : "false";
  j += ",\"ruleCount\":"; j += String((unsigned)ruleCount);
  j += ",\"rules\":\"";
  for (const char *c = rules; *c; ++c) {  // rules hold [a-z0-9.*-] and newlines only
    if (*c == '\n') j += "\\n"; else j += *c;
  }
  j += "\"";
  j += ",\"blockedTotal\":"; j += String((unsigned)blocked);
  j += ",\"answeredTotal\":"; j += String((unsigned)answered);
  j += ",\"upstreamFail\":"; j += String((unsigned)upstreamFail);
  j += ",\"recentBlocked\":[";
  for (uint8_t i = 0; i < recentCount; ++i) {
    if (i) j += ',';
    j += "{\"domain\":\""; j += String(recent[i].domain);
    j += "\",\"count\":"; j += String((unsigned)recent[i].count); j += '}';
  }
  j += "]}";
  return j;
}

// Read-only diagnostics for browser/curl use (no serial needed).
static String dnsAllowDiagJson() {
  String j = "{\"ok\":true,\"wifiMode\":"; j += String((int)WiFi.getMode());
  j += ",\"apIp\":\""; j += WiFi.softAPIP().toString(); j += "\"";
  j += ",\"apClients\":"; j += String((int)WiFi.softAPgetStationNum());
  j += ",\"staConnected\":"; j += (WiFi.status() == WL_CONNECTED) ? "true" : "false";
  j += ",\"staIp\":\""; j += WiFi.localIP().toString(); j += "\"";
  j += ",\"responderStarted\":"; j += gDnsAllowTaskStarted ? "true" : "false";
  j += ",\"upstreamInFlight\":"; j += String((unsigned)dnsTxInFlight(gDnsTx));
  j += ",\"oversizedQueries\":"; j += String((unsigned)__atomic_load_n(&gDnsOversizedQueries, __ATOMIC_RELAXED));
  j += ",\"upstreamTimeouts\":"; j += String((unsigned)gDnsTx.timeouts);
  j += ",\"upstreamMismatched\":"; j += String((unsigned)gDnsTx.mismatched);
  j += ",\"upstreamFull\":"; j += String((unsigned)gDnsTx.full);
  j += ",\"recoveryDnsActions\":"; j += String((unsigned)gDnsRecovery.totalActions);
  j += ",\"cacheEntries\":"; j += String((unsigned)dnsCacheEntries(gDnsCache));
  j += ",\"cacheHits\":"; j += String((unsigned)gDnsCache.hits);
  j += ",\"cacheMisses\":"; j += String((unsigned)gDnsCache.misses);
  j += ",\"cacheStored\":"; j += String((unsigned)gDnsCache.stored);
  j += ",\"cacheEvicted\":"; j += String((unsigned)gDnsCache.evicted);
  esp_netif_t *apNetif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  j += ",\"apNetif\":"; j += apNetif ? "true" : "false";
  const char *dhcp = "unknown";
  if (apNetif) {
    esp_netif_dhcp_status_t st = ESP_NETIF_DHCP_INIT;
    if (esp_netif_dhcps_get_status(apNetif, &st) == ESP_OK) {
      dhcp = (st == ESP_NETIF_DHCP_STARTED) ? "started" : (st == ESP_NETIF_DHCP_STOPPED) ? "stopped" : "init";
    }
  }
  j += ",\"dhcpServer\":\""; j += dhcp; j += "\"}";
  return j;
}
