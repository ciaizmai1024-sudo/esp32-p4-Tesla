#pragma once
#include "wifi_client_pure.h"
#include "napt_state_pure.h"
#include "network_events_pure.h"
#include "network_command_pure.h"
#include "network_recovery_pure.h"
// Optional STA uplink with AP fallback. Runtime credentials are stored in the
// `wificlient` NVS namespace. A git-ignored wifi_boot_credentials.h remains a
// one-time/default fallback for existing builds; settings saved from the web UI
// take precedence on subsequent boots.
#ifndef WIFI_BOOT_STA_SSID
#if __has_include("wifi_boot_credentials.h")
#include "wifi_boot_credentials.h"
#endif
#endif
#ifndef WIFI_BOOT_STA_SSID
#define WIFI_BOOT_STA_SSID ""
#endif
#ifndef WIFI_BOOT_STA_PASS
#define WIFI_BOOT_STA_PASS ""
#endif

static constexpr uint32_t WIFI_BOOT_STA_CONNECT_TIMEOUT_MS = 20000;
static constexpr uint32_t WIFI_BOOT_STA_RETRY_INTERVAL_MS = WIFI_CLIENT_RETRY_INTERVAL_MS;
static constexpr uint32_t WIFI_BOOT_STA_SERVICE_PERIOD_MS = 500;
static constexpr uint32_t WIFI_BOOT_STA_AP_RETRY_MS = 5000;
static bool wifiBootStaConnected = false;

// Defined in web_api.h, where the AP and Hosted state live.
static bool wifiBootStaHostedReady();
static bool wifiBootStaApUp();
static bool wifiBootStaEnsureAp();
// L2 DHCP helpers, defined in web_api.h. They touch only the DHCP server.
static bool wifiBootStaDhcpStopped();
static bool wifiBootStaRestartDhcp();

static char wifiBootStaSsid[WIFI_CLIENT_SSID_MAX_LEN + 1] = {};
static char wifiBootStaPassword[WIFI_CLIENT_PASS_MAX_LEN + 1] = {};
static bool wifiBootStaEnabled = false;
static bool wifiBootStaConfigLoaded = false;
static WifiClientState wifiBootStaPolicy = wifiClientInitPure(false, true);
static uint32_t wifiBootStaAttemptStartMs = 0;
static uint32_t wifiBootStaDownSinceMs = 0;
static uint32_t wifiBootStaApRetryMs = 0;
static bool wifiBootStaApFallbackStarted = false;

static void wifiBootStaPublishConfig(const char *ssid, const char *password, bool enabled) {
  snprintf(wifiBootStaSsid, sizeof(wifiBootStaSsid), "%s", ssid ? ssid : "");
  snprintf(wifiBootStaPassword, sizeof(wifiBootStaPassword), "%s", password ? password : "");
  wifiBootStaEnabled = enabled && wifiBootStaSsid[0] != '\0';
  wifiBootStaPolicy = wifiClientInitPure(wifiBootStaEnabled, true);
  wifiBootStaConnected = false;
  wifiBootStaAttemptStartMs = 0;
  wifiBootStaDownSinceMs = millis();
}

static void wifiBootStaLoadConfig() {
  if (wifiBootStaConfigLoaded) return;
  wifiBootStaConfigLoaded = true;
  const char *ssid = WIFI_BOOT_STA_SSID;
  const char *password = WIFI_BOOT_STA_PASS;
  bool enabled = ssid[0] != '\0';
#ifdef ARDUINO
  Preferences p;
  if (p.begin("wificlient", true)) {
    const String storedSsid = p.getString("ssid", "");
    const String storedPass = p.getString("pass", "");
    const bool haveStored = p.isKey("ssid");
    const bool storedEnabled = p.getBool("en", false);
    p.end();
    if (haveStored) {
      if (wifiClientSsidValidPure(storedSsid.c_str(), storedSsid.length()) &&
          wifiClientPasswordValidPure(storedPass.c_str(), storedPass.length())) {
        snprintf(wifiBootStaSsid, sizeof(wifiBootStaSsid), "%s", storedSsid.c_str());
        snprintf(wifiBootStaPassword, sizeof(wifiBootStaPassword), "%s", storedPass.c_str());
        wifiBootStaEnabled = storedEnabled;
        wifiBootStaPolicy = wifiClientInitPure(storedEnabled, true);
        wifiBootStaDownSinceMs = millis();
        return;
      }
      // An invalid stored record fails closed instead of reviving compiled credentials.
      ssid = "";
      password = "";
      enabled = false;
    }
  }
#endif
  wifiBootStaPublishConfig(ssid, password, enabled);
}

