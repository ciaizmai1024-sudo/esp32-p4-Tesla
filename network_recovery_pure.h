#pragma once
#include <stdint.h>

// Tiered network recovery policy (P0-09, pure logic; no hardware access).
//
// Each fault domain maps to the smallest action that addresses it. Actions are
// rate limited per domain (exponential backoff on repeated failure). DHCP and
// Hosted restarts also share a global budget per window, which stops restart
// storms. AP restarts, uplink reconnects and DNS socket rebinds are never held by
// the budget: the AP is the management network, and refusing to restore it for
// ten minutes is worse than a restart storm that the per-domain backoff already
// limits. Whole-device reboot (L5) is not representable here: never automatic.
//
// Policy: a DNS fault never restarts the uplink, an uplink fault never rebuilds
// the AP, a DHCP fault restarts only DHCP, and Hosted-session recovery runs only
// when the driver reports it as supported.

enum RecoveryFault : uint8_t {
  RECOVERY_FAULT_DNS = 0,
  RECOVERY_FAULT_STA,
  RECOVERY_FAULT_AP,
  RECOVERY_FAULT_DHCP,
  RECOVERY_FAULT_HOSTED,
  RECOVERY_FAULT_COUNT
};

enum RecoveryAction : uint8_t {
  RECOVERY_ACT_NONE = 0,
  RECOVERY_ACT_DNS_SOCKET,       // L0: rebind the DNS responder socket
  RECOVERY_ACT_STA_RECONNECT,    // L1: reconnect the uplink
  RECOVERY_ACT_AP_RESTART,       // L2: restart the SoftAP
  RECOVERY_ACT_DHCP_RESTART,     // L2b: restart only the DHCP server
  RECOVERY_ACT_HOSTED_SESSION,   // L3: Hosted session recovery (only when supported)
  RECOVERY_ACT_WAIT,             // inside the per-domain cooldown
  RECOVERY_ACT_BUDGET_EXHAUSTED, // global action budget used for this window
  RECOVERY_ACT_UNSUPPORTED       // the driver cannot do this safely; report only
};

static constexpr uint32_t RECOVERY_BASE_COOLDOWN_MS = 5000;
static constexpr uint32_t RECOVERY_MAX_COOLDOWN_MS = 60000;
static constexpr uint32_t RECOVERY_WINDOW_MS = 600000;   // 10 minutes
static constexpr uint8_t RECOVERY_WINDOW_BUDGET = 6;     // actions per window, all domains

struct RecoveryState {
  uint32_t failures[RECOVERY_FAULT_COUNT] = {};
  uint32_t nextAllowedMs[RECOVERY_FAULT_COUNT] = {};
  uint32_t windowStartMs = 0;
  uint8_t actionsInWindow = 0;
  uint32_t totalActions = 0;
  uint32_t suppressed = 0;  // decisions refused by cooldown or budget
};

// Budgeted actions: restarts that can churn service without being the only remedy.
static inline bool recoveryIsBudgeted(RecoveryAction a) {
  return a == RECOVERY_ACT_DHCP_RESTART || a == RECOVERY_ACT_HOSTED_SESSION;
}

static inline RecoveryAction recoveryActionFor(RecoveryFault f) {
  switch (f) {
    case RECOVERY_FAULT_DNS: return RECOVERY_ACT_DNS_SOCKET;
    case RECOVERY_FAULT_STA: return RECOVERY_ACT_STA_RECONNECT;
    case RECOVERY_FAULT_AP: return RECOVERY_ACT_AP_RESTART;
    case RECOVERY_FAULT_DHCP: return RECOVERY_ACT_DHCP_RESTART;
    case RECOVERY_FAULT_HOSTED: return RECOVERY_ACT_HOSTED_SESSION;
    default: return RECOVERY_ACT_NONE;
  }
}

