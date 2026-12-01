#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include "battery_monitor_pure.h"

#ifndef BATTERY_CAPTURE_CAPACITY
#define BATTERY_CAPTURE_CAPACITY 16384u
#endif

enum BatteryCaptureRecordType : uint8_t { BATTERY_CAPTURE_CAN=0, BATTERY_CAPTURE_PHASE=1 };
struct __attribute__((packed)) BatteryCaptureRecord {
  uint32_t uptimeMs;
  uint16_t id;
  uint8_t bus, dlc, type, phase;
  uint8_t data[8];
};
static_assert(sizeof(BatteryCaptureRecord)==18,"battery capture record size changed");

struct BatteryMonitorSnapshot {
  bool packSeen, socSeen, tempSeen, minmaxSeen, limitsSeen;
  uint32_t packAgeMs, socAgeMs, tempAgeMs, minmaxAgeMs, limitsAgeMs;
  uint32_t packVoltageCentiV;
  int32_t smoothCurrentMilliA, rawCurrentMilliA, packPowerW;
  uint16_t socUiTenths, socAvgTenths, socMinTenths, socMaxTenths, bolEnergyDeciKwh;
  BatteryBolFieldStatus bolField;
  uint8_t bmsTempPct;
  int16_t packTempMinHalfC, packTempMaxHalfC, packTempAvgHalfC;
  uint16_t minBrickMilliV, maxBrickMilliV;
  uint8_t minBrickIndex, maxBrickIndex;
  uint32_t regenLimitW, dischargeLimitW;
  uint32_t energyCountersMilliKwh[4], energyCounterAgeMs[4];
  bool energyCounterSeen[4];
  int32_t moduleDischargeMilliKwh[4], moduleAcChargeMilliKwh[4];
  uint32_t moduleChargeMilliKwh[4], moduleDcChargeMilliKwh[4];
  uint32_t moduleCounterAgeMs[4][2];bool moduleCounterSeen[4][2];
  bool energyStatusSeen;
  uint32_t energyStatusAgeMs;
  uint8_t energyStatusObservedMux;
  int16_t speedCentiKph;
  uint8_t accelPct, brakeState;
  bool speedSeen, driveContextSeen;
  uint32_t speedAgeMs, driveContextAgeMs;
  uint16_t cellRawTenThousandthV[BATTERY_BRICK_CAPACITY];
  uint32_t cellAgeMs[BATTERY_BRICK_CAPACITY];
  bool cellSeen[BATTERY_BRICK_CAPACITY];
  uint16_t observedCellCount;
  uint8_t currentPhase;
};
struct BatteryCaptureMeta {
  bool available, active;
  uint32_t count, capacity, overwritten, startMs;
  uint8_t phase;
};
enum BatteryReferenceType : uint8_t { BATTERY_REF_NONE=0, BATTERY_REF_NOMINAL=1, BATTERY_REF_USABLE=2, BATTERY_REF_MEASURED=3 };
struct __attribute__((packed)) BatteryReferenceConfig { uint32_t referenceCapacityWh; uint8_t type, confirmed; };
static_assert(sizeof(BatteryReferenceConfig)==6,"battery reference config storage layout changed");
static BatteryReferenceConfig batteryReferenceConfig={};
static bool batteryReferenceLoaded=false;
static bool batteryReferenceLoad(){
  if(batteryReferenceLoaded)return batteryReferenceConfig.referenceCapacityWh!=0;
  Preferences p;
  if(!p.begin("batteryhealth",true))return false;
  if(p.getBytesLength("ref")!=sizeof(BatteryReferenceConfig)||
     p.getBytes("ref",&batteryReferenceConfig,sizeof(BatteryReferenceConfig))!=sizeof(BatteryReferenceConfig))batteryReferenceConfig={};
  p.end();batteryReferenceLoaded=true;
  if(batteryReferenceConfig.referenceCapacityWh<10000u||batteryReferenceConfig.referenceCapacityWh>200000u||
     batteryReferenceConfig.type<BATTERY_REF_NOMINAL||batteryReferenceConfig.type>BATTERY_REF_MEASURED){
    batteryReferenceConfig={};
  }
  return batteryReferenceConfig.referenceCapacityWh!=0;
}
static bool batteryReferenceSave(uint32_t referenceWh,uint8_t type,bool confirmed){
  if(referenceWh<10000u||referenceWh>200000u||type<BATTERY_REF_NOMINAL||type>BATTERY_REF_MEASURED)return false;
  Preferences p;if(!p.begin("batteryhealth",false))return false;
  const BatteryReferenceConfig next={referenceWh,type,(uint8_t)(confirmed?1u:0u)};
  const bool ok=p.putBytes("ref",&next,sizeof(next))==sizeof(next);
  p.end();if(!ok)return false;
  batteryReferenceConfig={referenceWh,type,confirmed};batteryReferenceLoaded=true;return true;
}
static inline const char *batteryReferenceTypeName(uint8_t type){
  switch(type){case BATTERY_REF_NOMINAL:return "nominal";case BATTERY_REF_USABLE:return "usable";case BATTERY_REF_MEASURED:return "measured";default:return "none";}
}

