#pragma once
#include "cockpit_html.h"

// WebServer is synchronous and owns this reusable response buffer.
static char cockpitJson[2048];
static uint32_t cockpitBootId;
static uint32_t cockpitSeq;

static void cockpitHeaders() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Cross-Origin-Resource-Policy", "same-origin");
  server.sendHeader("X-Content-Type-Options", "nosniff");
}

static void httpCockpitPage() {
  cockpitHeaders();
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Content-Security-Policy", COCKPIT_CSP);
  server.send_P(200, "text/html; charset=utf-8", (const char*)COCKPIT_HTML_GZ, sizeof(COCKPIT_HTML_GZ));
}

static void httpCockpitAmapFrame() {
  cockpitHeaders();
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Content-Security-Policy", COCKPIT_AMAP_CSP);
  server.send_P(200, "text/html; charset=utf-8", (const char*)COCKPIT_AMAP_HTML_GZ, sizeof(COCKPIT_AMAP_HTML_GZ));
}

static void httpCockpitCapabilities() {
  cockpitHeaders();
  server.send(200, "application/json", "{\"schema\":1,\"speed\":true,\"gear\":true,\"battery\":true,\"cells\":true,\"gps\":true,\"gps_crs_verified\":false,\"power_sign_verified\":false,\"soh\":false}");
}

static bool cockpitRateLimit(uint32_t now, uint32_t interval, uint32_t &last, bool &seen) {
  cockpitHeaders();
  if (seen && now - last < interval) {
    server.sendHeader("Retry-After", "1");
    server.send(429, "application/json", "{\"error\":\"rate_limited\"}");
    return false;
  }
  seen = true;
  last = now;
  return true;
}

static void cockpitSendJson(int bytes) {
  if (bytes < 0 || (size_t)bytes >= sizeof(cockpitJson)) {
    server.send(500, "application/json", "{\"error\":\"snapshot_capacity\"}");
    return;
  }
  server.setContentLength((size_t)bytes);
  server.send(200, "application/json", "");
  server.sendContent(cockpitJson, (size_t)bytes);
}

struct CockpitMotion {
  uint32_t now, age;
  int16_t speed;
  uint8_t gear;
  bool speedSeen, stationary, gearValid;
  int8_t speedBus;
  const char *speedState;
  CockpitCanSpeedSample buses[3];
};

static CockpitMotion cockpitMotionRead() {
  CockpitMotion m = {};
  const bool busy = canSubsystemBusy || canMaintenanceActive();
  cockpitCanRead(m.buses);
  portENTER_CRITICAL(&stateMux);
  m.now = millis();
  m.gearValid = !busy && r79FreshGearRawLocked(m.now, m.gear);
  portEXIT_CRITICAL(&stateMux);
  uint8_t online = 0, park = 0;
  bool observed = false, recentInvalid = false;
  for (uint8_t i=0;i<3;++i) {
    if (!busy && p4CanOnline[i]) online |= 1u<<i;
    if (batteryMonitorBusAllowed(i)) park |= 1u<<i;
    observed |= m.buses[i].good || m.buses[i].bad;
    recentInvalid |= m.buses[i].bad && !m.buses[i].valid && m.now - m.buses[i].timestamp <= 2000u;
  }
  const auto selected = cockpitCanSpeedSelect(m.buses, m.now, online, park);
  m.speedBus = selected.bus;
  m.stationary = selected.stationary;
  m.speedSeen = selected.bus >= 0;
  m.age = selected.age;
  if (m.speedSeen) m.speed = m.buses[m.speedBus].centiKph;
  m.speedState = m.speedSeen ? (m.age <= 500u ? "fresh" : "stale") :
      busy || !online ? "unavailable" : recentInvalid ? "invalid" : observed ? "expired" : "missing";
  return m;
}

static bool cockpitParked(const CockpitMotion &m) {
  return m.gearValid && m.gear == TESLA_GEAR_P && m.stationary && m.speed == 0;
}

