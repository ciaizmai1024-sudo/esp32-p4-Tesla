#include "../battery_health_pure.h"
#include <cassert>
#include <cstdio>

int main(){
  BatteryDcrInput in={};
  in.baseVoltageRaw=33216;in.loadVoltageRaw=33116; // 10 mV response
  in.baseCurrentMilliA=700;in.loadCurrentMilliA=50700; // 50 A natural step
  in.sampleDeltaMs=800;in.baselineStableMs=2000;in.baseCurrentAgeMs=100;in.loadCurrentAgeMs=50;
  in.temperatureDeltaHalfC=2;in.temperatureValid=true;in.completeCellSweep=true;in.currentStableEvent=true;
  BatteryDcrResult d=batteryHealthDcrEstimatePure(in);
  assert(d.accepted&&d.reject==BATTERY_DCR_ACCEPT&&d.resistanceMicroOhm==200u);
  in.completeCellSweep=false;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_INCOMPLETE_SWEEP);in.completeCellSweep=true;
  in.currentStableEvent=false;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_NO_STABLE_EVENT);in.currentStableEvent=true;
  in.loadCurrentMilliA=20700;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_SMALL_STEP);in.loadCurrentMilliA=50700;
  in.loadCurrentAgeMs=500;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_STALE_CURRENT);in.loadCurrentAgeMs=50;
  in.temperatureDeltaHalfC=12;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_TEMP_DELTA);in.temperatureDeltaHalfC=2;
  in.baselineStableMs=1999;assert(batteryHealthDcrEstimatePure(in).reject==BATTERY_DCR_BASELINE_UNSTABLE);in.baselineStableMs=2000;

  const uint16_t cells[]={33216,33211,33194,0};const bool valid[]={true,true,true,false};
  BatteryCellStatsPure stats=batteryHealthCellStatsPure(cells,valid,4,3);
  assert(stats.complete&&stats.count==3&&stats.minRaw==33194&&stats.maxRaw==33216&&stats.spreadRaw==22);
  assert(stats.medianRaw==33211&&stats.meanRaw==33207&&stats.stdDevRaw>0);
  assert(stats.p5Raw==33194&&stats.p95Raw==33216);

  BatteryHealthEstimate result=batteryHealthCapacityEstimatePure(30000000ULL,500,990,true,true,60000000ULL,true,true);
  assert(result.capacityAvailable&&result.sohAvailable&&result.fullCapacityMilliWh==60000000ULL&&result.sohTenthsPercent==1000);
  assert(result.quality==BATTERY_HEALTH_HIGH);
  assert(!batteryHealthCapacityEstimatePure(30000000ULL,199,990,true,true,60000000ULL,true,true).capacityAvailable);
  assert(!batteryHealthCapacityEstimatePure(30000000ULL,500,940,true,true,60000000ULL,true,true).capacityAvailable);
  assert(!batteryHealthCapacityEstimatePure(30000000ULL,500,990,true,false,60000000ULL,true,true).capacityAvailable);
  assert(batteryHealthCapacityEstimatePure(30000000ULL,500,990,true,true,60000000ULL,false,true).capacityAvailable);
  assert(!batteryHealthCapacityEstimatePure(30000000ULL,500,990,true,true,60000000ULL,true,false).sohAvailable);

  BatteryEnergyIntegrator it={};
  assert(!batteryHealthIntegratorPush(it,1000,358140,50000,true));
  assert(batteryHealthIntegratorPush(it,2000,358140,50000,true));
  assert(batteryHealthMilliAh(it)==13);
  assert(batteryHealthMilliWh(it)==4974);
  assert(!batteryHealthIntegratorPush(it,5000,358140,50000,true,2000));
  assert(it.gapCount==1);
  puts("PASS: capacity/SOH gates, LFP-neutral cell stats, DCR quality filters and fixed-point energy integration");
}