static portMUX_TYPE batteryMonitorMux=portMUX_INITIALIZER_UNLOCKED;
static BatteryMonitorSnapshot batteryMonitorState={};
static BatteryCaptureRecord *batteryCaptureRing=nullptr;
static uint32_t batteryCaptureHead=0,batteryCaptureCount=0,batteryCaptureOverwritten=0,batteryCaptureStartMs=0;
static bool batteryCaptureActive=false;
static uint8_t batteryCapturePhase=BATTERY_PHASE_IDLE;

static bool batteryCaptureEnsureBuffer() {
  if (batteryCaptureRing) return true;
  BatteryCaptureRecord *allocated=(BatteryCaptureRecord *)heap_caps_calloc(
      BATTERY_CAPTURE_CAPACITY,sizeof(BatteryCaptureRecord),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!allocated)return false;
  portENTER_CRITICAL(&batteryMonitorMux);
  if(!batteryCaptureRing)batteryCaptureRing=allocated;
  else {portEXIT_CRITICAL(&batteryMonitorMux);heap_caps_free(allocated);return true;}
  portEXIT_CRITICAL(&batteryMonitorMux);return true;
}
static bool batteryMonitorBusAllowed(uint8_t bus) {
  const char *role=p4CanRoleName(bus);
  return strcmp(role,"BODY")==0||strcmp(role,"VEHICLE")==0;
}
static void batteryCaptureAppendLocked(uint32_t now,uint8_t type,uint8_t bus,uint16_t id,uint8_t dlc,const uint8_t *data) {
  if(!batteryCaptureRing||!batteryCaptureActive)return;
  BatteryCaptureRecord &e=batteryCaptureRing[batteryCaptureHead];
  e={};e.uptimeMs=now;e.type=type;e.phase=batteryCapturePhase;e.bus=bus;e.id=id;e.dlc=dlc;
  if(data&&dlc<=8)memcpy(e.data,data,dlc);
  batteryCaptureHead=(batteryCaptureHead+1u)%BATTERY_CAPTURE_CAPACITY;
  if(batteryCaptureCount<BATTERY_CAPTURE_CAPACITY)batteryCaptureCount++;else batteryCaptureOverwritten++;
}
static void batteryMonitorIngest(uint8_t bus,uint16_t id,uint8_t dlc,const uint8_t *data,uint32_t now) {
  if(!data||dlc>8||id>0x7FFu||!batteryCanCaptureIdPure(id)||!batteryMonitorBusAllowed(bus))return;
  BatteryDecodedFrame d={};const bool decoded=batteryDecodeFramePure(id,dlc,data,d);
  portENTER_CRITICAL(&batteryMonitorMux);
  if(decoded){
    if(d.flags&BATTERY_DECODE_PACK){
      batteryMonitorState.packSeen=true;batteryMonitorState.packAgeMs=now;
      batteryMonitorState.packVoltageCentiV=d.packVoltageCentiV;
      batteryMonitorState.smoothCurrentMilliA=d.smoothCurrentMilliA;
      batteryMonitorState.rawCurrentMilliA=d.rawCurrentMilliA;
      batteryMonitorState.packPowerW=(int32_t)(((int64_t)d.packVoltageCentiV*10*d.smoothCurrentMilliA)/1000000LL);
    }
    if(d.flags&BATTERY_DECODE_SOC){
      batteryMonitorState.socSeen=true;batteryMonitorState.socAgeMs=now;
      batteryMonitorState.socUiTenths=d.socUiTenths;batteryMonitorState.socAvgTenths=d.socAvgTenths;
      batteryMonitorState.socMinTenths=d.socMinTenths;batteryMonitorState.socMaxTenths=d.socMaxTenths;
      batteryMonitorState.bolEnergyDeciKwh=d.bolEnergyDeciKwh;
      batteryBolFieldObservePure(batteryMonitorState.bolField,d.bolEnergyDeciKwh);
      batteryMonitorState.bmsTempPct=d.bmsTempPct;
    }
    if(d.flags&BATTERY_DECODE_TEMPERATURE){
      batteryMonitorState.tempSeen=true;batteryMonitorState.tempAgeMs=now;
      batteryMonitorState.packTempMinHalfC=d.packTempMinHalfC;
      batteryMonitorState.packTempMaxHalfC=d.packTempMaxHalfC;
      batteryMonitorState.packTempAvgHalfC=d.packTempAvgHalfC;
    }
    if(d.flags&BATTERY_DECODE_MINMAX_VOLTAGE){
      batteryMonitorState.minmaxSeen=true;batteryMonitorState.minmaxAgeMs=now;
      batteryMonitorState.minBrickMilliV=d.minBrickMilliV;batteryMonitorState.maxBrickMilliV=d.maxBrickMilliV;
      batteryMonitorState.minBrickIndex=d.minBrickIndex;batteryMonitorState.maxBrickIndex=d.maxBrickIndex;
    }
    if(d.flags&BATTERY_DECODE_BRICKS){
      for(uint8_t i=0;i<d.brickCount;i++){
        const uint8_t n=d.brickIndex[i];if(n>=BATTERY_BRICK_CAPACITY)continue;
        if(!batteryMonitorState.cellSeen[n])batteryMonitorState.observedCellCount++;
        batteryMonitorState.cellSeen[n]=true;batteryMonitorState.cellAgeMs[n]=now;
        batteryMonitorState.cellRawTenThousandthV[n]=d.brickVoltageTenThousandthV[i];
      }
    }
    if(d.flags&BATTERY_DECODE_ENERGY_COUNTER){
      const uint8_t n=d.energyCounterMux;
      if(n<4){batteryMonitorState.energyCounterSeen[n]=true;batteryMonitorState.energyCounterAgeMs[n]=now;
        batteryMonitorState.energyCountersMilliKwh[n]=d.energyCounterMilliKwh;}
    }
    if(d.flags&BATTERY_DECODE_MODULE_ENERGY_COUNTERS){
      const uint8_t m=d.energyModuleIndex;const uint8_t group=(d.energyModuleLowKind==BATTERY_MODULE_COUNTER_AC_CHARGE)?1u:0u;
      if(m<4u){
        batteryMonitorState.moduleCounterSeen[m][group]=true;batteryMonitorState.moduleCounterAgeMs[m][group]=now;
        if(d.energyModuleLowKind==BATTERY_MODULE_COUNTER_DISCHARGE)batteryMonitorState.moduleDischargeMilliKwh[m]=d.energyModuleLowMilliKwh;
        else if(d.energyModuleLowKind==BATTERY_MODULE_COUNTER_AC_CHARGE)batteryMonitorState.moduleAcChargeMilliKwh[m]=d.energyModuleLowMilliKwh;
        if(d.energyModuleHighKind==BATTERY_MODULE_COUNTER_CHARGE)batteryMonitorState.moduleChargeMilliKwh[m]=d.energyModuleHighMilliKwh;
        else if(d.energyModuleHighKind==BATTERY_MODULE_COUNTER_DC_CHARGE)batteryMonitorState.moduleDcChargeMilliKwh[m]=d.energyModuleHighMilliKwh;
      }
    }
    if(d.flags&BATTERY_DECODE_ENERGY_STATUS_UNVERIFIED){
      batteryMonitorState.energyStatusSeen=true;batteryMonitorState.energyStatusAgeMs=now;
      batteryMonitorState.energyStatusObservedMux=d.energyStatusObservedMux;
    }
    if(d.flags&BATTERY_DECODE_LIMITS){
      batteryMonitorState.limitsSeen=true;batteryMonitorState.limitsAgeMs=now;
      batteryMonitorState.regenLimitW=d.regenLimitW;batteryMonitorState.dischargeLimitW=d.dischargeLimitW;
    }
    if(d.flags&BATTERY_DECODE_SPEED){batteryMonitorState.speedSeen=true;batteryMonitorState.speedAgeMs=now;batteryMonitorState.speedCentiKph=d.speedCentiKph;}
    if(d.flags&BATTERY_DECODE_DRIVE_CONTEXT){batteryMonitorState.driveContextSeen=true;batteryMonitorState.driveContextAgeMs=now;
      batteryMonitorState.accelPct=d.accelPct;batteryMonitorState.brakeState=d.brakeState;}
  }
  if(batteryCanCaptureIdPure(id))batteryCaptureAppendLocked(now,BATTERY_CAPTURE_CAN,bus,id,dlc,data);
  portEXIT_CRITICAL(&batteryMonitorMux);
}
static void batteryMonitorSnapshotRead(uint32_t now,BatteryMonitorSnapshot &out) {
  portENTER_CRITICAL(&batteryMonitorMux);out=batteryMonitorState;
  for(uint8_t i=0;i<BATTERY_BRICK_CAPACITY;i++)if(out.cellSeen[i])out.cellAgeMs[i]=now-out.cellAgeMs[i];
  for(uint8_t i=0;i<4;i++)if(out.energyCounterSeen[i])out.energyCounterAgeMs[i]=now-out.energyCounterAgeMs[i];
  for(uint8_t m=0;m<4;m++)for(uint8_t g=0;g<2;g++)if(out.moduleCounterSeen[m][g])out.moduleCounterAgeMs[m][g]=now-out.moduleCounterAgeMs[m][g];
  if(out.energyStatusSeen)out.energyStatusAgeMs=now-out.energyStatusAgeMs;
  if(out.packSeen)out.packAgeMs=now-out.packAgeMs;
  if(out.socSeen)out.socAgeMs=now-out.socAgeMs;
  if(out.tempSeen)out.tempAgeMs=now-out.tempAgeMs;
  if(out.minmaxSeen)out.minmaxAgeMs=now-out.minmaxAgeMs;
  if(out.limitsSeen)out.limitsAgeMs=now-out.limitsAgeMs;
  if(out.speedSeen)out.speedAgeMs=now-out.speedAgeMs;
  if(out.driveContextSeen)out.driveContextAgeMs=now-out.driveContextAgeMs;
  out.currentPhase=batteryCapturePhase;
  portEXIT_CRITICAL(&batteryMonitorMux);
}
static bool batteryCaptureStart(uint32_t now) {
  if(!batteryCaptureEnsureBuffer())return false;
  portENTER_CRITICAL(&batteryMonitorMux);batteryCaptureHead=0;batteryCaptureCount=0;batteryCaptureOverwritten=0;
  batteryCaptureStartMs=now;batteryCapturePhase=BATTERY_PHASE_IDLE;batteryCaptureActive=true;
  batteryCaptureAppendLocked(now,BATTERY_CAPTURE_PHASE,0,0,0,nullptr);portEXIT_CRITICAL(&batteryMonitorMux);return true;
}
static void batteryCaptureStop() {portENTER_CRITICAL(&batteryMonitorMux);batteryCaptureActive=false;portEXIT_CRITICAL(&batteryMonitorMux);}
static void batteryCaptureClear() {
  portENTER_CRITICAL(&batteryMonitorMux);batteryCaptureActive=false;
  BatteryCaptureRecord *release=batteryCaptureRing;batteryCaptureRing=nullptr;
  batteryCaptureHead=batteryCaptureCount=batteryCaptureOverwritten=0;batteryCaptureStartMs=0;
  portEXIT_CRITICAL(&batteryMonitorMux);
  if(release)heap_caps_free(release);
}
static bool batteryCaptureSetPhase(uint8_t phase,uint32_t now) {
  if(phase>BATTERY_PHASE_REGEN)return false;
  portENTER_CRITICAL(&batteryMonitorMux);batteryCapturePhase=phase;
  if(batteryCaptureActive)batteryCaptureAppendLocked(now,BATTERY_CAPTURE_PHASE,0,0,0,nullptr);
  portEXIT_CRITICAL(&batteryMonitorMux);return true;
}
static void batteryCaptureMetaRead(BatteryCaptureMeta &m) {
  portENTER_CRITICAL(&batteryMonitorMux);const bool allocated=batteryCaptureRing!=nullptr;m.active=batteryCaptureActive;
  m.count=batteryCaptureCount;m.capacity=BATTERY_CAPTURE_CAPACITY;m.overwritten=batteryCaptureOverwritten;
  m.startMs=batteryCaptureStartMs;m.phase=batteryCapturePhase;portEXIT_CRITICAL(&batteryMonitorMux);
  m.available=allocated||heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)>=sizeof(BatteryCaptureRecord)*BATTERY_CAPTURE_CAPACITY;
}
static bool batteryCaptureRead(uint32_t index,BatteryCaptureRecord &out) {
  portENTER_CRITICAL(&batteryMonitorMux);
  if(!batteryCaptureRing||index>=batteryCaptureCount){portEXIT_CRITICAL(&batteryMonitorMux);return false;}
  const uint32_t oldest=(batteryCaptureHead+BATTERY_CAPTURE_CAPACITY-batteryCaptureCount)%BATTERY_CAPTURE_CAPACITY;
  out=batteryCaptureRing[(oldest+index)%BATTERY_CAPTURE_CAPACITY];portEXIT_CRITICAL(&batteryMonitorMux);return true;
}
static inline const char *batteryCapturePhaseName(uint8_t p) {
  switch(p){case BATTERY_PHASE_CHARGING:return "charging";case BATTERY_PHASE_ACCEL:return "acceleration";
    case BATTERY_PHASE_REGEN:return "regen";default:return "idle";}
}
