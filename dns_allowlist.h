#pragma once
// AP-side DNS allowlist: answers port 53 for AP clients. Allowed names are resolved
// through the STA uplink; everything else gets NXDOMAIN. Policy and wire helpers live in
// dns_allowlist_pure.h. Enforcement is DNS-only: hardcoded IPs and DoH are not covered.
#include "dns_allowlist_pure.h"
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

// Forwards one query to the STA's DNS server and waits for a reply with the same ID.
static bool dnsAllowForward(IPAddress upstream, const uint8_t *query, size_t qlen,
                            uint8_t *resp, size_t cap, size_t &rlen) {
  WiFiUDP up;
  if (!up.begin(0)) return false;
  bool ok = false;
  if (up.beginPacket(upstream, 53) && up.write(query, qlen) == qlen && up.endPacket()) {
    const uint32_t start = millis();
    while ((uint32_t)(millis() - start) < DNS_ALLOW_UPSTREAM_TIMEOUT_MS) {
      const int n = up.parsePacket();
      if (n > 0) {
        if ((size_t)n <= cap) {
          const int got = up.read(resp, n);
          if (got >= 12 && resp[0] == query[0] && resp[1] == query[1]) {
            rlen = (size_t)got;
            ok = true;
            break;
          }
        }
        up.flush();
      }
      vTaskDelay(pdMS_TO_TICKS(2));
    }
  }
  up.stop();
  return ok;
}

// Answers one query. Returns after sending exactly one response (or none for junk).
static void dnsAllowHandle(WiFiUDP &udp, IPAddress client, uint16_t clientPort,
                           const uint8_t *q, size_t qlen) {
  char name[DNS_ALLOW_NAME_MAX + 2];
  uint16_t qtype = 0;
  size_t qend = 0;
  if (!dnsAllowParseQuestionPure(q, qlen, name, sizeof(name), &qtype, &qend)) return;

  bool enabled = true;
  static char rules[DNS_ALLOW_TEXT_MAX + 1];
  uint8_t out[512];
  size_t olen = 0;
  if (!dnsAllowSnapshot(enabled, rules, sizeof(rules))) {
    // Policy unavailable: fail closed rather than forwarding unfiltered.
    olen = dnsAllowBuildRcodePure(q, qlen, qend, 2, out, sizeof(out));  // SERVFAIL
  } else if (!dnsAllowDecisionPure(enabled, rules, name)) {
    olen = dnsAllowBuildRcodePure(q, qlen, qend, 3, out, sizeof(out));  // NXDOMAIN
    dnsAllowRecordBlocked(name);
  } else {
    const IPAddress upstream = WiFi.dnsIP(0);
    bool forwarded = false;
    if (WiFi.status() == WL_CONNECTED && upstream != IPAddress(0, 0, 0, 0)) {
      forwarded = dnsAllowForward(upstream, q, qlen, out, sizeof(out), olen);
    }
    if (!forwarded) {
      gDnsAllowUpstreamFail++;
      olen = dnsAllowBuildRcodePure(q, qlen, qend, 2, out, sizeof(out));  // SERVFAIL
    } else {
      gDnsAllowAnsweredTotal++;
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
  for (;;) {
    if (!bound) {
      if (WiFi.getMode() & WIFI_MODE_AP) bound = udp.begin(53);
      if (!bound) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
    }
    const int n = udp.parsePacket();
    if (n <= 0 || n > 512) { vTaskDelay(pdMS_TO_TICKS(2)); continue; }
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
