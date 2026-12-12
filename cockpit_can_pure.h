#pragma once
#include "battery_monitor_pure.h"

// Fixed three-slot observer; never supplies inputs to any vehicle feature.
struct CockpitCanSpeedSample {
  uint32_t timestamp = 0, good = 0, bad = 0;
  int16_t centiKph = 0;
  bool valid = false;
};

static inline void cockpitCanSpeedApply(CockpitCanSpeedSample &s, uint32_t now, bool valid, int16_t speed) {
  s.timestamp = now;
  s.valid = valid;
  if (valid) {
    s.centiKph = speed;
    if (s.good != UINT32_MAX) ++s.good;
  } else if (s.bad != UINT32_MAX) ++s.bad;
}

struct CockpitCanSpeedChoice {
  int8_t bus = -1;
  bool stationary = false;
  uint32_t age = 0;
};

static inline CockpitCanSpeedChoice cockpitCanSpeedSelect(const CockpitCanSpeedSample (&samples)[3],
    uint32_t now, uint8_t onlineMask, uint8_t parkBusMask) {
  CockpitCanSpeedChoice out;
  bool stopped = false, moving = false;
  for (uint8_t i=0;i<3;++i) {
    const auto &s = samples[i];
    if (!(onlineMask & (1u<<i))) continue;
    const uint32_t age = now - s.timestamp;
    if (!s.valid || age > 2000u) continue;
    // Prefer first physical bus among fresh mirrors; never prefer a stale
    // primary over a fresh fallback. The last-good age never gets refreshed by a bad frame.
    if (out.bus < 0 || (out.age > 500u && age <= 500u) || (out.age > 500u && age < out.age)) {
      out.bus = i;
      out.age = age;
    }
    if (age <= 500u) {
      moving |= s.centiKph != 0;
      stopped |= (parkBusMask & (1u<<i)) && s.centiKph == 0;
    }
  }
  out.stationary = stopped && !moving;
  return out;
}