static inline bool wifiBootStaPersistConfig(const char *ssid, const char *password, bool enabled) {
#ifndef ARDUINO
  (void)enabled;
#endif
  const size_t ssidLen = ssid ? strlen(ssid) : 0;
  const size_t passLen = password ? strlen(password) : 0;
  if (!wifiClientSsidValidPure(ssid, ssidLen) ||
      !wifiClientPasswordValidPure(password, passLen)) return false;
#ifdef ARDUINO
  Preferences p;
  if (!p.begin("wificlient", false)) return false;
  const bool ok = p.putString("ssid", ssid) == ssidLen &&
                  p.putString("pass", password) == passLen &&
                  p.putBool("en", enabled) == sizeof(bool);
  p.end();
  if (!ok) return false;
#endif
  return true;
}

// Host tests and non-network callers may persist and publish immediately. HTTP
// handlers use wifiBootStaPersistConfig() and leave RAM ownership to the manager.
static inline bool wifiBootStaStoreConfig(const char *ssid, const char *password, bool enabled) {
  if (!wifiBootStaPersistConfig(ssid, password, enabled)) return false;
  wifiBootStaConfigLoaded = true;
  wifiBootStaPublishConfig(ssid, password, enabled);
  return true;
}

[[maybe_unused]] static void wifiBootStaReloadConfig() {
  wifiBootStaConfigLoaded = false;
  wifiBootStaLoadConfig();
}

static bool wifiBootStaHasCredentials() {
  wifiBootStaLoadConfig();
  return wifiBootStaSsid[0] != '\0';
}

static bool wifiBootStaConfigured() {
  wifiBootStaLoadConfig();
  return wifiBootStaEnabled && wifiBootStaHasCredentials();
}

static inline const char *wifiBootStaStateName() {
  switch (wifiBootStaPolicy.phase) {
    case WIFI_CLIENT_NO_CREDENTIALS: return wifiBootStaHasCredentials() ? "DISABLED" : "NO_CREDENTIALS";
    case WIFI_CLIENT_DISCONNECTED: return "DISCONNECTED";
    case WIFI_CLIENT_CONNECTING: return "CONNECTING";
    case WIFI_CLIENT_CONNECTED: return "CONNECTED";
    case WIFI_CLIENT_RETRY_WAIT: return "RETRY_WAIT";
    default: return "UNKNOWN";
  }
}

static void wifiBootStaBeginJoin(uint32_t now) {
  if (!(WiFi.getMode() & WIFI_MODE_STA)) WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(wifiBootStaSsid, wifiBootStaPassword);
  wifiBootStaAttemptStartMs = now;
  netEventRecord(now, NET_EV_STA_JOIN_REQ);
}

// Non-blocking: starts one directed STA join and returns immediately. The result
// is consumed by wifiBootStaService() on later ticks, so neither the SoftAP nor
// the WebServer waits for the uplink. WiFi.begin performs the association scan
// for the saved SSID; do not run a separate full-band scan while AP shares C6 radio.
static bool wifiBootStaRequestJoin() {
  if (!wifiBootStaConfigured()) return false;
  const uint32_t now = millis();
  if (!wifiClientBeginAttemptPure(wifiBootStaPolicy, now, true)) return false;
  wifiBootStaBeginJoin(now);
  return true;
}

static NaptPureState wifiBootStaNapt;
// NAT follows the SoftAP interface lifetime (see napt_state_pure.h). A failed
// call keeps the previous state and retries after the AP retry gap.
static void wifiBootStaUpdateNapt(bool want, bool apUp, uint32_t now) {
  naptPureObserveAp(wifiBootStaNapt, apUp);
  if (!naptPureShouldApply(wifiBootStaNapt, want, now, WIFI_BOOT_STA_AP_RETRY_MS)) return;
  const bool ok = WiFi.AP.enableNAPT(want);
  naptPureOnResult(wifiBootStaNapt, want, ok, now);
  if (ok) {
    netEventRecord(now, want ? NET_EV_NAPT_ON : NET_EV_NAPT_OFF);
    Serial.printf("[P4-CAN WiFi] NAPT %s\n", want ? "on" : "off");
  } else {
    netEventRecord(now, NET_EV_NAPT_FAIL, want ? 1 : 0);
    Serial.printf("[P4-CAN WiFi] NAPT %s failed; retrying\n", want ? "enable" : "disable");
  }
}

// Uplink changes requested by the web handlers (see network_command_pure.h).
// A handler writes NVS and submits here; the owner applies the change on a
// later service tick, after the HTTP response has had time to leave.
static NetCommandQueue wifiBootStaCommands;
static uint32_t wifiBootStaCommandNotBeforeMs = 0;
[[maybe_unused]] static uint32_t wifiBootStaCommandSeq = 0;  // submitter ids (web_api.h)
static void wifiBootStaApplyCommand(const NetCommand &cmd);  // defined in web_api.h
// Uplink recovery accounting (P0-09). The STA reconnect gate stays in wifi_client_pure,
// whose backoff already limits reconnects; this records attempts and outcomes.
static RecoveryState wifiBootStaRecovery;
static DhcpWatch wifiBootStaDhcpWatch;
// Commands share one settle point; a later, shorter request must not shorten it.
static void wifiBootStaCommandSettle(uint32_t until) {
  if ((int32_t)(until - wifiBootStaCommandNotBeforeMs) > 0) wifiBootStaCommandNotBeforeMs = until;
}
static void wifiBootStaDrainCommands(uint32_t now) {
  if ((int32_t)(now - wifiBootStaCommandNotBeforeMs) < 0) return;
  NetCommand cmd;
  while (netCommandPop(wifiBootStaCommands, cmd)) wifiBootStaApplyCommand(cmd);
}

