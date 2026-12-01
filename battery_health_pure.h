#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "battery_monitor_pure.h"

static constexpr uint16_t BATTERY_HEALTH_MIN_SOC_DELTA_TENTHS = 200u; // 20.0 percentage points
static constexpr uint16_t BATTERY_HEALTH_MIN_COVERAGE_PERMILLE = 950u;
static constexpr uint16_t BATTERY_HEALTH_DCR_MIN_DELTA_CURRENT_MA = 30000u;
static constexpr uint16_t BATTERY_HEALTH_DCR_BASELINE_MAX_CURRENT_MA = 10000u;
static constexpr uint16_t BATTERY_HEALTH_DCR_MIN_REST_MS = 2000u;
static constexpr uint16_t BATTERY_HEALTH_DCR_MAX_TEMP_DELTA_HALF_C = 10u;
static constexpr uint8_t BATTERY_HEALTH_DCR_MIN_SAMPLES = 5u;
static constexpr uint8_t BATTERY_HEALTH_DCR_HIGH_CONF_SAMPLES = 20u;
static constexpr uint8_t BATTERY_HEALTH_DCR_WINDOW = 16u;

enum BatteryHealthQuality : uint8_t { BATTERY_HEALTH_UNAVAILABLE=0, BATTERY_HEALTH_LOW, BATTERY_HEALTH_MEDIUM, BATTERY_HEALTH_HIGH };
enum BatteryDcrReject : uint8_t { BATTERY_DCR_ACCEPT=0, BATTERY_DCR_BAD_VOLTAGE, BATTERY_DCR_STALE_CURRENT, BATTERY_DCR_NO_BASELINE, BATTERY_DCR_SMALL_STEP, BATTERY_DCR_TIME_WINDOW, BATTERY_DCR_TEMP_DELTA, BATTERY_DCR_INCOMPLETE_SWEEP, BATTERY_DCR_NO_STABLE_EVENT, BATTERY_DCR_BASELINE_UNSTABLE, BATTERY_DCR_OUT_OF_RANGE };
struct BatteryDcrInput {
  uint16_t baseVoltageRaw, loadVoltageRaw; // DBC 0.0001 V units
  int32_t baseCurrentMilliA, loadCurrentMilliA;
  uint32_t sampleDeltaMs, baselineStableMs;
  uint16_t baseCurrentAgeMs, loadCurrentAgeMs;
  uint16_t temperatureDeltaHalfC;
  bool temperatureValid, completeCellSweep, currentStableEvent;
};
struct BatteryDcrResult { bool accepted; BatteryDcrReject reject; uint32_t resistanceMicroOhm; int32_t deltaCurrentMilliA; int32_t deltaVoltageRaw; };

static inline BatteryDcrResult batteryHealthDcrEstimatePure(const BatteryDcrInput &in) {
  BatteryDcrResult r={};
  r.reject=BATTERY_DCR_BAD_VOLTAGE;
  if(in.baseVoltageRaw<20000u||in.baseVoltageRaw>45000u||in.loadVoltageRaw<20000u||in.loadVoltageRaw>45000u)return r;
  r.reject=BATTERY_DCR_STALE_CURRENT;
  if(in.baseCurrentAgeMs>250u||in.loadCurrentAgeMs>250u)return r;
  r.reject=BATTERY_DCR_TIME_WINDOW;
  if(in.sampleDeltaMs<100u||in.sampleDeltaMs>5000u)return r;
  r.reject=BATTERY_DCR_TEMP_DELTA;
  if(!in.temperatureValid||in.temperatureDeltaHalfC>BATTERY_HEALTH_DCR_MAX_TEMP_DELTA_HALF_C)return r;
  r.reject=BATTERY_DCR_INCOMPLETE_SWEEP;if(!in.completeCellSweep)return r;
  r.reject=BATTERY_DCR_NO_STABLE_EVENT;if(!in.currentStableEvent)return r;
  r.reject=BATTERY_DCR_BASELINE_UNSTABLE;
  if(in.baselineStableMs<BATTERY_HEALTH_DCR_MIN_REST_MS)return r;
  r.reject=BATTERY_DCR_NO_BASELINE;
  if(in.baseCurrentMilliA < -(int32_t)BATTERY_HEALTH_DCR_BASELINE_MAX_CURRENT_MA ||
     in.baseCurrentMilliA >  (int32_t)BATTERY_HEALTH_DCR_BASELINE_MAX_CURRENT_MA ||
     in.loadCurrentMilliA < -1000000 || in.loadCurrentMilliA > 1000000)return r;
  const int64_t deltaCurrent=(int64_t)in.loadCurrentMilliA-in.baseCurrentMilliA;
  if(deltaCurrent<INT32_MIN||deltaCurrent>INT32_MAX){r.reject=BATTERY_DCR_OUT_OF_RANGE;return r;}
  r.deltaCurrentMilliA=(int32_t)deltaCurrent;
  r.reject=BATTERY_DCR_SMALL_STEP;
  if(r.deltaCurrentMilliA>-(int32_t)BATTERY_HEALTH_DCR_MIN_DELTA_CURRENT_MA &&
     r.deltaCurrentMilliA< (int32_t)BATTERY_HEALTH_DCR_MIN_DELTA_CURRENT_MA)return r;
  r.deltaVoltageRaw=(int32_t)in.loadVoltageRaw-(int32_t)in.baseVoltageRaw;
  if(r.deltaVoltageRaw>-2&&r.deltaVoltageRaw<2){r.reject=BATTERY_DCR_OUT_OF_RANGE;return r;}
  const uint64_t numerator=(uint64_t)(r.deltaVoltageRaw<0?-r.deltaVoltageRaw:r.deltaVoltageRaw)*100000ULL;
  const uint32_t denominator=(uint32_t)(r.deltaCurrentMilliA<0?-r.deltaCurrentMilliA:r.deltaCurrentMilliA);
  r.resistanceMicroOhm=(uint32_t)(numerator/denominator);
  r.reject=BATTERY_DCR_OUT_OF_RANGE;
  if(r.resistanceMicroOhm<10u||r.resistanceMicroOhm>50000u)return r;
  r.accepted=true;r.reject=BATTERY_DCR_ACCEPT;
  return r;
}

