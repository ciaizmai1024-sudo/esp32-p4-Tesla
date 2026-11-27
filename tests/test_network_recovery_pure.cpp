// Host test for network_recovery_pure.h (P0-09). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/test_network_recovery_pure.cpp
#include <cassert>
#include <cstdio>
#include "network_recovery_pure.h"

static void attempt(RecoveryState &s, RecoveryFault f, uint32_t now) {
  assert(recoveryDecide(s, f, now, true) != RECOVERY_ACT_WAIT);
  recoveryRecordAttempt(s, f, now);
}

// Each domain maps to its own action; a DNS fault never restarts the uplink or AP.
static void testDomainMapping() {
  RecoveryState s;
  assert(recoveryDecide(s, RECOVERY_FAULT_DNS, 0, true) == RECOVERY_ACT_DNS_SOCKET);
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, 0, true) == RECOVERY_ACT_STA_RECONNECT);
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, 0, true) == RECOVERY_ACT_AP_RESTART);
  assert(recoveryDecide(s, RECOVERY_FAULT_DHCP, 0, true) == RECOVERY_ACT_DHCP_RESTART);
}

// Repeated failures back off: 5 s, 10 s, 20 s, 40 s, then capped at 60 s.
static void testBackoffAndCap() {
  RecoveryState s;
  uint32_t now = 0;
  const uint32_t expected[] = {5000, 10000, 20000, 40000, 60000, 60000};
  for (uint32_t i = 0; i < 6; ++i) {
    attempt(s, RECOVERY_FAULT_STA, now);
    assert(recoveryDecide(s, RECOVERY_FAULT_STA, now + expected[i] - 1, true) == RECOVERY_ACT_WAIT);
    now += expected[i];
  }
  // Uplink reconnects are not budgeted: the backoff alone governs them.
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, now, true) == RECOVERY_ACT_STA_RECONNECT);
  assert(recoveryCooldownMs(4) == 40000 && recoveryCooldownMs(5) == 60000 && recoveryCooldownMs(50) == 60000);
}

// A success clears the domain's backoff immediately.
static void testSuccessResetsBackoff() {
  RecoveryState s;
  attempt(s, RECOVERY_FAULT_STA, 0);
  attempt(s, RECOVERY_FAULT_STA, 5000);
  assert(s.failures[RECOVERY_FAULT_STA] == 2);
  recoveryReportOutcome(s, RECOVERY_FAULT_STA, true, 20000);
  assert(s.failures[RECOVERY_FAULT_STA] == 0);
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, 20000, true) == RECOVERY_ACT_STA_RECONNECT);
}

// One domain's backoff does not hold back another domain.
static void testDomainsAreIndependent() {
  RecoveryState s;
  attempt(s, RECOVERY_FAULT_DNS, 0);
  assert(recoveryDecide(s, RECOVERY_FAULT_DNS, 1000, true) == RECOVERY_ACT_WAIT);
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, 1000, true) == RECOVERY_ACT_AP_RESTART);
}

// The budget limits disruptive restarts (AP, DHCP) and refills after the window.
// Spacing of 61 s lets every domain's cooldown expire between attempts.
static void testWindowBudget() {
  RecoveryState s;
  uint32_t now = 0;
  for (uint8_t i = 0; i < RECOVERY_WINDOW_BUDGET; ++i) {
    attempt(s, (i % 2) ? RECOVERY_FAULT_DHCP : RECOVERY_FAULT_AP, now);
    now += 61000;
  }
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, now, true) == RECOVERY_ACT_BUDGET_EXHAUSTED);
  assert(recoveryDecide(s, RECOVERY_FAULT_DHCP, now, true) == RECOVERY_ACT_BUDGET_EXHAUSTED);
  // Still exhausted just before the window ends, free again after it rolls over.
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, RECOVERY_WINDOW_MS - 1, true) == RECOVERY_ACT_BUDGET_EXHAUSTED);
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, RECOVERY_WINDOW_MS, true) == RECOVERY_ACT_AP_RESTART);
  recoveryRecordAttempt(s, RECOVERY_FAULT_AP, RECOVERY_WINDOW_MS);
  assert(s.actionsInWindow == 1 && s.totalActions == RECOVERY_WINDOW_BUDGET + 1u);
}