static void httpCockpitLive() {
  static bool seen;
  static uint32_t last;
  const CockpitMotion m = cockpitMotionRead();
  if (!cockpitRateLimit(m.now, 90, last, seen)) return;
  if (!cockpitBootId) { cockpitBootId = esp_random(); if (!cockpitBootId) cockpitBootId = 1; }
  char speed[24] = "null", gear[8] = "null", age[16] = "null";
  if (m.speedSeen && m.age <= 2000u) snprintf(speed, sizeof(speed), "%.2f", m.speed / 100.0);
  if (m.speedSeen) snprintf(age, sizeof(age), "%lu", (unsigned long)m.age);
  if (m.gearValid) snprintf(gear, sizeof(gear), "\"%s\"", r79GearName(m.gear));
  cockpitSendJson(snprintf(cockpitJson, sizeof(cockpitJson),
      "{\"schema\":1,\"boot_id\":\"%08lx\",\"seq\":%lu,\"uptime_ms\":%lu,"
      "\"vehicle\":{\"speed_kmh\":%s,\"gear\":%s,\"parked\":%s,\"power_kw\":null,\"odometer_km\":null},"
      "\"gps\":{\"valid\":false,\"lat\":null,\"lon\":null,\"crs\":null},"
      "\"quality\":{\"speed_age_ms\":%s,\"speed_state\":\"%s\",\"speed_source\":%s,"
      "\"speed_frames\":[[%lu,%lu],[%lu,%lu],[%lu,%lu]]}}",
      (unsigned long)cockpitBootId, (unsigned long)++cockpitSeq, (unsigned long)m.now,
      speed, gear, cockpitParked(m) ? "true" : "false", age, m.speedState,
      m.speedBus < 0 ? "null" : m.speedBus == 0 ? "1" : m.speedBus == 1 ? "2" : "3",
      (unsigned long)m.buses[0].good, (unsigned long)m.buses[0].bad,
      (unsigned long)m.buses[1].good, (unsigned long)m.buses[1].bad,
      (unsigned long)m.buses[2].good, (unsigned long)m.buses[2].bad));
}

static void httpCockpitGps(){
  static bool seen;
  static uint32_t last;
  const CockpitGps sample=cockpitCanGpsRead();
  const uint32_t now=millis();
  if(!cockpitRateLimit(now,450,last,seen))return;
  if(!cockpitBootId){cockpitBootId=esp_random();if(!cockpitBootId)cockpitBootId=1;}
  const bool valid=!canSubsystemBusy&&!canMaintenanceActive()&&!activeProfileIsYl()&&p4CanOnline[P4_CHASSIS]&&cockpitGpsFresh(sample,now);
  if(!valid){
    server.send(200,"application/json","{\"schema\":1,\"valid\":false,\"crs\":null}");return;
  }
  const uint32_t positionAge=now-sample.positionMs,motionAge=now-sample.motionMs;
  const uint32_t oldestAge=positionAge>motionAge?positionAge:motionAge;
  char heading[16]="null";
  if(sample.heading128<360u*128u)snprintf(heading,sizeof(heading),"%.3f",sample.heading128/128.0);
  cockpitSendJson(snprintf(cockpitJson,sizeof(cockpitJson),
      "{\"schema\":1,\"valid\":true,\"crs\":null,\"boot_id\":\"%08lx\",\"seq\":%lu,"
      "\"age_ms\":%lu,\"lat\":%.6f,\"lon\":%.6f,\"heading_deg\":%s,\"speed_kmh\":%.3f}",
      (unsigned long)cockpitBootId,(unsigned long)sample.seq,(unsigned long)oldestAge,
      sample.lat/1000000.0,sample.lon/1000000.0,heading,sample.speed256/256.0));
}