// Capacity estimate from a completed, direction-confirmed energy/SOC session.
// energyMilliWh is absolute measured terminal energy; result is not SOH until
// compared with an explicitly confirmed reference of the same capacity type.
struct BatteryHealthEstimate {
  bool capacityAvailable, sohAvailable;
  uint64_t fullCapacityMilliWh;
  uint16_t sohTenthsPercent;
  uint8_t quality;
};
static inline BatteryHealthEstimate batteryHealthCapacityEstimatePure(uint64_t energyMilliWh,
                                                                         uint16_t deltaSocTenths,
                                                                         uint16_t coveragePermille,
                                                                         bool completeSession,
                                                                         bool directionValidated,
                                                                         uint64_t referenceCapacityMilliWh,
                                                                         bool referenceConfirmed,
                                                                         bool referenceSameBasis) {
  BatteryHealthEstimate r={};
  if(!completeSession||!directionValidated||energyMilliWh==0||
     deltaSocTenths<BATTERY_HEALTH_MIN_SOC_DELTA_TENTHS||
     coveragePermille<BATTERY_HEALTH_MIN_COVERAGE_PERMILLE)return r;
  if(energyMilliWh>UINT64_MAX/1000ULL)return r;
  r.fullCapacityMilliWh=(energyMilliWh*1000ULL)/deltaSocTenths;
  if(r.fullCapacityMilliWh==0)return r;
  r.capacityAvailable=true;
  if(coveragePermille>=990u&&deltaSocTenths>=500u)r.quality=BATTERY_HEALTH_HIGH;
  else if(coveragePermille>=970u&&deltaSocTenths>=300u)r.quality=BATTERY_HEALTH_MEDIUM;
  else r.quality=BATTERY_HEALTH_LOW;
  if(referenceConfirmed&&referenceSameBasis&&referenceCapacityMilliWh>0&&r.fullCapacityMilliWh<=UINT64_MAX/1000ULL){
    const uint64_t soh=(r.fullCapacityMilliWh*1000ULL)/referenceCapacityMilliWh;
    if(soh<=65535ULL){r.sohTenthsPercent=(uint16_t)soh;r.sohAvailable=true;}
  }
  return r;
}

