#pragma once
#include <stdint.h>
#include <stddef.h>

// Read-only Tesla Model 3/Y signal subset. The 0x132, 0x332 and 0x401
// layouts are cross-checked against the supplied captures and the MIT
// community Model3CAN.dbc (Josh Wardell, pinned in docs/network/BATTERY_CAN_ANALYSIS.md).
static constexpr uint8_t BATTERY_BRICK_CAPACITY = 111;
static constexpr uint16_t BATTERY_ID_PACK_VA = 0x132;
static constexpr uint16_t BATTERY_ID_STATUS = 0x212;
static constexpr uint16_t BATTERY_ID_POWER_LIMITS = 0x252;
static constexpr uint16_t BATTERY_ID_SPEED = 0x257;
static constexpr uint16_t BATTERY_ID_PACK_LIMITS = 0x2D2;
static constexpr uint16_t BATTERY_ID_SOC = 0x292;
static constexpr uint16_t BATTERY_ID_THERMAL = 0x312;
static constexpr uint16_t BATTERY_ID_COOLANT = 0x241;
static constexpr uint16_t BATTERY_ID_VCFRONT_STATUS = 0x2E1;
static constexpr uint16_t BATTERY_ID_VCFRONT_VEHICLE_STATUS = 0x3A1;
static constexpr uint16_t BATTERY_ID_BRICK_MINMAX = 0x332;
static constexpr uint16_t BATTERY_ID_ENERGY = 0x352;
static constexpr uint16_t BATTERY_ID_ENERGY_COUNTERS = 0x3F2;
static constexpr uint16_t BATTERY_ID_BRICK_VOLTAGES = 0x401;
static constexpr uint16_t BATTERY_ID_DRIVE_STATUS = 0x118;
static constexpr uint16_t BATTERY_ID_BRAKE_STATUS = 0x145;

enum BatteryDecodedFlags : uint32_t {
  BATTERY_DECODE_NONE=0, BATTERY_DECODE_PACK=1u<<0, BATTERY_DECODE_SOC=1u<<1,
  BATTERY_DECODE_TEMPERATURE=1u<<2, BATTERY_DECODE_MINMAX_VOLTAGE=1u<<3,
  BATTERY_DECODE_BRICKS=1u<<4, BATTERY_DECODE_ENERGY_COUNTER=1u<<5,
  BATTERY_DECODE_LIMITS=1u<<6, BATTERY_DECODE_SPEED=1u<<7,
  BATTERY_DECODE_DRIVE_CONTEXT=1u<<8, BATTERY_DECODE_ENERGY_STATUS_UNVERIFIED=1u<<9,
  BATTERY_DECODE_MODULE_ENERGY_COUNTERS=1u<<10
};
enum BatteryEnergyModuleCounterKind : uint8_t {
  BATTERY_MODULE_COUNTER_DISCHARGE=0, BATTERY_MODULE_COUNTER_CHARGE=1,
  BATTERY_MODULE_COUNTER_AC_CHARGE=2, BATTERY_MODULE_COUNTER_DC_CHARGE=3
};
enum BatteryEnergyCounterMux : uint8_t {
  BATTERY_ENERGY_AC_CHARGE=0, BATTERY_ENERGY_DC_CHARGE=1,
  BATTERY_ENERGY_REGEN=2, BATTERY_ENERGY_DRIVE_DISCHARGE=3
};
enum BatteryCapturePhase : uint8_t {
  BATTERY_PHASE_IDLE=0, BATTERY_PHASE_CHARGING=1,
  BATTERY_PHASE_ACCEL=2, BATTERY_PHASE_REGEN=3
};
struct BatteryBolFieldStatus {
  bool seen, valid, inconsistent;
  uint16_t referenceDeciKwh, lastObservedDeciKwh;
};
static inline void batteryBolFieldObservePure(BatteryBolFieldStatus &s,uint16_t valueDeciKwh) {
  if(!s.seen){
    s.seen=true;s.referenceDeciKwh=valueDeciKwh;
    s.valid=valueDeciKwh>=100u&&valueDeciKwh<1023u;
  }else if(valueDeciKwh>s.referenceDeciKwh+5u||s.referenceDeciKwh>valueDeciKwh+5u){
    s.inconsistent=true;s.valid=false;
  }
  if(valueDeciKwh>=1023u){s.valid=false;s.inconsistent=true;}
  s.lastObservedDeciKwh=valueDeciKwh;
}
struct BatteryDecodedFrame {
  uint32_t flags;
  uint32_t packVoltageCentiV;
  int32_t smoothCurrentMilliA, rawCurrentMilliA;
  uint16_t socUiTenths, socAvgTenths, socMinTenths, socMaxTenths, bolEnergyDeciKwh;
  uint8_t bmsTempPct;
  int16_t packTempMinHalfC, packTempMaxHalfC, packTempAvgHalfC;
  uint16_t minBrickMilliV, maxBrickMilliV;
  uint8_t minBrickIndex, maxBrickIndex;
  uint8_t brickCount;
  uint8_t brickIndex[3];
  uint16_t brickVoltageTenThousandthV[3];
  uint8_t energyCounterMux, energyStatusObservedMux, energyModuleIndex;
  uint8_t energyModuleLowKind, energyModuleHighKind;
  int32_t energyModuleLowMilliKwh;
  uint32_t energyModuleHighMilliKwh;
  uint32_t energyCounterMilliKwh;
  uint32_t regenLimitW, dischargeLimitW;
  int16_t speedCentiKph;
  uint8_t accelPct;
  uint8_t brakeState;
};

