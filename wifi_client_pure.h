#pragma once
#include <stddef.h>
#include <stdint.h>

// Pure policy for the optional Wi-Fi client (STA) and the domain allowlist.
// No Arduino, ESP-IDF or NVS calls here: the firmware owns the radio, storage
// and clock, and feeds this header plain values so it can be tested on the host.
// Times are millis()-style uint32_t and compared with wrap-safe subtraction.
// Plan: docs/plans/wifi-client-nat-allowlist.md (sections 4.1, 4.3, 5, 7.1).

static constexpr size_t WIFI_CLIENT_SSID_MAX_LEN = 32u;
static constexpr size_t WIFI_CLIENT_PASS_MIN_LEN = 8u;   // WPA passphrase minimum
static constexpr size_t WIFI_CLIENT_PASS_MAX_LEN = 63u;  // WPA passphrase maximum
static constexpr size_t WIFI_CLIENT_DOMAIN_MAX_LEN = 253u;
static constexpr size_t WIFI_CLIENT_LABEL_MAX_LEN = 63u;
static constexpr size_t WIFI_CLIENT_ALLOW_MAX_ENTRIES = 64u;
// Buffer size callers must provide to wifiClientDomainNormalizePure().
static constexpr size_t WIFI_CLIENT_DOMAIN_BUF_LEN = WIFI_CLIENT_DOMAIN_MAX_LEN + 1u;

// ---------------------------------------------------------------------------
// Credential validation
// ---------------------------------------------------------------------------

static inline bool wifiClientControlCharPure(unsigned char c) {
  return c < 0x20u || c == 0x7Fu;
}

// SSID: 1..32 bytes, no control characters. Non-ASCII bytes are passed through.
static inline bool wifiClientSsidValidPure(const char *ssid, size_t len) {
  if (ssid == nullptr || len == 0 || len > WIFI_CLIENT_SSID_MAX_LEN) return false;
  for (size_t i = 0; i < len; i++) {
    if (wifiClientControlCharPure((unsigned char)ssid[i])) return false;
  }
  return true;
}

