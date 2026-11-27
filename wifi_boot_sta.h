#pragma once
#include "wifi_client_pure.h"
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
static constexpr uint32_t WIFI_BOOT_STA_SERVICE_PERIOD_MS = 500;
static constexpr uint32_t WIFI_BOOT_STA_AP_RETRY_MS = 5000;
static bool wifiBootStaConnected = false;

// Defined in web_api.h, where the AP and Hosted state live.
static bool wifiBootStaHostedReady();
static bool wifiBootStaApUp();
static bool wifiBootStaEnsureAp();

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

static inline bool wifiBootStaStoreConfig(const char *ssid, const char *password, bool enabled) {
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
  wifiBootStaConfigLoaded = true;
  wifiBootStaPublishConfig(ssid, password, enabled);
  return true;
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
}

static bool wifiBootStaTryConnect() {
  if (!wifiBootStaConfigured()) return false;
  if (!WiFi.mode(WIFI_STA)) return false;
  const uint32_t startMs = millis();
  wifiClientBeginAttemptPure(wifiBootStaPolicy, startMs, true);
  const int found = WiFi.scanNetworks(false, false);
  bool seen = false;
  for (int i = 0; i < found && !seen; ++i) seen = (WiFi.SSID(i) == wifiBootStaSsid);
  WiFi.scanDelete();
  if (!seen) {
    Serial.printf("[P4-CAN WiFi] STA SSID %s not found (%d networks)\n", wifiBootStaSsid, found);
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
  Serial.printf("[P4-CAN WiFi] STA join to %s failed (status %d)\n",
                wifiBootStaSsid, (int)WiFi.status());
  WiFi.disconnect(false);
  wifiClientOnFailedPure(wifiBootStaPolicy, millis());
  wifiBootStaDownSinceMs = millis();
  return false;
}

static bool wifiBootStaNaptOn = false;
static uint32_t wifiBootStaNaptRetryMs = 0;
static void wifiBootStaUpdateNapt(bool want, uint32_t now) {
  if (want == wifiBootStaNaptOn) return;
  if ((uint32_t)(now - wifiBootStaNaptRetryMs) < WIFI_BOOT_STA_AP_RETRY_MS) return;
  if (!WiFi.AP.enableNAPT(want)) {
    wifiBootStaNaptRetryMs = now;
    Serial.printf("[P4-CAN WiFi] NAPT %s failed; retrying\n", want ? "enable" : "disable");
    return;
  }
  wifiBootStaNaptOn = want;
  Serial.printf("[P4-CAN WiFi] NAPT %s\n", want ? "on" : "off");
}

static void wifiBootStaService() {
  if (!wifiBootStaHostedReady()) return;
  const uint32_t now = millis();
  const bool configured = wifiBootStaConfigured();
  const bool linkUp = configured && (WiFi.status() == WL_CONNECTED);
  wifiBootStaConnected = linkUp;

  const bool apUpNow = wifiBootStaApUp();
  if (apUpNow) wifiBootStaApFallbackStarted = true;
  const bool apDue = !apUpNow &&
      (!configured || linkUp || wifiBootStaApFallbackStarted ||
       wifiClientApFallbackDuePure(false, true, wifiBootStaDownSinceMs, now,
                                   WIFI_CLIENT_AP_FALLBACK_MS));
  if (apDue && (uint32_t)(now - wifiBootStaApRetryMs) >= WIFI_BOOT_STA_AP_RETRY_MS) {
    wifiBootStaApRetryMs = now;
    Serial.println("[P4-CAN WiFi] AP unavailable; starting AP");
    if (wifiBootStaEnsureAp()) wifiBootStaApFallbackStarted = true;
  }

  wifiBootStaUpdateNapt(linkUp && wifiBootStaApUp(), now);
  if (!configured) return;
  if (wifiClientSyncLinkPure(wifiBootStaPolicy, linkUp, now)) wifiBootStaDownSinceMs = now;
  if (linkUp) return;

  if (wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTING &&
      wifiClientAttemptExpiredPure(wifiBootStaAttemptStartMs, now, WIFI_CLIENT_CONNECT_TIMEOUT_MS)) {
    WiFi.disconnect(false);
    wifiClientOnFailedPure(wifiBootStaPolicy, now);
    Serial.printf("[P4-CAN WiFi] STA reconnect to %s timed out\n", wifiBootStaSsid);
  }
  if (wifiClientBeginAttemptPure(wifiBootStaPolicy, now, false)) wifiBootStaBeginJoin(now);
}