static void wifiBootStaService() {
  if (!wifiBootStaHostedReady()) return;
  const uint32_t now = millis();
  wifiBootStaDrainCommands(now);
  const bool configured = wifiBootStaConfigured();
  const bool linkUp = configured && (WiFi.status() == WL_CONNECTED);
  wifiBootStaConnected = linkUp;

  const bool apUpNow = wifiBootStaApUp();
  if (apUpNow) {
    wifiBootStaApFallbackStarted = true;
    recoveryReportOutcome(wifiBootStaRecovery, RECOVERY_FAULT_AP, true, now);
  }
  const bool apDue = !apUpNow &&
      (!configured || linkUp || wifiBootStaApFallbackStarted ||
       wifiClientApFallbackDuePure(false, true, wifiBootStaDownSinceMs, now,
                                   WIFI_CLIENT_AP_FALLBACK_MS));
  // The AP is the management network. Its restart keeps the fixed 5 s retry gate;
  // STA association retries use a separate fixed 30 s cadence and never delay AP recovery.
  if (apDue && (uint32_t)(now - wifiBootStaApRetryMs) >= WIFI_BOOT_STA_AP_RETRY_MS) {
    wifiBootStaApRetryMs = now;
    recoveryRecordAttempt(wifiBootStaRecovery, RECOVERY_FAULT_AP, now);
    Serial.println("[P4-CAN WiFi] AP unavailable; starting AP");
    if (wifiBootStaEnsureAp()) wifiBootStaApFallbackStarted = true;
  }

  const bool apUpLater = wifiBootStaApUp();
  // L2 (DHCP only): the AP is up but its DHCP server stopped. Restart DHCP; the AP stays up.
  const bool dhcpStopped = apUpNow && wifiBootStaDhcpStopped();
  if (dhcpWatchFault(wifiBootStaDhcpWatch, apUpNow, dhcpStopped)) {
    if (recoveryDecide(wifiBootStaRecovery, RECOVERY_FAULT_DHCP, now, true) == RECOVERY_ACT_DHCP_RESTART) {
      recoveryRecordAttempt(wifiBootStaRecovery, RECOVERY_FAULT_DHCP, now);
      const bool ok = wifiBootStaRestartDhcp();
      Serial.printf("[P4-CAN WiFi] DHCP server stopped while AP is up; DHCP restart %s\n", ok ? "ok" : "failed");
    }
  }
  if (apUpNow && !dhcpStopped) recoveryReportOutcome(wifiBootStaRecovery, RECOVERY_FAULT_DHCP, true, now);

  wifiBootStaUpdateNapt(linkUp && apUpLater, apUpLater, now);
  if (!configured) return;
  if (wifiClientSyncLinkPure(wifiBootStaPolicy, linkUp, now)) {
    wifiBootStaDownSinceMs = now;
    wifiClientSchedulePeriodicRetryPure(wifiBootStaPolicy,now,now,WIFI_BOOT_STA_RETRY_INTERVAL_MS);
  }
  if (linkUp) {
    recoveryReportOutcome(wifiBootStaRecovery, RECOVERY_FAULT_STA, true, now);
    return;
  }

  if (wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTING &&
      wifiClientAttemptExpiredPure(wifiBootStaAttemptStartMs, now, WIFI_CLIENT_CONNECT_TIMEOUT_MS)) {
    const uint32_t attemptStartMs=wifiBootStaAttemptStartMs;
    WiFi.disconnect(false);
    wifiClientOnFailedPure(wifiBootStaPolicy, now);
    wifiClientSchedulePeriodicRetryPure(wifiBootStaPolicy,now,attemptStartMs,WIFI_BOOT_STA_RETRY_INTERVAL_MS);
    netEventRecord(now, NET_EV_STA_JOIN_TIMEOUT);
    Serial.printf("[P4-CAN WiFi] STA reconnect to %s timed out\n", wifiBootStaSsid);
  }
  if (wifiClientBeginAttemptPure(wifiBootStaPolicy, now, false)) {
    recoveryRecordAttempt(wifiBootStaRecovery, RECOVERY_FAULT_STA, now);
    wifiBootStaBeginJoin(now);
  }
}