// Password: empty (open network) or 8..63 bytes, no control characters.
static inline bool wifiClientPasswordValidPure(const char *pass, size_t len) {
  if (len == 0) return true;
  if (pass == nullptr || len < WIFI_CLIENT_PASS_MIN_LEN || len > WIFI_CLIENT_PASS_MAX_LEN) return false;
  for (size_t i = 0; i < len; i++) {
    if (wifiClientControlCharPure((unsigned char)pass[i])) return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Reconnect retry cadence
// ---------------------------------------------------------------------------

// A failed directed association schedules a fixed 30 s retry interval.
static constexpr uint32_t WIFI_CLIENT_RETRY_INTERVAL_MS = 30000u;
static inline uint32_t wifiClientBackoffMsPure(uint32_t priorFailures) {
  (void)priorFailures;
  return WIFI_CLIENT_RETRY_INTERVAL_MS;
}

// ---------------------------------------------------------------------------
// STA state machine
// ---------------------------------------------------------------------------

enum WifiClientPhase : uint8_t {
  WIFI_CLIENT_NO_CREDENTIALS = 0,  // nothing saved in NVS
  WIFI_CLIENT_DISCONNECTED = 1,    // credentials saved, no attempt running or pending
  WIFI_CLIENT_CONNECTING = 2,      // association in progress
  WIFI_CLIENT_CONNECTED = 3,       // associated and has an IP
  WIFI_CLIENT_RETRY_WAIT = 4       // failed or dropped; waiting for nextAttemptMs
};

struct WifiClientState {
  WifiClientPhase phase;
  bool hasCredentials;
  bool autoConnect;      // start by itself at boot / after a drop from DISCONNECTED
  uint8_t failures;      // consecutive failures since the last successful connect
  uint32_t nextAttemptMs;
};

// Wrap-safe "now >= t".
static inline bool wifiClientTimeReachedPure(uint32_t now, uint32_t t) {
  return (int32_t)(now - t) >= 0;
}

static inline WifiClientState wifiClientInitPure(bool hasCredentials, bool autoConnect) {
  WifiClientState s;
  s.phase = hasCredentials ? WIFI_CLIENT_DISCONNECTED : WIFI_CLIENT_NO_CREDENTIALS;
  s.hasCredentials = hasCredentials;
  s.autoConnect = hasCredentials && autoConnect;
  s.failures = 0;
  s.nextAttemptMs = 0;
  return s;
}

// New credentials saved. The caller must drop any current association first;
// this only records the desired state, so the next attempt uses the new SSID.
static inline void wifiClientSaveCredentialsPure(WifiClientState &s, bool autoConnect) {
  s.hasCredentials = true;
  s.autoConnect = autoConnect;
  s.phase = WIFI_CLIENT_DISCONNECTED;
  s.failures = 0;
  s.nextAttemptMs = 0;
}

// Credentials erased. The caller must disconnect the radio.
static inline void wifiClientForgetPure(WifiClientState &s) {
  s.hasCredentials = false;
  s.autoConnect = false;
  s.phase = WIFI_CLIENT_NO_CREDENTIALS;
  s.failures = 0;
  s.nextAttemptMs = 0;
}

// Returns true when the caller should start an association now.
// manual = a web request asked for a connect (ignores auto flag and retry timer).
// Automatic attempts need autoConnect (from DISCONNECTED) or a due retry (from RETRY_WAIT).
static inline bool wifiClientBeginAttemptPure(WifiClientState &s, uint32_t now, bool manual) {
  if (!s.hasCredentials) return false;
  if (s.phase == WIFI_CLIENT_CONNECTING || s.phase == WIFI_CLIENT_CONNECTED) return false;
  if (s.phase == WIFI_CLIENT_RETRY_WAIT) {
    if (!manual && !wifiClientTimeReachedPure(now, s.nextAttemptMs)) return false;
  } else if (s.phase == WIFI_CLIENT_DISCONNECTED) {
    if (!manual && !s.autoConnect) return false;
  } else {
    return false;
  }
  s.phase = WIFI_CLIENT_CONNECTING;
  return true;
}

// Returns true when a CONNECTING state became CONNECTED.
static inline bool wifiClientOnConnectedPure(WifiClientState &s) {
  if (s.phase != WIFI_CLIENT_CONNECTING) return false;
  s.phase = WIFI_CLIENT_CONNECTED;
  s.failures = 0;
  s.nextAttemptMs = 0;
  return true;
}

// An attempt failed. Schedules the next attempt using the current failure count.
static inline bool wifiClientOnFailedPure(WifiClientState &s, uint32_t now) {
  if (s.phase != WIFI_CLIENT_CONNECTING) return false;
  s.nextAttemptMs = now + wifiClientBackoffMsPure(s.failures);
  if (s.failures < 255u) s.failures++;
  s.phase = WIFI_CLIENT_RETRY_WAIT;
  return true;
}

// An established link dropped. Reconnect on the same fixed retry cadence.
static inline bool wifiClientOnLostPure(WifiClientState &s, uint32_t now) {
  if (s.phase != WIFI_CLIENT_CONNECTED) return false;
  s.failures = 0;
  s.nextAttemptMs = now + wifiClientBackoffMsPure(0u);
  s.phase = WIFI_CLIENT_RETRY_WAIT;
  return true;
}

// Reschedule a failed/dropped STA attempt on a fixed cadence without scanning
// while an association attempt is still in flight. If processing overruns the
// period, wait one complete interval instead of launching back-to-back attempts.
static inline void wifiClientSchedulePeriodicRetryPure(WifiClientState &s,uint32_t now,
                                                        uint32_t attemptStartMs,uint32_t intervalMs) {
  if(s.phase!=WIFI_CLIENT_RETRY_WAIT||!s.hasCredentials||intervalMs==0)return;
  uint32_t due=attemptStartMs+intervalMs;
  if(wifiClientTimeReachedPure(now,due))due=now+intervalMs;
  s.nextAttemptMs=due;
}

static constexpr uint32_t WIFI_CLIENT_CONNECT_TIMEOUT_MS = 20000u;
// How long the STA link may stay down before the AP fallback is started.
static constexpr uint32_t WIFI_CLIENT_AP_FALLBACK_MS = 30000u;

// Reconciles the state machine with the radio link, which the firmware polls.
// A link that comes up moves any state to CONNECTED. A link that goes down while
// CONNECTED schedules the first reconnect step. Returns true only when that drop
// just happened, so the caller can start its down-time clock.
static inline bool wifiClientSyncLinkPure(WifiClientState &s, bool linkUp, uint32_t now) {
  if (linkUp) {
    if (s.phase != WIFI_CLIENT_CONNECTED && s.phase != WIFI_CLIENT_NO_CREDENTIALS) {
      s.phase = WIFI_CLIENT_CONNECTED;
      s.failures = 0;
      s.nextAttemptMs = 0;
    }
    return false;
  }
  return wifiClientOnLostPure(s, now);
}

// A connect attempt that has run for timeoutMs without a link counts as failed.
static inline bool wifiClientAttemptExpiredPure(uint32_t startMs, uint32_t now, uint32_t timeoutMs) {
  return (uint32_t)(now - startMs) >= timeoutMs;
}

// The AP is needed when the STA link has been down for graceMs and no AP is up.
static inline bool wifiClientApFallbackDuePure(bool apUp, bool linkDown, uint32_t downSinceMs,
                                               uint32_t now, uint32_t graceMs) {
  if (apUp || !linkDown) return false;
  return (uint32_t)(now - downSinceMs) >= graceMs;
}

// ---------------------------------------------------------------------------
// Domain normalisation and allowlist matching
// ---------------------------------------------------------------------------

static inline bool wifiClientIsSpacePure(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static inline char wifiClientLowerPure(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

// Trim ASCII whitespace, drop one trailing dot, lowercase, and validate as a
// hostname with at least one dot (a bare TLD such as "com" is rejected because
// it would match almost everything). Only [a-z0-9-.] are allowed, so wildcards
// and underscores are rejected. outCap must be WIFI_CLIENT_DOMAIN_BUF_LEN.
// Output is NUL-terminated. Returns false for any invalid input.
static inline bool wifiClientDomainNormalizePure(const char *in, size_t inLen, char *out, size_t outCap,
                                                 size_t *outLen) {
  if (in == nullptr || out == nullptr || outCap < WIFI_CLIENT_DOMAIN_BUF_LEN) return false;
  size_t b = 0, e = inLen;
  while (b < e && wifiClientIsSpacePure(in[b])) b++;
  while (e > b && wifiClientIsSpacePure(in[e - 1])) e--;
  if (e > b && in[e - 1] == '.') e--;
  const size_t n = e - b;
  if (n == 0 || n > WIFI_CLIENT_DOMAIN_MAX_LEN) return false;

  size_t labelLen = 0;
  bool sawDot = false;
  char prev = 0;
  for (size_t i = 0; i < n; i++) {
    const char c = wifiClientLowerPure(in[b + i]);
    if (c == '.') {
      if (labelLen == 0 || prev == '-') return false;  // empty label or label ends with '-'
      sawDot = true;
      labelLen = 0;
    } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
      if (c == '-' && labelLen == 0) return false;      // label starts with '-'
      labelLen++;
      if (labelLen > WIFI_CLIENT_LABEL_MAX_LEN) return false;
    } else {
      return false;
    }
    out[i] = c;
    prev = c;
  }
  if (labelLen == 0 || prev == '-' || !sawDot) return false;
  out[n] = '\0';
  if (outLen != nullptr) *outLen = n;
  return true;
}

// Case-insensitive equality of two normalised names of known length.
static inline bool wifiClientNameEqualPure(const char *a, size_t an, const char *b, size_t bn) {
  if (an != bn) return false;
  for (size_t i = 0; i < an; i++) {
    if (wifiClientLowerPure(a[i]) != wifiClientLowerPure(b[i])) return false;
  }
  return true;
}

// Iterates newline-separated entries. Blank lines are skipped.
// Call with *pos = 0 first; returns false when the list is exhausted.
static inline bool wifiClientNextLinePure(const char *list, size_t listLen, size_t *pos, const char **line,
                                          size_t *lineLen) {
  size_t p = *pos;
  while (p < listLen) {
    size_t start = p;
    while (p < listLen && list[p] != '\n') p++;
    size_t end = p;
    if (p < listLen) p++;  // skip '\n'
    size_t b = start, e = end;
    while (b < e && wifiClientIsSpacePure(list[b])) b++;
    while (e > b && wifiClientIsSpacePure(list[e - 1])) e--;
    if (e > b) {
      *pos = p;
      *line = list + b;
      *lineLen = e - b;
      return true;
    }
  }
  *pos = listLen;
  return false;
}

// Validates a full allowlist (newline-separated, stored in NVS as `allow`).
// Every non-blank line must be a valid domain and the count must not exceed
// WIFI_CLIENT_ALLOW_MAX_ENTRIES. An empty list is valid.
static inline bool wifiClientAllowlistValidPure(const char *list, size_t listLen) {
  if (listLen == 0) return true;
  if (list == nullptr) return false;
  size_t pos = 0, count = 0;
  const char *line = nullptr;
  size_t lineLen = 0;
  char buf[WIFI_CLIENT_DOMAIN_BUF_LEN];
  while (wifiClientNextLinePure(list, listLen, &pos, &line, &lineLen)) {
    if (!wifiClientDomainNormalizePure(line, lineLen, buf, sizeof(buf), nullptr)) return false;
    if (++count > WIFI_CLIENT_ALLOW_MAX_ENTRIES) return false;
  }
  return true;
}

// True when the query name is an allowed entry or a subdomain of one.
// "a.example.com" matches "example.com"; "badexample.com" does not.
// Matching is case-insensitive and ignores a trailing dot. Invalid query names
// are never allowed (fail closed).
static inline bool wifiClientDomainAllowedPure(const char *query, size_t queryLen, const char *list,
                                               size_t listLen) {
  char qbuf[WIFI_CLIENT_DOMAIN_BUF_LEN];
  size_t qn = 0;
  if (!wifiClientDomainNormalizePure(query, queryLen, qbuf, sizeof(qbuf), &qn)) return false;
  if (list == nullptr || listLen == 0) return false;

  size_t pos = 0;
  const char *line = nullptr;
  size_t ln = 0;
  char ebuf[WIFI_CLIENT_DOMAIN_BUF_LEN];
  while (wifiClientNextLinePure(list, listLen, &pos, &line, &ln)) {
    size_t en = 0;
    if (!wifiClientDomainNormalizePure(line, ln, ebuf, sizeof(ebuf), &en)) continue;
    if (wifiClientNameEqualPure(qbuf, qn, ebuf, en)) return true;
    if (qn > en + 1u && qbuf[qn - en - 1u] == '.' &&
        wifiClientNameEqualPure(qbuf + (qn - en), en, ebuf, en)) {
      return true;
    }
  }
  return false;
}
