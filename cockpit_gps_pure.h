#pragma once
#include <stdint.h>

// Fixed Model3CAN.dbc, commit c56c113c. Raw integer coordinates carry no
// coordinate-system claim. Only the caller's verified CHASSIS RX route is used.
struct CockpitGps {
  int32_t lat=0,lon=0; // microdegrees
  uint32_t positionMs=0,motionMs=0,seq=0;
  uint16_t heading128=0,speed256=0;
  bool positionValid=false,motionValid=false;
};
static inline int32_t cockpitGpsSigned28(uint32_t n){
  n&=0x0fffffffu;
  return (n&0x08000000u)?static_cast<int32_t>(n)-0x10000000:static_cast<int32_t>(n);
}
static inline void cockpitGpsObservePure(CockpitGps &s,uint32_t id,uint8_t len,const uint8_t *d,uint32_t now){
  if(id==0x04fu){
    s.positionValid=false;s.positionMs=now;++s.seq;
    if(len!=8||!d)return;
    uint64_t bits=0;
    for(unsigned i=0;i<7;++i)bits|=(uint64_t)d[i]<<(8*i);
    const int32_t lat=cockpitGpsSigned28(static_cast<uint32_t>(bits));
    const int32_t lon=cockpitGpsSigned28(static_cast<uint32_t>(bits>>28));
    if((lat==0&&lon==0)||lat < -90000000||lat>90000000)return;
    s.lat=lat;s.lon=lon;s.positionValid=true;
  }else if(id==0x3d9u){
    s.motionValid=false;s.motionMs=now;
    if(len!=8||!d||(d[6]&0x60u))return; // NMEA missing or antenna disconnected
    s.heading128=uint16_t(d[1])|(uint16_t(d[2])<<8);
    s.speed256=uint16_t(d[3])|(uint16_t(d[4])<<8);
    s.motionValid=true;
  }
}
static inline bool cockpitGpsFresh(const CockpitGps &s,uint32_t now){
  return s.positionValid&&s.motionValid&&uint32_t(now-s.positionMs)<=3000u&&uint32_t(now-s.motionMs)<=3000u;
}