static void httpCockpitBattery() {
  static bool seen;
  static uint32_t last;
  const uint32_t now = millis();
  if (!cockpitRateLimit(now, 850, last, seen)) return;
  BatteryMonitorSnapshot b;
  batteryMonitorSnapshotRead(now, b);
  const bool usable = !canSubsystemBusy;
  char soc[20] = "null", volts[20] = "null", amps[20] = "null", watts[20] = "null";
  char tempMin[20] = "null", tempMax[20] = "null";
  if (usable && b.socSeen && b.socAgeMs <= 5000u && b.socUiTenths <= 1000)
    snprintf(soc, sizeof(soc), "%.1f", b.socUiTenths / 10.0);
  if (usable && b.packSeen && b.packAgeMs <= 5000u) {
    snprintf(volts, sizeof(volts), "%.2f", b.packVoltageCentiV / 100.0);
    snprintf(amps, sizeof(amps), "%.3f", b.smoothCurrentMilliA / 1000.0);
    snprintf(watts, sizeof(watts), "%.3f", b.packPowerW / 1000.0);
  }
  // Fixed DBC identifies byte 4 as model maximum, not an average.
  if (usable && b.tempSeen && b.tempAgeMs <= 5000u && b.packTempMinHalfC <= b.packTempMaxHalfC) {
    snprintf(tempMin, sizeof(tempMin), "%.1f", b.packTempMinHalfC / 2.0);
    snprintf(tempMax, sizeof(tempMax), "%.1f", b.packTempMaxHalfC / 2.0);
  }
  cockpitSendJson(snprintf(cockpitJson, sizeof(cockpitJson),
      "{\"schema\":1,\"soc_pct\":%s,\"voltage_v\":%s,\"bms_current_a\":%s,"
      "\"bms_signed_power_kw\":%s,\"temp_avg_c\":null,\"temp_min_c\":%s,\"temp_max_c\":%s,\"soh_pct\":null}",
      soc, volts, amps, watts, tempMin, tempMax));
}

static void httpCockpitCells() {
  static bool seen;
  static uint32_t last;
  const CockpitMotion m = cockpitMotionRead();
  if (!cockpitRateLimit(m.now, 900, last, seen)) return;
  if (!cockpitParked(m)) {
    server.send(403, "application/json", "{\"error\":\"park_required\"}");
    return;
  }
  BatteryMonitorSnapshot b;
  batteryMonitorSnapshotRead(m.now, b);
  unsigned slots = 0, fresh = 0;
  for (unsigned i = 0; i < BATTERY_BRICK_CAPACITY; ++i) if (b.cellSeen[i]) slots = i + 1;
  int n = snprintf(cockpitJson, sizeof(cockpitJson), "{\"schema\":1,\"slots\":%u,\"mv\":[", slots);
  for (unsigned i = 0; i < slots && n >= 0 && (size_t)n < sizeof(cockpitJson); ++i) {
    const bool valid = b.cellSeen[i] && b.cellAgeMs[i] <= 5000u;
    fresh += valid;
    if (valid) n += snprintf(cockpitJson+n, sizeof(cockpitJson)-n, "%s%u", i ? "," : "", (b.cellRawTenThousandthV[i]+5u)/10u);
    else n += snprintf(cockpitJson+n, sizeof(cockpitJson)-n, "%snull", i ? "," : "");
  }
  if (n >= 0 && (size_t)n < sizeof(cockpitJson))
    n += snprintf(cockpitJson+n, sizeof(cockpitJson)-n, "],\"fresh\":%u}", fresh);
  cockpitSendJson(n);
}

#ifdef ARDUINO
#include "cockpit_amap_config.h"
#endif

static void cockpitRegisterRoutes() {
#ifdef ARDUINO
  const char *configHeaders[] = {"Origin", "X-Cockpit-Config"};
  server.collectHeaders(configHeaders, 2);
  server.on("/api/v1/cockpit/amap-config", HTTP_POST, httpCockpitAmapConfig);
#endif
  static const char *const pages[] = {"/cockpit", "/cockpit/drive", "/cockpit/map", "/cockpit/navigation",
      "/cockpit/battery", "/cockpit/energy", "/cockpit/trips", "/cockpit/settings",
      "/cockpit/diagnostics", "/cockpit/browser-test", "/cockpit/demo"};
  for (const char *page : pages) server.on(page, HTTP_GET, httpCockpitPage);
  server.on("/cockpit/amap-frame", HTTP_GET, httpCockpitAmapFrame);
  server.on("/api/v1/cockpit/capabilities", HTTP_GET, httpCockpitCapabilities);
  server.on("/api/v1/cockpit/live", HTTP_GET, httpCockpitLive);
  server.on("/api/v1/cockpit/gps", HTTP_GET, httpCockpitGps);
  server.on("/api/v1/cockpit/battery", HTTP_GET, httpCockpitBattery);
  server.on("/api/v1/cockpit/cells", HTTP_GET, httpCockpitCells);
}
