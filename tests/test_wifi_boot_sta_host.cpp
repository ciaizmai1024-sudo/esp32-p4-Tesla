// Host test for wifi_boot_sta.h with a fake WiFi/clock (no hardware, no Arduino core).
// Build: g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I. tests/test_wifi_boot_sta_host.cpp
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define WIFI_BOOT_STA_SSID "TEST-HOTSPOT"
#define WIFI_BOOT_STA_PASS "test-pass-1234"

// ---- Arduino stand-ins -----------------------------------------------------
enum { WL_DISCONNECTED = 6, WL_CONNECTED = 3 };
enum { WIFI_MODE_STA = 1, WIFI_MODE_AP = 2 };
enum { WIFI_STA = 1, WIFI_AP = 2, WIFI_AP_STA = 3 };

static uint32_t g_now = 0;
static bool g_hotspot = false;   // is the phone hotspot on the air
static bool g_linkUp = false;    // STA associated
static bool g_joinPending = false;
static uint32_t g_joinFrom = 0;
static int g_mode = 0;
static bool g_napt = false;
static bool g_autoReconnect = true;
static std::vector<uint32_t> g_begins;
static std::vector<uint32_t> g_apStarts;
static bool g_apUp = false;
static bool g_apFail = false;
static bool g_hosted = true;

static uint32_t millis() { return g_now; }

struct FakeSerial {
  template <typename... A> void printf(const char *, A...) {}
  void println(const char *) {}
} Serial;

struct FakeWiFi {
  // Fake SoftAP NAT switch; records the last requested state.
  struct { bool enableNAPT(bool on) { g_napt = on; return true; } } AP;
  bool mode(int m) { g_mode = m; return true; }
  int getMode() const { return g_mode; }
  void setAutoReconnect(bool v) { g_autoReconnect = v; }
  void begin(const char *ssid, const char *pass) {
    assert(std::strcmp(ssid, WIFI_BOOT_STA_SSID) == 0);
    assert(std::strcmp(pass, WIFI_BOOT_STA_PASS) == 0);
    g_begins.push_back(g_now);
    g_joinPending = true;
    g_joinFrom = g_now;
  }
  int status() {
    // A pending join completes one second after it starts, if the hotspot is on.
    if (g_joinPending && g_hotspot && (uint32_t)(g_now - g_joinFrom) >= 1000u) {
      g_linkUp = true;
      g_joinPending = false;
    }
    return g_linkUp ? WL_CONNECTED : WL_DISCONNECTED;
  }
  bool disconnect(bool) { g_joinPending = false; g_linkUp = false; return true; }
  int scanNetworks(bool, bool) { return g_hotspot ? 2 : 1; }  // one other network always visible
  std::string SSID(int i) const {
    if (i == 0 && g_hotspot) return WIFI_BOOT_STA_SSID;
    return "OTHER-NET";
  }
  void scanDelete() {}
} WiFi;

// ---- hooks the header expects from web_api.h --------------------------------
static bool wifiBootStaHostedReady() { return g_hosted; }
static bool wifiBootStaApUp() { return g_apUp; }
static bool wifiBootStaEnsureAp() {
  g_apStarts.push_back(g_now);
  if (g_apFail) return false;
  g_mode = WIFI_AP_STA;
  g_apUp = true;
  g_napt = false;  // a new SoftAP interface starts without NAT
  return true;
}

#include "wifi_boot_sta.h"

static std::vector<uint8_t> g_applied;
static bool g_dhcpStopped = false;
static int g_dhcpRestarts = 0;
static bool wifiBootStaDhcpStopped() { return g_dhcpStopped; }
static bool wifiBootStaRestartDhcp() { g_dhcpRestarts++; g_dhcpStopped = false; return true; }
static void wifiBootStaApplyCommand(const NetCommand &cmd) { g_applied.push_back(cmd.type); }

// ---- helpers ----------------------------------------------------------------
static void resetAll(bool hotspotOn) {
  g_now = 0;
  g_hotspot = hotspotOn;
  g_linkUp = false;
  g_joinPending = false;
  g_mode = WIFI_MODE_STA;
  g_autoReconnect = true;
  g_begins.clear();
  g_apStarts.clear();
  g_apUp = false;
  g_apFail = false;
  wifiBootStaConnected = false;
  wifiBootStaPolicy = wifiClientInitPure(true, true);
  wifiBootStaAttemptStartMs = 0;
  wifiBootStaDownSinceMs = 0;
  wifiBootStaApRetryMs = 0;
  wifiBootStaApFallbackStarted = false;
  wifiBootStaNapt = NaptPureState();
  wifiBootStaRecovery = RecoveryState();
  wifiBootStaDhcpWatch = DhcpWatch();
  g_dhcpStopped = false;
  g_napt = false;
}