static inline uint32_t batteryReadBitsLE(const uint8_t *d,uint8_t start,uint8_t len,uint8_t dlc=8u) {
  uint64_t bits=0; for(uint8_t i=0;i<dlc&&i<8u;i++)bits|=(uint64_t)d[i]<<(8u*i);
  return (uint32_t)((bits>>start)&((1ULL<<len)-1ULL));
}
static inline bool batteryCanCaptureIdPure(uint16_t id) {
  switch(id) {
    case BATTERY_ID_PACK_VA: case BATTERY_ID_STATUS: case BATTERY_ID_POWER_LIMITS:
    case BATTERY_ID_SPEED: case BATTERY_ID_PACK_LIMITS: case BATTERY_ID_SOC:
    case BATTERY_ID_THERMAL: case BATTERY_ID_COOLANT: case BATTERY_ID_VCFRONT_STATUS:
    case BATTERY_ID_VCFRONT_VEHICLE_STATUS: case BATTERY_ID_BRICK_MINMAX: case BATTERY_ID_ENERGY: case BATTERY_ID_ENERGY_COUNTERS:
    case BATTERY_ID_BRICK_VOLTAGES: case BATTERY_ID_DRIVE_STATUS: case BATTERY_ID_BRAKE_STATUS:
      return true;
    default: return false;
  }
}
static inline bool batteryDecodeFramePure(uint16_t id,uint8_t dlc,const uint8_t *d,
                                          BatteryDecodedFrame &out) {
  out={}; if(!d)return false;
  if(id==BATTERY_ID_PACK_VA && dlc>=6){
    const int16_t smooth=(int16_t)((uint16_t)d[2]|((uint16_t)d[3]<<8));
    const int16_t raw=(int16_t)((uint16_t)d[4]|((uint16_t)d[5]<<8));
    out.packVoltageCentiV=(uint32_t)d[0]|((uint32_t)d[1]<<8);
    out.smoothCurrentMilliA=-(int32_t)smooth*100;
    out.rawCurrentMilliA=-(int32_t)raw*50+822000;
    if(out.packVoltageCentiV<20000u||out.packVoltageCentiV>50000u)return false;
    out.flags|=BATTERY_DECODE_PACK;
  }else if(id==BATTERY_ID_SOC && dlc>=8){
    const uint32_t socMin=batteryReadBitsLE(d,0,10),socUi=batteryReadBitsLE(d,10,10);
    const uint32_t socMax=batteryReadBitsLE(d,20,10),socAvg=batteryReadBitsLE(d,30,10);
    const uint32_t bol=batteryReadBitsLE(d,40,10),tempPct=batteryReadBitsLE(d,50,8);
    if(socMin>1000u||socUi>1000u||socMax>1000u||socAvg>1000u||tempPct>250u)return false;
    out.socMinTenths=(uint16_t)socMin;out.socUiTenths=(uint16_t)socUi;
    out.socMaxTenths=(uint16_t)socMax;out.socAvgTenths=(uint16_t)socAvg;
    out.bolEnergyDeciKwh=(uint16_t)bol;out.bmsTempPct=(uint8_t)tempPct;
    out.flags|=BATTERY_DECODE_SOC;
  }else if(id==BATTERY_ID_BRICK_MINMAX && dlc>=6){
    const uint8_t mux=d[0]&3u;
    if(mux==0){
      out.packTempMaxHalfC=(int16_t)d[2]-80;
      out.packTempMinHalfC=(int16_t)d[3]-80;
      out.packTempAvgHalfC=(int16_t)d[4]-80;
      out.flags|=BATTERY_DECODE_TEMPERATURE;
    }else if(mux==1){
      const uint16_t maxRaw=(uint16_t)(batteryReadBitsLE(d,2,12,dlc));
      const uint16_t minRaw=(uint16_t)(batteryReadBitsLE(d,16,12,dlc));
      if(maxRaw==0u||maxRaw>2500u||minRaw==0u||minRaw>2500u)return false;
      out.maxBrickMilliV=(uint16_t)(maxRaw*2u);out.minBrickMilliV=(uint16_t)(minRaw*2u);
      out.maxBrickIndex=(uint8_t)(batteryReadBitsLE(d,32,7,dlc)+1u);
      out.minBrickIndex=(uint8_t)(batteryReadBitsLE(d,40,7,dlc)+1u);
      out.flags|=BATTERY_DECODE_MINMAX_VOLTAGE;
    }else return false;
  }else if(id==BATTERY_ID_BRICK_VOLTAGES && dlc==8){
    const uint8_t mux=d[0]; if(mux>36u)return false;
    uint8_t indices[3];
    if(mux==11u){indices[0]=34u;indices[1]=33u;indices[2]=35u;}
    else {indices[0]=(uint8_t)(mux*3u);indices[1]=(uint8_t)(mux*3u+1u);indices[2]=(uint8_t)(mux*3u+2u);}
    for(uint8_t i=0;i<3;i++){
      const uint16_t raw=(uint16_t)d[2u+2u*i]|((uint16_t)d[3u+2u*i]<<8);
      if(raw==0u||raw>45000u)return false; // raw unit 0.0001 V; low outliers remain visible
      out.brickIndex[i]=indices[i];out.brickVoltageTenThousandthV[i]=raw;
    }
    out.brickCount=3;out.flags|=BATTERY_DECODE_BRICKS;
  }else if(id==BATTERY_ID_ENERGY && dlc==8){
    // The pinned DBC declares non-multiplexed 0x352 capacity fields, but the
    // supplied car capture cycles data[0]=0,1,2 and those fields decode to
    // mutually impossible capacities. Preserve only the observed selector;
    // capacity/SOH values remain unavailable until a matching DBC is verified.
    out.energyStatusObservedMux=d[0];out.flags|=BATTERY_DECODE_ENERGY_STATUS_UNVERIFIED;
  }else if(id==BATTERY_ID_ENERGY_COUNTERS && dlc==8){
    const uint8_t mux=d[0]&0x0Fu;
    if(mux<=3u){
      const uint32_t raw=batteryReadBitsLE(d,8,32);
      if(raw==0xFFFFFFFFu)return false;
      out.energyCounterMux=mux;out.energyCounterMilliKwh=raw;out.flags|=BATTERY_DECODE_ENERGY_COUNTER;
    }else if(mux<=11u){
      uint32_t lowRaw=batteryReadBitsLE(d,8,28);const uint32_t highRaw=batteryReadBitsLE(d,36,28);
      if(lowRaw==0x0FFFFFFFu||highRaw==0x0FFFFFFFu)return false;
      const int32_t low=(lowRaw&0x08000000u)?(int32_t)(lowRaw|0xF0000000u):(int32_t)lowRaw;
      const uint8_t pair=(uint8_t)(mux-4u);
      out.energyModuleIndex=(uint8_t)(pair/2u);
      out.energyModuleLowKind=(pair&1u)?BATTERY_MODULE_COUNTER_AC_CHARGE:BATTERY_MODULE_COUNTER_DISCHARGE;
      out.energyModuleHighKind=(pair&1u)?BATTERY_MODULE_COUNTER_DC_CHARGE:BATTERY_MODULE_COUNTER_CHARGE;
      out.energyModuleLowMilliKwh=low;out.energyModuleHighMilliKwh=highRaw;
      out.flags|=BATTERY_DECODE_MODULE_ENERGY_COUNTERS;
    }else return false;
  }else if(id==BATTERY_ID_POWER_LIMITS && dlc==8){
    out.regenLimitW=batteryReadBitsLE(d,0,16)*10u;
    out.dischargeLimitW=batteryReadBitsLE(d,16,16)*13u;
    out.flags|=BATTERY_DECODE_LIMITS;
  }else if(id==BATTERY_ID_SPEED && dlc==8){
    const uint16_t raw=(uint16_t)batteryReadBitsLE(d,12,12);
    if(raw<500u||raw>=4095u)return false; // DBC offset makes lower values invalid/negative-speed sentinels.
    out.speedCentiKph=(int16_t)((int32_t)raw*8-4000);
    if(out.speedCentiKph < 0 || out.speedCentiKph > 28500)return false;
    out.flags|=BATTERY_DECODE_SPEED;
  }else if(id==BATTERY_ID_DRIVE_STATUS && dlc==8){
    out.accelPct=(uint8_t)batteryReadBitsLE(d,32,8);
    out.brakeState=(uint8_t)batteryReadBitsLE(d,19,2);
    out.flags|=BATTERY_DECODE_DRIVE_CONTEXT;
  }else return false;
  return out.flags!=BATTERY_DECODE_NONE;
}
