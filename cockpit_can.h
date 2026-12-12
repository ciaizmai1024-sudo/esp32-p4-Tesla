#pragma once
#include "cockpit_can_pure.h"
#include "cockpit_gps_pure.h"

static_assert(P4_CAN_COUNT == 3, "Cockpit speed observer assumes three physical buses");
static portMUX_TYPE cockpitCanMux = portMUX_INITIALIZER_UNLOCKED;
static CockpitCanSpeedSample cockpitCanSpeed[3];
static CockpitGps cockpitCanGps;

// Only called from the existing RX paths after RTR/extended rejection.
static inline void cockpitCanObserveRx(uint8_t bus, uint32_t id, uint8_t dlc, const uint8_t *data, uint32_t now) {
  if ((id==0x04fu||id==0x3d9u)&&bus==P4_CHASSIS&&!activeProfileIsYl()) {
    portENTER_CRITICAL(&cockpitCanMux);
    cockpitGpsObservePure(cockpitCanGps,id,dlc,data,now);
    portEXIT_CRITICAL(&cockpitCanMux);
    return;
  }
  if (id != BATTERY_ID_SPEED || bus >= P4_CAN_COUNT) return;
  BatteryDecodedFrame d;
  const bool valid = batteryDecodeFramePure(BATTERY_ID_SPEED, dlc, data, d);
  portENTER_CRITICAL(&cockpitCanMux);
  cockpitCanSpeedApply(cockpitCanSpeed[bus], now, valid, d.speedCentiKph);
  portEXIT_CRITICAL(&cockpitCanMux);
}

static CockpitGps cockpitCanGpsRead(){
  portENTER_CRITICAL(&cockpitCanMux);
  const CockpitGps sample=cockpitCanGps;
  portEXIT_CRITICAL(&cockpitCanMux);
  return sample;
}

static void cockpitCanRead(CockpitCanSpeedSample (&out)[3]) {
  portENTER_CRITICAL(&cockpitCanMux);
  for (unsigned i=0;i<3;++i) out[i] = cockpitCanSpeed[i];
  portEXIT_CRITICAL(&cockpitCanMux);
}