static void setHotspot(bool on) {
  g_hotspot = on;
  if (!on) {  // the phone turned its hotspot off: the association drops
    g_linkUp = false;
    g_joinPending = false;
  }
}

// Advances the clock in 500 ms steps and runs the service on each step (as webTask does).
static void runUntil(uint32_t t) {
  while (g_now < t) {
    g_now += 500;
    wifiBootStaService();
  }
}

// Boot-time join as the firmware now performs it: one non-blocking request,
// then the service loop observes the outcome. Returns the join result.
static bool bootJoin() {
  if (!wifiBootStaRequestJoin()) return false;
  const uint32_t deadline = g_now + WIFI_CLIENT_CONNECT_TIMEOUT_MS + 1000;
  while (g_now < deadline && wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTING) {
    g_now += 500;
    wifiBootStaService();
  }
  return wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTED;
}

static void testBootJoinSucceeds() {
  resetAll(true);
  assert(bootJoin());
  assert(g_linkUp && wifiBootStaConnected);
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTED);
  assert(!g_autoReconnect);  // the service owns retries
  assert(g_apStarts.empty());
  // Connected: the service must not start any join.
  runUntil(10000);
  assert(g_begins.size() == 1);
}

// STA up: the AP runs alongside it and NAT is on; the uplink drop turns NAT off.
static void testApStaWithNat() {
  resetAll(true);
  assert(bootJoin());
  runUntil(6000);  // first AP start is due once the 5 s retry gap has passed
  assert(g_apUp && g_mode == WIFI_AP_STA);  // AP+STA while the uplink is up
  assert(g_linkUp && g_napt);
  setHotspot(false);
  runUntil(g_now + 500);
  assert(!g_napt);  // no uplink, no NAT
  assert(g_apUp);   // the AP stays up through the drop
}

// Once an AP has been observed, unexpected interface loss is retried on the
// five-second AP gate rather than waiting through the initial 30-second grace.
static void testUnexpectedApLossRestarts() {
  resetAll(true);
  assert(bootJoin());
  runUntil(6000);
  assert(g_apUp && wifiBootStaApFallbackStarted && g_apStarts.size() == 1);
  g_apUp = false;
  runUntil(9500);
  assert(!g_apUp && g_apStarts.size() == 1);
  runUntil(10000);
  assert(g_apUp && g_apStarts.size() == 2 && g_apStarts[1] == 10000u);
}

// Boot join ok, then hotspot off: backoff reconnects, AP after 30 s, STA recovers.
static void testRuntimeDropAndApFallback() {
  resetAll(true);
  assert(bootJoin());
  g_begins.clear();  // ignore the boot join; only runtime attempts are checked below
  runUntil(1000);
  const uint32_t t0 = g_now;
  setHotspot(false);

  runUntil(t0 + 500);  // first tick sees the drop
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_RETRY_WAIT);
  assert(wifiBootStaDownSinceMs == t0 + 500);
  assert(!wifiBootStaConnected);

  runUntil(t0 + 31000);
  // A dropped link schedules one directed join attempt 30 s after the drop.
  assert(g_begins.size() == 1);
  assert(g_begins[0] == t0 + 30500);
  // AP fallback is due at the same 30 s boundary and starts exactly once.
  assert(g_apStarts.size() == 1);
  assert(g_apStarts[0] == t0 + 30500);
  assert(g_apUp && g_mode == WIFI_AP_STA);

  // Hotspot returns while the 30 s retry attempt is in progress.
  runUntil(t0 + 41000);
  assert(g_begins.size() == 1);
  setHotspot(true);
  runUntil(t0 + 42000);
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTED);
  assert(wifiBootStaConnected && g_linkUp);
  assert(wifiBootStaPolicy.failures == 0);
  assert(wifiBootStaApFallbackStarted);
  assert(g_apStarts.size() == 1);  // no duplicate AP start
  assert(g_begins.size() == 1);    // no reconnect spam while connected
}