struct BatteryEnergyIntegrator {
  bool initialized;
  uint32_t lastMs;
  int32_t lastVoltageMilliV,lastCurrentMilliA;
  int64_t currentMilliAmpMs;
  int64_t energyMilliWattMs;
  uint32_t validIntervals,gapCount;
};
static inline void batteryHealthIntegratorReset(BatteryEnergyIntegrator &s) { memset(&s,0,sizeof(s)); }
static inline bool batteryHealthIntegratorPush(BatteryEnergyIntegrator &s,uint32_t nowMs,
                                                uint32_t voltageMilliV,int32_t currentMilliA,
                                                bool valid,uint32_t maxGapMs=2000u) {
  if(!valid||voltageMilliV==0){s.initialized=false;s.gapCount++;return false;}
  if(!s.initialized){s.initialized=true;s.lastMs=nowMs;s.lastVoltageMilliV=(int32_t)voltageMilliV;s.lastCurrentMilliA=currentMilliA;return false;}
  const uint32_t dt=(uint32_t)(nowMs-s.lastMs);
  if(dt==0)return false;
  if(dt>maxGapMs){s.gapCount++;s.lastMs=nowMs;s.lastVoltageMilliV=(int32_t)voltageMilliV;s.lastCurrentMilliA=currentMilliA;return false;}
  const int64_t currentAvg=((int64_t)s.lastCurrentMilliA+currentMilliA)/2;
  const int64_t power0=(int64_t)s.lastVoltageMilliV*s.lastCurrentMilliA/1000LL;
  const int64_t power1=(int64_t)voltageMilliV*currentMilliA/1000LL;
  const int64_t powerAvg=(power0+power1)/2;
  s.currentMilliAmpMs+=currentAvg*dt;
  s.energyMilliWattMs+=powerAvg*dt;
  s.lastMs=nowMs;s.lastVoltageMilliV=(int32_t)voltageMilliV;s.lastCurrentMilliA=currentMilliA;
  s.validIntervals++;
  return true;
}
static inline int64_t batteryHealthMilliAh(const BatteryEnergyIntegrator &s) { return s.currentMilliAmpMs/3600000LL; }
static inline int64_t batteryHealthMilliWh(const BatteryEnergyIntegrator &s) { return s.energyMilliWattMs/3600000LL; }

struct BatteryCellStatsPure {
  uint16_t count, minRaw, maxRaw, medianRaw, meanRaw, p5Raw, p95Raw, spreadRaw, madRaw, stdDevRaw;
  bool complete;
};
static inline uint32_t batteryHealthIsqrt64Pure(uint64_t n) {
  uint64_t bit=1ULL<<62;while(bit>n)bit>>=2;uint64_t root=0;
  while(bit){if(n>=root+bit){n-=root+bit;root=(root>>1)+bit;}else root>>=1;bit>>=2;}
  return (uint32_t)root;
}
static inline BatteryCellStatsPure batteryHealthCellStatsPure(const uint16_t *raw,const bool *valid,
                                                                uint16_t count,uint16_t expected) {
  BatteryCellStatsPure out={};uint16_t v[BATTERY_BRICK_CAPACITY];
  if(!raw||!valid||count>BATTERY_BRICK_CAPACITY||expected==0||expected>BATTERY_BRICK_CAPACITY)return out;
  for(uint16_t i=0;i<count;i++)if(valid[i]&&raw[i]>0u&&raw[i]<=45000u)v[out.count++]=raw[i];
  if(out.count==0)return out;
  for(uint16_t i=1;i<out.count;i++){uint16_t x=v[i],j=i;while(j&&v[j-1]>x){v[j]=v[j-1];--j;}v[j]=x;}
  out.minRaw=v[0];out.maxRaw=v[out.count-1];out.medianRaw=v[out.count/2];
  uint32_t p5Index=((uint32_t)out.count*5u+99u)/100u,p95Index=((uint32_t)out.count*95u+99u)/100u;
  if(!p5Index)p5Index=1u;
  if(p95Index>out.count)p95Index=out.count;
  out.p5Raw=v[p5Index-1u];out.p95Raw=v[p95Index-1u];
  out.spreadRaw=(uint16_t)(out.maxRaw-out.minRaw);out.complete=out.count==expected;
  uint64_t sum=0;for(uint16_t i=0;i<out.count;i++)sum+=v[i];out.meanRaw=(uint16_t)(sum/out.count);
  uint64_t squared=0;for(uint16_t i=0;i<out.count;i++){const int32_t d=(int32_t)v[i]-out.meanRaw;squared+=(uint64_t)(d<0?-d:d)*(uint64_t)(d<0?-d:d);}
  out.stdDevRaw=(uint16_t)batteryHealthIsqrt64Pure(squared/out.count);
  uint16_t deviations[BATTERY_BRICK_CAPACITY];for(uint16_t i=0;i<out.count;i++)deviations[i]=(uint16_t)(v[i]>out.medianRaw?v[i]-out.medianRaw:out.medianRaw-v[i]);
  for(uint16_t i=1;i<out.count;i++){uint16_t x=deviations[i],j=i;while(j&&deviations[j-1]>x){deviations[j]=deviations[j-1];--j;}deviations[j]=x;}
  out.madRaw=deviations[out.count/2];return out;
}
