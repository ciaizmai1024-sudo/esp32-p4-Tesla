#pragma once
#include "wifi_client_pure.h"
// Station join with AP fallback. Credentials come from the git-ignored
// wifi_boot_credentials.h when present; without it the STA step is skipped and the
// firmware behaves exactly as before (AP only).
//
// Boot: one blocking join attempt (scan for the SSID, join within 20 s). If that
// fails, the AP starts and STA stays enabled in the background.
// Runtime: wifiBootStaService() runs from the web task. It reconnects with the
// 5/15/60 s backoff in wifi_client_pure.h and starts the AP if the link stays down
// for WIFI_CLIENT_AP_FALLBACK_MS. The AP is kept once it is up.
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
static constexpr uint32_t WIFI_BOOT_STA_SERVICE_PERIOD_MS = 500;
static constexpr uint32_t WIFI_BOOT_STA_AP_RETRY_MS = 5000;
static bool wifiBootStaConnected = false;

// Defined in web_api.h, where the AP and Hosted state live.
static bool wifiBootStaHostedReady();   // Hosted/WiFi transport initialised
static bool wifiBootStaApUp();          // AP is running
static bool wifiBootStaEnsureAp();      // switch to AP+STA and start the AP

static WifiClientState wifiBootStaPolicy = wifiClientInitPure(WIFI_BOOT_STA_SSID[0] != '\0', true);
static uint32_t wifiBootStaAttemptStartMs = 0;
static uint32_t wifiBootStaDownSinceMs = 0;
static uint32_t wifiBootStaApRetryMs = 0;
static bool wifiBootStaApFallbackStarted = false;

static bool wifiBootStaConfigured() { return WIFI_BOOT_STA_SSID[0] != '\0'; }

static inline const char *wifiBootStaStateName() {
  switch (wifiBootStaPolicy.phase) {
    case WIFI_CLIENT_NO_CREDENTIALS: return "NO_CREDENTIALS";
    case WIFI_CLIENT_DISCONNECTED: return "DISCONNECTED";
    case WIFI_CLIENT_CONNECTING: return "CONNECTING";
    case WIFI_CLIENT_CONNECTED: return "CONNECTED";
    case WIFI_CLIENT_RETRY_WAIT: return "RETRY_WAIT";
    default: return "UNKNOWN";
  }
}

// Starts one non-blocking join. The caller has already moved the policy to CONNECTING.
static void wifiBootStaBeginJoin(uint32_t now) {
  if (!(WiFi.getMode() & WIFI_MODE_STA)) WiFi.mode(WIFI_AP_STA);
  // This service owns retries and backoff; the core auto-reconnect would bypass them.
  WiFi.setAutoReconnect(false);
  WiFi.begin(WIFI_BOOT_STA_SSID, WIFI_BOOT_STA_PASS);
  wifiBootStaAttemptStartMs = now;
}

// Returns true only when the configured SSID is seen in a scan and the join completes
// within the timeout. Any failure leaves the caller free to start the AP.
static bool wifiBootStaTryConnect() {
  if (!wifiBootStaConfigured()) return false;
  if (!WiFi.mode(WIFI_STA)) return false;
  const uint32_t startMs = millis();
  wifiClientBeginAttemptPure(wifiBootStaPolicy, startMs, true);
  const int found = WiFi.scanNetworks(false, false);
  bool seen = false;
  for (int i = 0; i < found && !seen; ++i) seen = (WiFi.SSID(i) == WIFI_BOOT_STA_SSID);
  WiFi.scanDelete();
  if (!seen) {
    Serial.printf("[P4-CAN WiFi] STA SSID %s not found (%d networks)\n", WIFI_BOOT_STA_SSID, found);
    wifiClientOnFailedPure(wifiBootStaPolicy, millis());
    wifiBootStaDownSinceMs = millis();
    return false;
  }
  wifiBootStaBeginJoin(millis());
  while (WiFi.status() != WL_CONNECTED &&
         (uint32_t)(millis() - startMs) < WIFI_BOOT_STA_CONNECT_TIMEOUT_MS) {
    delay(250);
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiClientOnConnectedPure(wifiBootStaPolicy);
    wifiBootStaConnected = true;
    return true;
  }
  Serial.printf("[P4-CAN WiFi] STA join to %s failed (status %d)\n", WIFI_BOOT_STA_SSID, (int)WiFi.status());
  WiFi.disconnect(false);
  wifiClientOnFailedPure(wifiBootStaPolicy, millis());
  wifiBootStaDownSinceMs = millis();
  return false;
}

