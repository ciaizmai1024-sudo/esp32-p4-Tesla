#pragma once
#include <stdint.h>

// NAPT lifecycle for the AP+STA uplink (pure logic, no Arduino types).
//
// NAT is attached to the SoftAP network interface. When that interface stops and
// is recreated, the NAT setting is gone, so a cached "on" flag becomes stale.
// Every AP up/down transition therefore starts a new AP epoch and clears the
// cached flag. A failed enable/disable keeps the previous flag and retries after
// the caller's gap.
struct NaptPureState {
  bool on = false;          // last successfully applied NAT setting for the current epoch
  bool lastApUp = false;    // last observed SoftAP availability
  uint32_t apEpoch = 0;     // increments on every observed AP up/down transition
  uint32_t retryMs = 0;     // time of the last failed attempt (retry gate)
  uint32_t attempts = 0;    // successful applications
  uint32_t failures = 0;    // failed enable/disable calls since the last success
};

enum NaptPureStateName : uint8_t {
  NAPT_PURE_DISABLED, NAPT_PURE_ENABLED, NAPT_PURE_PENDING, NAPT_PURE_FAILED
};

// Record an observed AP availability. Any transition is a new interface lifetime.
static inline void naptPureObserveAp(NaptPureState &s, bool apUp) {
  if (apUp == s.lastApUp) return;
  s.lastApUp = apUp;
  s.apEpoch++;
  s.on = false;  // the old interface's NAT is not carried over
}

// Forget the cached setting, e.g. when the STA uplink is switched off by the user.
static inline void naptPureForceOff(NaptPureState &s) {
  s.on = false;
}

// True when a NAT call should be made now.
static inline bool naptPureShouldApply(const NaptPureState &s, bool want, uint32_t now, uint32_t retryGapMs) {
  if (want == s.on) return false;
  if (s.failures == 0) return true;
  return (uint32_t)(now - s.retryMs) >= retryGapMs;
}

// Record the outcome of an enable/disable call.
static inline void naptPureOnResult(NaptPureState &s, bool want, bool ok, uint32_t now) {
  if (!ok) {
    s.failures++;
    s.retryMs = now;
    return;
  }
  s.on = want;
  s.attempts++;
  s.failures = 0;
}

static inline NaptPureStateName naptPureState(const NaptPureState &s, bool want) {
  if (s.failures > 0) return NAPT_PURE_FAILED;
  if (want != s.on) return NAPT_PURE_PENDING;
  return s.on ? NAPT_PURE_ENABLED : NAPT_PURE_DISABLED;
}

static inline const char *naptPureStateText(NaptPureStateName n) {
  switch (n) {
    case NAPT_PURE_ENABLED: return "ENABLED";
    case NAPT_PURE_PENDING: return "PENDING";
    case NAPT_PURE_FAILED: return "FAILED";
    default: return "DISABLED";
  }
}
