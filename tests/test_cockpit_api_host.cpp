#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <map>
#include <cstring>
#define PROGMEM
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
static int locked;
#define portENTER_CRITICAL(p) do { (void)(p); assert(locked++ == 0); } while (0)
#define portEXIT_CRITICAL(p) do { (void)(p); assert(--locked == 0); } while (0)
static int stateMux;
constexpr unsigned P4_CAN_COUNT=3,P4_CHASSIS=1;
static bool activeProfileIsYl(){return false;}
static bool p4CanOnline[3]={true,true,true};
static bool canMaintenanceActive(){return false;}
static bool batteryMonitorBusAllowed(uint8_t bus){return bus==0;}
#include "../cockpit_can.h"
static bool canSubsystemBusy,gearValid=true;
static uint32_t tick;
static uint32_t millis(){ return tick; }
static uint32_t esp_random(){return 0xdeadbeef;}
constexpr uint8_t TESLA_GEAR_P=1;
static uint8_t actualGear=1;
static bool r79FreshGearRawLocked(uint32_t,uint8_t &g){assert(locked==1);g=actualGear;return gearValid;}
static const char *r79GearName(uint8_t g){return g==1?"P":"D";}
struct BatteryMonitorSnapshot {
  bool speedSeen,socSeen,packSeen,tempSeen,cellSeen[BATTERY_BRICK_CAPACITY];
  uint32_t speedAgeMs,socAgeMs,packAgeMs,tempAgeMs,cellAgeMs[BATTERY_BRICK_CAPACITY];
  int16_t speedCentiKph,packTempMinHalfC,packTempMaxHalfC;
  uint16_t socUiTenths,cellRawTenThousandthV[BATTERY_BRICK_CAPACITY];
  int32_t packVoltageCentiV,smoothCurrentMilliA,packPowerW;
};
static BatteryMonitorSnapshot batteryMonitorState={};
static void batteryMonitorSnapshotRead(uint32_t,BatteryMonitorSnapshot &b){b=batteryMonitorState;}
constexpr int HTTP_GET=1;
struct Server {
  size_t length=0;
  int status;
  std::string body;
  std::map<std::string,void(*)()> routes;
  void sendHeader(const char *,const char *){assert(!locked);}
  void send(int code,const char *, const char *s){assert(!locked);status=code;body=s;}
  void setContentLength(size_t n){length=n;}
  void sendContent(const char *s,size_t n){assert(!locked&&length==n);body.assign(s,n);}
  void send_P(int code,const char *,const char *s,size_t n){assert(!locked);status=code;body.assign(s,n);}
  void on(const char *p,int method,void(*f)()){assert(method==HTTP_GET);assert(routes.emplace(p,f).second);}
} server;
#include "../cockpit_api.h"
static bool has(const char *s){return server.body.find(s)!=std::string::npos;}
int main(){
  cockpitRegisterRoutes(); assert(server.routes.size()==17);
  server.routes.at("/cockpit/amap-frame")();
  assert(server.status==200&&server.body.size()==sizeof(COCKPIT_AMAP_HTML_GZ));
  assert(strstr(COCKPIT_AMAP_CSP,"sandbox allow-scripts;") && !strstr(COCKPIT_AMAP_CSP,"allow-same-origin"));
  httpCockpitPage();assert(server.status==200&&server.body.size()==sizeof(COCKPIT_HTML_GZ));
  httpCockpitCapabilities();assert(has("\"gps_crs_verified\":false"));
  // Freshness and rate limiter both span millis wrap without creating fake values.
  uint8_t zero[8]={0,0x40,0x1f},moving[8]={0,0x40,0x3e};  // raw 500 => 0 km/h, raw 996 => 39.68
  tick=0xfffffff0;auto &b=batteryMonitorState;cockpitCanObserveRx(0,0x257,8,zero,tick-20);
  httpCockpitLive();assert(server.status==200&&has("\"parked\":true")&&has("\"speed_kmh\":0.00")&&has("\"boot_id\":\"deadbeef\""));
  tick=10;httpCockpitLive();assert(server.status==429);
  tick=120;httpCockpitLive();assert(server.status==200&&has("\"speed_age_ms\":156"));
  tick=2500;httpCockpitLive();assert(has("\"speed_kmh\":null")&&has("\"parked\":false"));
  assert(has("\"speed_state\":\"expired\""));
  tick+=100;cockpitCanObserveRx(2,0x257,8,moving,tick);cockpitCanObserveRx(0,0x257,7,zero,tick);
  httpCockpitLive();assert(has("39.68")&&has("\"speed_source\":3")&&has("[[1,1],[0,0],[1,0]]")&&has("\"parked\":false"));
  tick+=100;cockpitCanObserveRx(0,0x257,8,zero,tick);
  httpCockpitLive();assert(has("\"speed_source\":1")&&has("\"parked\":false")); // moving mirror prevents unlocking
  tick+=100;cockpitCanObserveRx(0,0x257,8,zero,tick);actualGear=4;
  httpCockpitCells();assert(server.status==403);
  actualGear=1;tick+=1000;cockpitCanObserveRx(0,0x257,8,zero,tick);b.cellSeen[0]=true;b.cellRawTenThousandthV[0]=33524;b.cellSeen[2]=true;b.cellAgeMs[2]=7000;
  httpCockpitCells();assert(server.status==200&&has("\"slots\":3")&&has("[3352,null,null]")&&has("\"fresh\":1"));
  tick+=1000;cockpitCanObserveRx(0,0x257,8,zero,tick);
  memset(b.cellSeen,1,sizeof(b.cellSeen));for(unsigned i=0;i<BATTERY_BRICK_CAPACITY;++i){b.cellRawTenThousandthV[i]=45000;b.cellAgeMs[i]=2;}
  httpCockpitCells();assert(server.status==200&&has("\"fresh\":111")&&server.body.size()<sizeof(cockpitJson));
  b.packSeen=b.socSeen=true;b.packVoltageCentiV=35321;b.socUiTenths=718;b.smoothCurrentMilliA=-23000;b.packPowerW=-8123;
  b.tempSeen=true;b.packTempMinHalfC=49;b.packTempMaxHalfC=56;
  httpCockpitBattery();assert(has("353.21")&&has("71.8")&&has("-8.123")&&has("\"soh_pct\":null"));
  assert(has("\"temp_avg_c\":null")&&has("\"temp_min_c\":24.5")&&has("\"temp_max_c\":28.0"));
  canSubsystemBusy=true;tick+=1000;httpCockpitBattery();assert(has("\"voltage_v\":null"));
  httpCockpitLive();assert(has("\"gear\":null")&&has("\"parked\":false"));
  canSubsystemBusy=false;tick=0xffffff00;
  uint8_t coords[8]={},motion[8]={};
  const uint64_t bits=(uint64_t(uint32_t(-87123456)&0x0fffffffu)<<28)|(uint32_t(38123456)&0x0fffffffu);
  for(unsigned i=0;i<7;++i)coords[i]=uint8_t(bits>>(8*i));
  motion[2]=32;motion[4]=60; // 64 degrees, 60 km/h
  cockpitCanObserveRx(0,0x04f,8,coords,tick);
  cockpitCanObserveRx(P4_CHASSIS,0x3d9,8,motion,tick);
  httpCockpitGps();assert(has("\"valid\":false")); // BODY mirror ignored
  cockpitCanObserveRx(P4_CHASSIS,0x04f,8,coords,tick);
  tick+=500;httpCockpitGps();
  assert(has("\"valid\":true")&&has("\"crs\":null")&&has("38.123456")&&has("-87.123456")&&has("64.000")&&has("60.000"));
  tick+=500;motion[6]=0x20;cockpitCanObserveRx(P4_CHASSIS,0x3d9,8,motion,tick);
  httpCockpitGps();assert(has("\"valid\":false")&&!has("38.123456"));
  tick+=600;motion[6]=0;cockpitCanObserveRx(P4_CHASSIS,0x3d9,8,motion,tick);
  cockpitCanObserveRx(P4_CHASSIS,0x04f,7,coords,tick);httpCockpitGps();assert(has("\"valid\":false"));
  tick+=500;cockpitCanObserveRx(P4_CHASSIS,0x04f,8,coords,tick);httpCockpitGps();assert(has("\"valid\":true"));
  tick+=3001;httpCockpitGps();assert(has("\"valid\":false"));
  puts("PASS: GET routes, bounded responses, GPS signed decode/quality, wrapping age/rate, park, null, units, and no HTTP under locks");
}