// Boot could not find the hotspot. The AP is started first (P0-03), then the
// join runs in the background and times out after 20 s without blocking boot.
static void testBootFailureKeepsSingleAp() {
  resetAll(false);
  assert(wifiBootStaEnsureAp());  // firmware starts the AP before the join
  g_apStarts.clear();

  assert(!bootJoin());            // join begins at 0 and times out at 20 s
  assert(g_now == 20000u);
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_RETRY_WAIT && wifiBootStaPolicy.failures == 1);
  assert(g_begins.size() == 1 && g_begins[0] == 0u);

  // The failed attempt started at 0; the next directed scan/join begins at 30 s.
  runUntil(30000);
  assert(g_begins.size() == 2 && g_begins[1] == 30000u);
  assert(g_apStarts.empty() && g_apUp);  // existing AP remains up; no duplicate AP start
  runUntil(50000);
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_RETRY_WAIT && wifiBootStaPolicy.failures == 2);
  runUntil(60000);
  assert(g_begins.size() == 3 && g_begins[2] == 60000u);
  assert(g_apStarts.empty());  // no duplicate AP

  // Hotspot returns during the next periodic attempt: the join completes.
  setHotspot(true);
  runUntil(62000);
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTED);
  assert(wifiBootStaConnected);
}

// AP start failure is retried every 5 s, not every 500 ms tick.
static void testApStartRetryGate() {
  resetAll(false);
  assert(!bootJoin());  // boot join fails at 20 s, downSince stays 0
  g_apFail = true;
  runUntil(31000);
  assert(g_apStarts.size() == 1 && g_apStarts[0] == 30000u);  // fallback due at 30 s
  runUntil(36000);
  // Retry gate 5 s: the next attempt is at 35 s, not on every 500 ms tick.
  assert(g_apStarts.size() == 2 && g_apStarts[1] == 35000u);
  assert(!g_apUp);

  g_apFail = false;
  runUntil(41000);
  assert(g_apUp);
  assert(g_apStarts.size() == 3 && g_apStarts[2] == 40000u);
  // Once up, no more attempts.
  runUntil(60000);
  assert(g_apStarts.size() == 3);
}

// Hosted transport not initialised: the service must not touch WiFi or the AP.
static void testHostedNotReadyIsInert() {
  resetAll(true);
  g_hosted = false;
  runUntil(60000);
  assert(g_begins.empty() && g_apStarts.empty());
  g_hosted = true;
}

// P0-04: the boot-time request returns without waiting for the uplink.
static void testRequestJoinIsNonBlocking() {
  resetAll(true);
  const uint32_t before = g_now;
  assert(wifiBootStaRequestJoin());
  assert(g_now == before);  // no delay(), no connect wait on the caller path
  assert(wifiBootStaPolicy.phase == WIFI_CLIENT_CONNECTING);
  assert(g_begins.size() == 1 && g_begins[0] == before);
  assert(!wifiBootStaRequestJoin());  // a second request while connecting is ignored
  assert(g_begins.size() == 1);
}

// P0-05: NAT is lost with the SoftAP interface and must be re-applied.
static void testApRestartReappliesNat() {
  resetAll(true);
  assert(bootJoin());
  runUntil(6000);
  assert(g_apUp && g_napt);
  g_apUp = false;   // SoftAP interface lost (NAT goes with it)
  g_napt = false;
  runUntil(7000);
  assert(!wifiBootStaNapt.on);
  runUntil(20000);  // AP retry gate reopens the AP; the new interface gets NAT again
  assert(g_apUp && g_napt && wifiBootStaNapt.on);
  assert(wifiBootStaNapt.apEpoch >= 3);
}

// P0-02: queued uplink changes apply in order, but only after the response settle time.
static void testQueuedCommandsApplyInOrderAfterSettle() {
  resetAll(true);
  g_applied.clear();
  wifiBootStaCommands = NetCommandQueue();
  wifiBootStaCommandNotBeforeMs = g_now + 150;
  assert(netCommandSubmit(wifiBootStaCommands, NET_CMD_STA_ENABLE, 1, 0) == NET_CMD_ACCEPTED);
  assert(netCommandSubmit(wifiBootStaCommands, NET_CMD_STA_DISABLE, 2, 0) == NET_CMD_ACCEPTED);
  wifiBootStaService();
  assert(g_applied.empty());  // still inside the settle window
  g_now += 150;
  wifiBootStaService();
  assert(g_applied.size() == 2);
  assert(g_applied[0] == NET_CMD_STA_ENABLE && g_applied[1] == NET_CMD_STA_DISABLE);
  assert(wifiBootStaCommands.count == 0);
}

