#include "../battery_monitor_pure.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main(){
  BatteryDecodedFrame d={};
  const uint8_t pack[6]={0xE6,0x8B,0xF8,0xFF,0x28,0x40};
  assert(batteryCanCaptureIdPure(0x132));
  assert(batteryDecodeFramePure(0x132,6,pack,d));
  assert(d.flags&BATTERY_DECODE_PACK);
  assert(d.packVoltageCentiV==35814u);
  assert(d.smoothCurrentMilliA==800&&d.rawCurrentMilliA==800);
  assert(!batteryDecodeFramePure(0x132,5,pack,d));

  const uint8_t soc[8]={0xD4,0x62,0x4B,0x2D,0xB5,0x01,0xE6,0x00};
  assert(batteryDecodeFramePure(0x292,8,soc,d));
  assert(d.socMinTenths==724&&d.socUiTenths==728&&d.socMaxTenths==724&&d.socAvgTenths==724);
  assert(d.bolEnergyDeciKwh==513&&d.bmsTempPct==57);
  BatteryBolFieldStatus bol={};batteryBolFieldObservePure(bol,513);assert(bol.valid&&!bol.inconsistent);
  batteryBolFieldObservePure(bol,516);assert(bol.valid&&!bol.inconsistent);
  batteryBolFieldObservePure(bol,520);assert(!bol.valid&&bol.inconsistent);
  BatteryBolFieldStatus anomalousBol={};batteryBolFieldObservePure(anomalousBol,1);batteryBolFieldObservePure(anomalousBol,257);
  assert(!anomalousBol.valid&&anomalousBol.inconsistent);

  // Community DBC 0x332 mux 1: min/max cell-brick voltages and 1-based indices.
  const uint8_t extrema[6]={0xF5,0x19,0x7C,0x06,0x0A,0x3F};
  assert(batteryDecodeFramePure(0x332,6,extrema,d));
  assert(d.minBrickMilliV==3320&&d.maxBrickMilliV==3322);
  assert(d.maxBrickIndex==11&&d.minBrickIndex==64);
  const uint8_t temps[6]={0x20,0x00,0x7D,0x7C,0x7C,0x00};
  assert(batteryDecodeFramePure(0x332,6,temps,d));
  assert(d.packTempMaxHalfC==45&&d.packTempMinHalfC==44&&d.packTempAvgHalfC==44);

  // 0x401 three DBC-mapped brick voltages, raw scale 0.0001 V.
  const uint8_t bricks0[8]={0x00,0x2A,0xC0,0x81,0xBB,0x81,0xB6,0x81};
  assert(batteryDecodeFramePure(0x401,8,bricks0,d));
  assert(d.brickCount==3&&d.brickIndex[0]==0&&d.brickIndex[1]==1&&d.brickIndex[2]==2);
  assert(d.brickVoltageTenThousandthV[0]==0x81C0&&d.brickVoltageTenThousandthV[1]==0x81BB&&d.brickVoltageTenThousandthV[2]==0x81B6);
  const uint8_t bricks11[8]={0x0B,0x2A,0x00,0x82,0x00,0x82,0x00,0x82};
  assert(batteryDecodeFramePure(0x401,8,bricks11,d));
  assert(d.brickIndex[0]==34&&d.brickIndex[1]==33&&d.brickIndex[2]==35);
  const uint8_t badDlc[7]={}; assert(!batteryDecodeFramePure(0x401,7,badDlc,d));

  // DBC 0x3F2 mux 2 is the BMS cumulative regen-energy counter (milli-kWh).
  const uint8_t regen[8]={0x02,0xDB,0xAF,0x57,0x00,0,0,0};
  assert(batteryDecodeFramePure(0x3F2,8,regen,d));
  assert(d.energyCounterMux==BATTERY_ENERGY_REGEN&&d.energyCounterMilliKwh==0x0057AFDBu);
  // DBC 0x3F2 mux 5: module 1 AC/DC charge totals (signed/unsigned 28-bit, 0.001 kWh).
  uint8_t moduleCounter[8]={};uint64_t moduleBits=5u|((uint64_t)2364802u<<8)|((uint64_t)1714136u<<36);
  for(uint8_t i=0;i<8;i++)moduleCounter[i]=(uint8_t)(moduleBits>>(8u*i));
  assert(batteryDecodeFramePure(0x3F2,8,moduleCounter,d));
  assert(d.flags&BATTERY_DECODE_MODULE_ENERGY_COUNTERS);
  assert(d.energyModuleIndex==0&&d.energyModuleLowKind==BATTERY_MODULE_COUNTER_AC_CHARGE);
  assert(d.energyModuleHighKind==BATTERY_MODULE_COUNTER_DC_CHARGE);
  assert(d.energyModuleLowMilliKwh==2364802&&d.energyModuleHighMilliKwh==1714136);
  moduleBits=11u|((uint64_t)2364134u<<8)|((uint64_t)1713246u<<36);
  for(uint8_t i=0;i<8;i++)moduleCounter[i]=(uint8_t)(moduleBits>>(8u*i));
  assert(batteryDecodeFramePure(0x3F2,8,moduleCounter,d));
  assert(d.energyModuleIndex==3&&d.energyModuleLowMilliKwh==2364134);
  // The supplied 0x352 capture cycles a selector absent from the pinned DBC;
  // retain the raw selector but deliberately expose no unverified capacity numbers.
  const uint8_t energyStatus[8]={0x02,0xDC,0x07,0xD6,0x07,0x48,0x00,0x59};
  assert(batteryDecodeFramePure(0x352,8,energyStatus,d));
  assert((d.flags&BATTERY_DECODE_ENERGY_STATUS_UNVERIFIED)&&d.energyStatusObservedMux==2);
  assert(!(d.flags&BATTERY_DECODE_ENERGY_COUNTER));
  const uint8_t context[8]={0x00,0x40,0x1F,0,0,0,0,0}; assert(batteryCanCaptureIdPure(0x257));
  assert(batteryDecodeFramePure(0x257,8,context,d));
  assert((d.flags&BATTERY_DECODE_SPEED)&&d.speedCentiKph==0);
  assert(!batteryCanCaptureIdPure(0x555));
  puts("PASS: battery CAN DBC subset (pack V/A, SOC, 108-brick map, extrema, temperature, energy counter)");
}
