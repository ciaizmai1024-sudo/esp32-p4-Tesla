#pragma once
// Boot-time station join with AP fallback. Credentials come from the git-ignored
// wifi_boot_credentials.h when present; without it the STA step is skipped and the
// firmware behaves exactly as before (AP only).
#if __has_include("wifi_boot_credentials.h")
#include "wifi_boot_credentials.h"
#endif
#ifndef WIFI_BOOT_STA_SSID
#define WIFI_BOOT_STA_SSID ""
#endif
#ifndef WIFI_BOOT_STA_PASS
#define WIFI_BOOT_STA_PASS ""
#endif
static constexpr uint32_t WIFI_BOOT_STA_CONNECT_TIMEOUT_MS = 20000;
static bool wifiBootStaConnected = false;

// Returns true only when the configured SSID is seen in a scan and the join completes
// within the timeout. Any failure leaves the caller free to start the AP.
static bool wifiBootStaTryConnect() {
  const char *ssid = WIFI_BOOT_STA_SSID;
  if (ssid[0] == '\0') return false;
  if (!WiFi.mode(WIFI_STA)) return false;
  const int found = WiFi.scanNetworks(false, false);
  bool seen = false;
  for (int i = 0; i < found && !seen; ++i) seen = (WiFi.SSID(i) == ssid);
  WiFi.scanDelete();
  if (!seen) {
    Serial.printf("[P4-CAN WiFi] STA SSID %s not found (%d networks)\n", ssid, found);
    return false;
  }
  WiFi.begin(ssid, WIFI_BOOT_STA_PASS);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED &&
         (uint32_t)(millis() - start) < WIFI_BOOT_STA_CONNECT_TIMEOUT_MS) {
    delay(250);
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiBootStaConnected = true;
    return true;
  }
  Serial.printf("[P4-CAN WiFi] STA join to %s failed (status %d)\n", ssid, (int)WiFi.status());
  WiFi.disconnect(false);
  return false;
}