// Called from the web task about every WIFI_BOOT_STA_SERVICE_PERIOD_MS.
// Keeps NAT (NAPT) on the SoftAP only while the STA uplink is up, so AP clients
// reach the internet through the STA. Retried on failure, logged on change only.
static bool wifiBootStaNaptOn = false;
static uint32_t wifiBootStaNaptRetryMs = 0;
static void wifiBootStaUpdateNapt(bool want, uint32_t now) {
  if (want == wifiBootStaNaptOn) return;
  // Only failures back off; a change in link state is applied on the next tick.
  if ((uint32_t)(now - wifiBootStaNaptRetryMs) < WIFI_BOOT_STA_AP_RETRY_MS) return;
  if (!WiFi.AP.enableNAPT(want)) {
    wifiBootStaNaptRetryMs = now;
    Serial.printf("[P4-CAN WiFi] NAPT %s failed; retrying\n", want ? "enable" : "disable");
    return;
  }
  wifiBootStaNaptOn = want;
  Serial.printf("[P4-CAN WiFi] NAPT %s\n", want ? "on" : "off");
}

// Called from the web task about every WIFI_BOOT_STA_SERVICE_PERIOD_MS.
// AP+STA: the AP is kept up alongside the STA uplink, both when STA is connected
// and when it is down (fallback), and is retried if it failed to start.
static void wifiBootStaService() {
  if (!wifiBootStaConfigured() || !wifiBootStaHostedReady()) return;
  const uint32_t now = millis();
  const bool linkUp = (WiFi.status() == WL_CONNECTED);
  wifiBootStaConnected = linkUp;
  if (wifiClientSyncLinkPure(wifiBootStaPolicy, linkUp, now)) wifiBootStaDownSinceMs = now;

  const bool apUpNow = wifiBootStaApUp();
  if (apUpNow) wifiBootStaApFallbackStarted = true;
  const bool apDue = !apUpNow &&
      (linkUp || wifiClientApFallbackDuePure(false, true, wifiBootStaDownSinceMs, now,
                                             WIFI_CLIENT_AP_FALLBACK_MS));
  if (apDue && (uint32_t)(now - wifiBootStaApRetryMs) >= WIFI_BOOT_STA_AP_RETRY_MS) {
    wifiBootStaApRetryMs = now;
    Serial.println(linkUp ? "[P4-CAN WiFi] STA up; starting AP" : "[P4-CAN WiFi] STA link down; starting AP fallback");
    if (wifiBootStaEnsureAp()) wifiBootStaApFallbackStarted = true;
  }
  wifiBootStaUpdateNapt(linkUp && wifiBootStaApUp(), now);

  if (linkUp) return;

  if (wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTING &&
      wifiClientAttemptExpiredPure(wifiBootStaAttemptStartMs, now, WIFI_CLIENT_CONNECT_TIMEOUT_MS)) {
    WiFi.disconnect(false);
    wifiClientOnFailedPure(wifiBootStaPolicy, now);
    Serial.printf("[P4-CAN WiFi] STA reconnect to %s timed out\n", WIFI_BOOT_STA_SSID);
  }
  if (wifiClientBeginAttemptPure(wifiBootStaPolicy, now, false)) wifiBootStaBeginJoin(now);

}