// Non-disruptive recovery (uplink reconnect, DNS rebind) is never held by the budget.
static void testBudgetDoesNotBlockUplinkOrDns() {
  RecoveryState s;
  uint32_t now = 0;
  for (uint8_t i = 0; i < RECOVERY_WINDOW_BUDGET; ++i) {
    attempt(s, RECOVERY_FAULT_AP, now);
    now += 61000;
  }
  assert(recoveryDecide(s, RECOVERY_FAULT_AP, now, true) == RECOVERY_ACT_BUDGET_EXHAUSTED);
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, now, true) == RECOVERY_ACT_STA_RECONNECT);
  assert(recoveryDecide(s, RECOVERY_FAULT_DNS, now, true) == RECOVERY_ACT_DNS_SOCKET);
  attempt(s, RECOVERY_FAULT_STA, now);
  assert(s.actionsInWindow == RECOVERY_WINDOW_BUDGET);  // uplink attempts do not consume the budget
}

// Hosted-session recovery is refused unless the driver supports it.
static void testHostedUnsupportedIsReportOnly() {
  RecoveryState s;
  assert(recoveryDecide(s, RECOVERY_FAULT_HOSTED, 0, false) == RECOVERY_ACT_UNSUPPORTED);
  assert(recoveryDecide(s, RECOVERY_FAULT_HOSTED, 0, true) == RECOVERY_ACT_HOSTED_SESSION);
  recoveryNoteSuppressed(s, RECOVERY_ACT_UNSUPPORTED);
  assert(s.suppressed == 1 && s.totalActions == 0);
}

// Millisecond counter wraparound keeps cooldowns and the window correct.
static void testWraparound() {
  RecoveryState s;
  const uint32_t t = 0xFFFFF000u;
  attempt(s, RECOVERY_FAULT_STA, t);
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, t + 4999u, true) == RECOVERY_ACT_WAIT);
  assert(recoveryDecide(s, RECOVERY_FAULT_STA, t + 5000u, true) == RECOVERY_ACT_STA_RECONNECT);
}

// L2 DHCP: only a sustained stop with the AP up counts as a fault.
static void testDhcpWatch() {
  const int N = RECOVERY_DHCP_STOPPED_THRESHOLD;
  DhcpWatch w;
  for (int i = 0; i < N - 1; ++i) assert(!dhcpWatchFault(w, true, true));
  assert(dhcpWatchFault(w, true, true));                  // N-th consecutive stopped sample
  // Streak restarts after a detection: N-1 more stopped samples are still not a fault.
  for (int i = 0; i < N - 1; ++i) assert(!dhcpWatchFault(w, true, true));
  assert(dhcpWatchFault(w, true, true));
  // A healthy sample resets the streak.
  DhcpWatch h;
  for (int i = 0; i < N - 1; ++i) assert(!dhcpWatchFault(h, true, true));
  assert(!dhcpWatchFault(h, true, false));
  for (int i = 0; i < N - 1; ++i) assert(!dhcpWatchFault(h, true, true));
  // With the AP down, DHCP state is not a DHCP fault (the AP domain owns that).
  DhcpWatch d;
  for (int i = 0; i < 2 * N; ++i) assert(!dhcpWatchFault(d, false, true));
}

int main() {
  testDhcpWatch();
  testDomainMapping();
  testBackoffAndCap();
  testSuccessResetsBackoff();
  testDomainsAreIndependent();
  testWindowBudget();
  testBudgetDoesNotBlockUplinkOrDns();
  testHostedUnsupportedIsReportOnly();
  testWraparound();
  std::puts("PASS: network recovery policy (domain mapping, backoff cap, reset on success, budget window, unsupported Hosted, wraparound)");
  return 0;
}
