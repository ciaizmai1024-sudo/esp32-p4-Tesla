#pragma once
#include <stdint.h>

// Pure policy for a continuous RAW research capture (RX only, never transmits).
// The recorder owns the archive; this header only decides duration limits,
// capacity admission and the stop reason. Times use millis()-style uint32_t and
// are compared with wrap-safe subtraction.

static constexpr uint32_t RESEARCH_CONTINUOUS_MIN_S = 10u;
static constexpr uint32_t RESEARCH_CONTINUOUS_DEFAULT_S = 60u;
static constexpr uint32_t RESEARCH_CONTINUOUS_MAX_S = 120u;
// Planning ceiling for admission only. A bench run filled 163,840 frames in under
// 60 s (>2,700 frames/s); 4000 frames/s keeps admission conservative.
static constexpr uint32_t RESEARCH_CONTINUOUS_PLANNING_FPS = 4000u;

enum ResearchContinuousStop : uint8_t {
  RESEARCH_CONTINUOUS_RUNNING = 0,
  RESEARCH_CONTINUOUS_STOP_DURATION = 1,
  RESEARCH_CONTINUOUS_STOP_ARCHIVE_FULL = 2,
  RESEARCH_CONTINUOUS_STOP_USER = 3
};

struct ResearchContinuousState {
  bool active;
  uint32_t startMs;
  uint32_t durationMs;
};

static inline bool researchContinuousDurationValidPure(uint32_t seconds) {
  return seconds >= RESEARCH_CONTINUOUS_MIN_S && seconds <= RESEARCH_CONTINUOUS_MAX_S;
}

// A run is admitted only if its planned frame count fits the archive.
static inline bool researchContinuousCapacityOkPure(uint32_t seconds, uint32_t archiveCapacity) {
  if (!researchContinuousDurationValidPure(seconds)) return false;
  const uint64_t planned = (uint64_t)seconds * RESEARCH_CONTINUOUS_PLANNING_FPS;
  return planned <= archiveCapacity;
}

static inline ResearchContinuousState researchContinuousIdlePure() {
  ResearchContinuousState s = {false, 0, 0};
  return s;
}

// Returns true when the run starts. Rejects an invalid duration, a run already
// active, or a duration the archive cannot hold.
static inline bool researchContinuousStartPure(ResearchContinuousState &state, uint32_t now,
                                               uint32_t seconds, uint32_t archiveCapacity) {
  if (state.active) return false;
  if (!researchContinuousCapacityOkPure(seconds, archiveCapacity)) return false;
  state.active = true;
  state.startMs = now;
  state.durationMs = seconds * 1000u;
  return true;
}

// Evaluate the stop condition. The user stop wins over the others so a manual
// stop is reported as such even if the time limit has also expired.
static inline ResearchContinuousStop researchContinuousStopReasonPure(
    const ResearchContinuousState &state, uint32_t now, uint32_t archiveCount,
    uint32_t archiveCapacity, bool userStopRequested) {
  if (!state.active) return RESEARCH_CONTINUOUS_RUNNING;
  if (userStopRequested) return RESEARCH_CONTINUOUS_STOP_USER;
  if (archiveCount >= archiveCapacity) return RESEARCH_CONTINUOUS_STOP_ARCHIVE_FULL;
  if ((uint32_t)(now - state.startMs) >= state.durationMs) return RESEARCH_CONTINUOUS_STOP_DURATION;
  return RESEARCH_CONTINUOUS_RUNNING;
}

// Remaining time for the status page; 0 when inactive or expired.
static inline uint32_t researchContinuousRemainingMsPure(const ResearchContinuousState &state, uint32_t now) {
  if (!state.active) return 0;
  const uint32_t elapsed = (uint32_t)(now - state.startMs);
  return elapsed >= state.durationMs ? 0 : state.durationMs - elapsed;
}
