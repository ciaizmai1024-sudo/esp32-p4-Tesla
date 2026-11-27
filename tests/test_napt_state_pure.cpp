// Host test for napt_state_pure.h (P0-05). Build:
// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/test_napt_state_pure.cpp
#include <cassert>
#include <cstdio>
#include "napt_state_pure.h"

static void testAppliesOnceWhenWanted() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  assert(naptPureShouldApply(s, true, 0, 5000));
  naptPureOnResult(s, true, true, 0);
  assert(s.on && s.attempts == 1);
  assert(!naptPureShouldApply(s, true, 1000, 5000));  // already on: no repeated call
  assert(naptPureState(s, true) == NAPT_PURE_ENABLED);
}

// The AP interface is recreated: a cached "on" must not survive the restart.
static void testApRestartInvalidatesCache() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  naptPureOnResult(s, true, true, 0);
  naptPureObserveAp(s, false);             // SoftAP lost
  assert(!s.on && s.apEpoch == 2);
  naptPureObserveAp(s, false);             // repeated observation is not a transition
  assert(s.apEpoch == 2);
  naptPureObserveAp(s, true);              // SoftAP back on a new interface
  assert(s.apEpoch == 3);
  assert(naptPureShouldApply(s, true, 2000, 5000));  // NAT must be re-applied
  naptPureOnResult(s, true, true, 2000);
  assert(s.on);
}

static void testFailureKeepsStateAndRetriesOnGap() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  naptPureOnResult(s, true, false, 1000);
  assert(!s.on && s.failures == 1);
  assert(naptPureState(s, true) == NAPT_PURE_FAILED);
  assert(!naptPureShouldApply(s, true, 5999, 5000));  // within the retry gap
  assert(naptPureShouldApply(s, true, 6000, 5000));
  naptPureOnResult(s, true, true, 6000);
  assert(s.on && s.failures == 0);
}

// A failed disable keeps the flag on so the caller retries instead of believing it is off.
static void testFailedDisableStaysOn() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  naptPureOnResult(s, true, true, 0);
  naptPureOnResult(s, false, false, 100);
  assert(s.on && s.failures == 1);
  assert(naptPureState(s, false) == NAPT_PURE_FAILED);
  assert(naptPureShouldApply(s, false, 5100, 5000));
}

static void testUserDisableForcesOff() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  naptPureOnResult(s, true, true, 0);
  naptPureForceOff(s);
  assert(!s.on);
  assert(!naptPureShouldApply(s, false, 0, 5000));
}

// millis() wraps: the retry gap must still be measured correctly.
static void testWraparoundRetryGap() {
  NaptPureState s;
  naptPureObserveAp(s, true);
  const uint32_t t = 0xFFFFF000u;
  naptPureOnResult(s, true, false, t);
  assert(!naptPureShouldApply(s, true, t + 4999u, 5000));
  assert(naptPureShouldApply(s, true, t + 5000u, 5000));
}

int main() {
  testAppliesOnceWhenWanted();
  testApRestartInvalidatesCache();
  testFailureKeepsStateAndRetriesOnGap();
  testFailedDisableStaysOn();
  testUserDisableForcesOff();
  testWraparoundRetryGap();
  std::puts("PASS: NAPT lifecycle (apply once, AP restart invalidation, retry gap, failed disable, user disable, wraparound)");
  return 0;
}