// P0-02: the AP recycle and STA change share one settle point; a shorter request never shortens it.
static void testSettleKeepsLatestDeadline() {
  resetAll(true);
  g_applied.clear();
  wifiBootStaCommands = NetCommandQueue();
  wifiBootStaCommandNotBeforeMs = 0;
  wifiBootStaCommandSettle(g_now + 450);
  wifiBootStaCommandSettle(g_now + 150);
  assert(wifiBootStaCommandNotBeforeMs == g_now + 450);
  assert(netCommandSubmit(wifiBootStaCommands, NET_CMD_APPLY_AP_CONFIG, 1, 0) == NET_CMD_ACCEPTED);
  assert(netCommandSubmit(wifiBootStaCommands, NET_CMD_APPLY_AP_CONFIG, 2, 0) == NET_CMD_COALESCED);
  g_now += 300;
  wifiBootStaService();
  assert(g_applied.empty());
  g_now += 150;
  wifiBootStaService();
  assert(g_applied.size() == 1 && g_applied[0] == NET_CMD_APPLY_AP_CONFIG);
}

// P0-09: uplink reconnects are counted; the outcome clears the failure streak.
static void testUplinkRecoveryAccounting() {
  resetAll(true);
  assert(bootJoin());
  assert(wifiBootStaEnsureAp());  // isolate STA accounting from AP fallback
  wifiBootStaApFallbackStarted=true;
  wifiBootStaRecovery = RecoveryState();
  setHotspot(false);
  runUntil(g_now + 500);       // drop observed
  runUntil(g_now + WIFI_BOOT_STA_RETRY_INTERVAL_MS);  // fixed 30 s retry
  assert(wifiBootStaRecovery.totalActions == 1 && wifiBootStaRecovery.failures[RECOVERY_FAULT_STA] == 1);
  setHotspot(true);
  runUntil(g_now + 3000);      // hotspot back: link up
  assert(wifiBootStaConnected);
  assert(wifiBootStaRecovery.failures[RECOVERY_FAULT_STA] == 0);
}

// L2: a stopped DHCP server with the AP up is restarted; the AP itself is not.
static void testDhcpStopRestartsDhcpNotAp() {
  resetAll(false);  // AP-only configuration
  wifiBootStaRecovery = RecoveryState();
  wifiBootStaDhcpWatch = DhcpWatch();
  g_dhcpStopped = false;
  g_dhcpRestarts = 0;
  assert(wifiBootStaEnsureAp());
  g_apStarts.clear();
  g_dhcpStopped = true;
  runUntil(g_now + 500 * (RECOVERY_DHCP_STOPPED_THRESHOLD + 2));
  assert(g_dhcpRestarts == 1 && !g_dhcpStopped);
  assert(g_apStarts.empty() && g_apUp);
  // The test build has STA credentials, so the uplink also made attempts; count DHCP once.
  assert(wifiBootStaRecovery.totalActions == g_begins.size() + 1);
  runUntil(g_now + 1000);
  assert(wifiBootStaRecovery.failures[RECOVERY_FAULT_DHCP] == 0);
}

// L2 (AP): repeated AP losses are restored on the 5 s gate every time; the budget does not apply.
static void testApRestartIsNotBudgeted() {
  resetAll(false);
  wifiBootStaRecovery = RecoveryState();
  assert(wifiBootStaEnsureAp());
  wifiBootStaApFallbackStarted = true;
  g_apStarts.clear();
  for (int i = 0; i < 8; ++i) {
    g_apUp = false;
    runUntil(g_now + 61000);
    assert(g_apUp);
  }
  assert(g_apStarts.size() == 8);
  assert(wifiBootStaRecovery.actionsInWindow == 0);  // AP restarts never consume the budget
  assert(wifiBootStaRecovery.failures[RECOVERY_FAULT_AP] == 0);  // a healthy tick cleared the backoff
}

int main() {
  testApRestartIsNotBudgeted();
  testDhcpStopRestartsDhcpNotAp();
  testUplinkRecoveryAccounting();
  testSettleKeepsLatestDeadline();
  testQueuedCommandsApplyInOrderAfterSettle();
  testApRestartReappliesNat();
  testRequestJoinIsNonBlocking();
  testBootJoinSucceeds();
  testRuntimeDropAndApFallback();
  testUnexpectedApLossRestarts();
  testApStaWithNat();
  testBootFailureKeepsSingleAp();
  testApStartRetryGate();
  testHostedNotReadyIsInert();
  std::puts("wifi boot sta host: OK");
  return 0;
}