// Cooldown after the n-th consecutive failure: base * 2^(n-1), capped.
static inline uint32_t recoveryCooldownMs(uint32_t failures) {
  if (failures == 0) return 0;
  uint32_t cooldown = RECOVERY_BASE_COOLDOWN_MS;
  for (uint32_t i = 1; i < failures && cooldown < RECOVERY_MAX_COOLDOWN_MS; ++i) cooldown <<= 1;
  return cooldown > RECOVERY_MAX_COOLDOWN_MS ? RECOVERY_MAX_COOLDOWN_MS : cooldown;
}

// Decides whether an action may run now. Does not change state; call
// recoveryRecordAttempt() when the action is actually started.
static inline RecoveryAction recoveryDecide(const RecoveryState &s, RecoveryFault f, uint32_t nowMs,
                                            bool hostedSessionSupported) {
  if (f >= RECOVERY_FAULT_COUNT) return RECOVERY_ACT_NONE;
  if (f == RECOVERY_FAULT_HOSTED && !hostedSessionSupported) return RECOVERY_ACT_UNSUPPORTED;
  // Cooldown applies only after a recorded failure. Comparing against a zeroed
  // deadline would wrongly block every domain once millis() passes 2^31.
  if (s.failures[f] > 0 && (int32_t)(nowMs - s.nextAllowedMs[f]) < 0) return RECOVERY_ACT_WAIT;
  uint32_t used = s.actionsInWindow;
  if ((uint32_t)(nowMs - s.windowStartMs) >= RECOVERY_WINDOW_MS) used = 0;  // window rolled over
  const RecoveryAction a = recoveryActionFor(f);
  if (recoveryIsBudgeted(a) && used >= RECOVERY_WINDOW_BUDGET) return RECOVERY_ACT_BUDGET_EXHAUSTED;
  return a;
}

// Records a started attempt: opens the next cooldown window for this domain and
// consumes one unit of the global budget.
static inline void recoveryRecordAttempt(RecoveryState &s, RecoveryFault f, uint32_t nowMs) {
  if (f >= RECOVERY_FAULT_COUNT) return;
  if ((uint32_t)(nowMs - s.windowStartMs) >= RECOVERY_WINDOW_MS) {
    s.windowStartMs = nowMs;
    s.actionsInWindow = 0;
  }
  if (recoveryIsBudgeted(recoveryActionFor(f))) s.actionsInWindow++;
  s.totalActions++;
  s.failures[f]++;  // assume failure until a success is reported
  s.nextAllowedMs[f] = nowMs + recoveryCooldownMs(s.failures[f]);
}

// Reports the outcome of a started attempt. Success clears the domain's backoff.
static inline void recoveryReportOutcome(RecoveryState &s, RecoveryFault f, bool ok, uint32_t nowMs) {
  if (f >= RECOVERY_FAULT_COUNT) return;
  if (ok) {
    s.failures[f] = 0;
    s.nextAllowedMs[f] = nowMs;
  }
}

// Counts a refusal so the diagnostics show how often the policy held back.
static inline void recoveryNoteSuppressed(RecoveryState &s, RecoveryAction a) {
  if (a == RECOVERY_ACT_WAIT || a == RECOVERY_ACT_BUDGET_EXHAUSTED || a == RECOVERY_ACT_UNSUPPORTED) s.suppressed++;
}

// DHCP fault detection (L2). A DHCP server that is stopped while the SoftAP is up
// is a fault only after `threshold` consecutive observations. A freshly started AP
// may not have its DHCP server running yet, so a single sample is not enough.
static constexpr uint8_t RECOVERY_DHCP_STOPPED_THRESHOLD = 6;  // 6 x 500 ms service ticks

struct DhcpWatch {
  uint8_t stoppedStreak = 0;
};

// Returns true exactly once per detected fault; the streak restarts afterwards.
static inline bool dhcpWatchFault(DhcpWatch &w, bool apUp, bool dhcpStopped,
                                  uint8_t threshold = RECOVERY_DHCP_STOPPED_THRESHOLD) {
  if (!apUp || !dhcpStopped) {
    w.stoppedStreak = 0;
    return false;
  }
  if (w.stoppedStreak < 255) w.stoppedStreak++;
  if (w.stoppedStreak < threshold) return false;
  w.stoppedStreak = 0;
  return true;
}
