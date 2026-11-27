// Host test for can_research_capture_continuous_pure.h (no hardware, no firmware build).
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "../can_research_capture_continuous_pure.h"

static constexpr uint32_t ARCHIVE_CAP = 1048576u;  // RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY

int main() {
  // Duration bounds: 10..120 s inclusive, everything else rejected.
  assert(!researchContinuousDurationValidPure(9));
  assert(researchContinuousDurationValidPure(10));
  assert(researchContinuousDurationValidPure(RESEARCH_CONTINUOUS_DEFAULT_S));
  assert(researchContinuousDurationValidPure(60));
  assert(researchContinuousDurationValidPure(120));
  assert(!researchContinuousDurationValidPure(121));
  assert(!researchContinuousDurationValidPure(0));

  // Capacity admission at the 4000 fps planning ceiling: 120 s = 480000 frames.
  assert(researchContinuousCapacityOkPure(120, ARCHIVE_CAP));
  assert(researchContinuousCapacityOkPure(60, ARCHIVE_CAP));
  assert(!researchContinuousCapacityOkPure(120, 163840u));  // old 163,840-entry archive is too small
  assert(!researchContinuousCapacityOkPure(60, 100000u));   // 60 s needs 240000
  assert(researchContinuousCapacityOkPure(25, 100000u));    // 25 s = exactly 100000
  assert(!researchContinuousCapacityOkPure(5, ARCHIVE_CAP)); // invalid duration

  // Start: accepted when idle and admissible, rejected while active.
  ResearchContinuousState st = researchContinuousIdlePure();
  assert(!st.active);
  assert(!researchContinuousStartPure(st, 1000, 5, ARCHIVE_CAP));
  assert(!st.active);
  assert(researchContinuousStartPure(st, 1000, 60, ARCHIVE_CAP));
  assert(st.active && st.startMs == 1000u && st.durationMs == 60000u);
  assert(!researchContinuousStartPure(st, 2000, 120, ARCHIVE_CAP));  // already running
  assert(st.startMs == 1000u && st.durationMs == 60000u);            // unchanged

  // Running before the limit, stop exactly at the limit.
  assert(researchContinuousStopReasonPure(st, 1000, 0, ARCHIVE_CAP, false) == RESEARCH_CONTINUOUS_RUNNING);
  assert(researchContinuousStopReasonPure(st, 60999, 0, ARCHIVE_CAP, false) == RESEARCH_CONTINUOUS_RUNNING);
  assert(researchContinuousStopReasonPure(st, 61000, 0, ARCHIVE_CAP, false) == RESEARCH_CONTINUOUS_STOP_DURATION);
  assert(researchContinuousRemainingMsPure(st, 1000) == 60000u);
  assert(researchContinuousRemainingMsPure(st, 31000) == 30000u);
  assert(researchContinuousRemainingMsPure(st, 61000) == 0u);
  assert(researchContinuousRemainingMsPure(st, 90000) == 0u);

  // millis() rollover: start 60 s before the wrap, still expires at the limit.
  ResearchContinuousState wrap = researchContinuousIdlePure();
  const uint32_t nearWrap = 0xFFFFFFFFu - 10000u;  // 10 s before wrap
  assert(researchContinuousStartPure(wrap, nearWrap, 60, ARCHIVE_CAP));
  assert(researchContinuousStopReasonPure(wrap, nearWrap + 59999u, 0, ARCHIVE_CAP, false) ==
         RESEARCH_CONTINUOUS_RUNNING);
  assert(researchContinuousStopReasonPure(wrap, nearWrap + 60000u, 0, ARCHIVE_CAP, false) ==
         RESEARCH_CONTINUOUS_STOP_DURATION);
  assert(researchContinuousRemainingMsPure(wrap, nearWrap + 20000u) == 40000u);
  assert(researchContinuousRemainingMsPure(wrap, nearWrap + 60000u) == 0u);

  // Archive full stops early, before the time limit.
  assert(researchContinuousStopReasonPure(st, 2000, ARCHIVE_CAP - 1u, ARCHIVE_CAP, false) ==
         RESEARCH_CONTINUOUS_RUNNING);
  assert(researchContinuousStopReasonPure(st, 2000, ARCHIVE_CAP, ARCHIVE_CAP, false) ==
         RESEARCH_CONTINUOUS_STOP_ARCHIVE_FULL);

  // User stop has priority over time and capacity reasons.
  assert(researchContinuousStopReasonPure(st, 90000, ARCHIVE_CAP, ARCHIVE_CAP, true) ==
         RESEARCH_CONTINUOUS_STOP_USER);
  assert(researchContinuousStopReasonPure(st, 2000, 0, ARCHIVE_CAP, true) ==
         RESEARCH_CONTINUOUS_STOP_USER);

  // Idle state never reports a stop reason.
  ResearchContinuousState idle = researchContinuousIdlePure();
  assert(researchContinuousStopReasonPure(idle, 5000, ARCHIVE_CAP, ARCHIVE_CAP, true) ==
         RESEARCH_CONTINUOUS_RUNNING);
  assert(researchContinuousRemainingMsPure(idle, 5000) == 0u);

  std::puts("research continuous pure: OK");
  return 0;
}
