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
  const uint8_t context[8]={0x00,0x40,0x1F,0,0,0,0,0}; assert(batteryCanCaptureIdPure(0x257));
  assert(batteryDecodeFramePure(0x257,8,context,d));
  assert((d.flags&BATTERY_DECODE_SPEED)&&d.speedCentiKph==0);
  assert(!batteryCanCaptureIdPure(0x555));
  puts("PASS: battery CAN DBC subset (pack V/A, SOC, 108-brick map, extrema, temperature, energy counter)");
}
