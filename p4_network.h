#pragma once
#include "pin_config.h"
#include "network_events_pure.h"
#include "ap_network_config_pure.h"

#ifdef ARDUINO
#define P4_NET_NOW_MS() ((uint32_t)millis())
#else
#define P4_NET_NOW_MS() 0u
#endif

// The board sequence follows the supplied P4_CAN_Hosted sketch. WiFi/Hosted
// are initialized by setup(), then owned by the web task for AP changes/retries.
enum P4NetworkPhase : uint8_t {
  P4_NET_NOT_STARTED, P4_NET_PINS_FAILED, P4_NET_WIFI_FAILED,
  P4_NET_ADDRESS_FAILED, P4_NET_AP_FAILED, P4_NET_READY
};
static bool p4NetworkPinsReady = false;
static bool p4NetworkWifiStarted = false;
static bool p4NetworkApStarted = false;
// ESP32-C6 has one 2.4 GHz radio. AP+STA already requires time sharing and
// channel following; admitting the scan-heavy S3XY BLE runtime at the same
// time has caused SoftAP loss on hardware. Reserve the radio while STA uplink
// support is configured and fail closed for BLE.
static bool p4NetworkStaRadioReserved = false;
static P4NetworkPhase p4NetworkPhase = P4_NET_NOT_STARTED;
static uint32_t p4NetworkHostVersion[3] = {};
static uint32_t p4NetworkSlaveVersion[3] = {};
static volatile uint32_t p4NetworkApStopEvents = 0;
static volatile uint32_t p4NetworkApClientDisconnectEvents = 0;
static volatile uint32_t p4NetworkStaDisconnectEvents = 0;
[[maybe_unused]] static uint32_t p4NetworkStaIpLossEvents = 0;
#ifdef ARDUINO
static bool p4NetworkWifiEventRegistered = false;


static void p4NetworkWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  // Keep this callback to counters and the event log: no Wi-Fi control, no Serial.
  if (event == ARDUINO_EVENT_WIFI_AP_STOP) {
    __atomic_add_fetch(&p4NetworkApStopEvents, 1u, __ATOMIC_RELAXED);
    __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
    netEventRecord(P4_NET_NOW_MS(), NET_EV_AP_DOWN);
  } else if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
    netEventRecord(P4_NET_NOW_MS(), NET_EV_CLIENT_JOIN);
  } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
    __atomic_add_fetch(&p4NetworkApClientDisconnectEvents, 1u, __ATOMIC_RELAXED);
    netEventRecord(P4_NET_NOW_MS(), NET_EV_CLIENT_LEAVE, info.wifi_ap_stadisconnected.reason);
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    __atomic_add_fetch(&p4NetworkStaDisconnectEvents, 1u, __ATOMIC_RELAXED);
    netEventRecord(P4_NET_NOW_MS(), NET_EV_STA_DOWN, (int32_t)info.wifi_sta_disconnected.reason);
  } else if (event == ARDUINO_EVENT_WIFI_STA_LOST_IP) {
    __atomic_add_fetch(&p4NetworkStaIpLossEvents, 1u, __ATOMIC_RELAXED);
    netEventRecord(P4_NET_NOW_MS(), NET_EV_STA_IP_LOST);
  } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    netEventRecord(P4_NET_NOW_MS(), NET_EV_STA_UP);
  }
}
#endif

static const char *p4NetworkPhaseName() {
  switch (p4NetworkPhase) {
    case P4_NET_PINS_FAILED: return "HOSTED_PINS_FAILED";
    case P4_NET_WIFI_FAILED: return "HOSTED_WIFI_FAILED";
    case P4_NET_ADDRESS_FAILED: return "AP_ADDRESS_FAILED";
    case P4_NET_AP_FAILED: return "AP_START_FAILED";
    case P4_NET_READY: return "READY";
    default: return "NOT_STARTED";
  }
}

static bool p4NetworkPrepare() {
  // Connected to C6 IO2: leave the external pull-up in control, as in the
  // reference sketch. The Hosted driver owns C6 EN/reset on GPIO54.
  pinMode(HOSTED_C6_BOOT, INPUT);
  p4NetworkPinsReady = hostedSetPins(HOSTED_CLK, HOSTED_CMD, HOSTED_D0,
      HOSTED_D1, HOSTED_D2, HOSTED_D3, HOSTED_RESET);
  if (!p4NetworkPinsReady) p4NetworkPhase = P4_NET_PINS_FAILED;
  return p4NetworkPinsReady;
}

static bool p4NetworkBeginWifi() {
  if (!p4NetworkPinsReady) { p4NetworkPhase = P4_NET_PINS_FAILED; return false; }
  if (p4NetworkWifiStarted) return true;
  // Do not disconnect(true)/switch WiFi off: that tears down ESP-Hosted.
#ifdef ARDUINO
  if (!p4NetworkWifiEventRegistered) {
    WiFi.onEvent(p4NetworkWifiEvent);
    p4NetworkWifiEventRegistered = true;
  }
#endif
  if (!WiFi.mode(WIFI_AP)) {
    p4NetworkPhase = P4_NET_WIFI_FAILED;
    netEventRecord(P4_NET_NOW_MS(), NET_EV_HOSTED_FAIL, (int32_t)p4NetworkPhase);
    return false;
  }
  p4NetworkWifiStarted = true;
  hostedGetHostVersion(&p4NetworkHostVersion[0], &p4NetworkHostVersion[1], &p4NetworkHostVersion[2]);
  hostedGetSlaveVersion(&p4NetworkSlaveVersion[0], &p4NetworkSlaveVersion[1], &p4NetworkSlaveVersion[2]);
  return true;
}

static inline IPAddress p4NetworkApAddress() {
  return IPAddress(P4_AP_IPV4[0],P4_AP_IPV4[1],P4_AP_IPV4[2],P4_AP_IPV4[3]);
}
static inline bool p4NetworkApAddressMatches(const IPAddress &ip) {
  return ip[0]==P4_AP_IPV4[0]&&ip[1]==P4_AP_IPV4[1]&&ip[2]==P4_AP_IPV4[2]&&ip[3]==P4_AP_IPV4[3];
}
static inline bool p4NetworkApGatewayMatches(const IPAddress &ip) {
  return ip[0]==P4_AP_GATEWAY_IPV4[0]&&ip[1]==P4_AP_GATEWAY_IPV4[1]&&ip[2]==P4_AP_GATEWAY_IPV4[2]&&ip[3]==P4_AP_GATEWAY_IPV4[3];
}
static inline bool p4NetworkApNetmaskMatches(const IPAddress &ip) {
  return ip[0]==P4_AP_NETMASK_IPV4[0]&&ip[1]==P4_AP_NETMASK_IPV4[1]&&ip[2]==P4_AP_NETMASK_IPV4[2]&&ip[3]==P4_AP_NETMASK_IPV4[3];
}
static bool p4NetworkStartAp(const char *ssid, const char *password) {
  if (!p4NetworkBeginWifi()) return false;
  if (!WiFi.softAPConfig(p4NetworkApAddress(),
                         IPAddress(P4_AP_GATEWAY_IPV4[0],P4_AP_GATEWAY_IPV4[1],P4_AP_GATEWAY_IPV4[2],P4_AP_GATEWAY_IPV4[3]),
                         IPAddress(P4_AP_NETMASK_IPV4[0],P4_AP_NETMASK_IPV4[1],P4_AP_NETMASK_IPV4[2],P4_AP_NETMASK_IPV4[3]),
                         IPAddress(P4_AP_DHCP_LEASE_START_IPV4[0],P4_AP_DHCP_LEASE_START_IPV4[1],P4_AP_DHCP_LEASE_START_IPV4[2],P4_AP_DHCP_LEASE_START_IPV4[3]))) {
    p4NetworkPhase = P4_NET_ADDRESS_FAILED;
    netEventRecord(P4_NET_NOW_MS(), NET_EV_AP_FAIL, (int32_t)p4NetworkPhase);
    return false;
  }
  if (!WiFi.softAP(ssid, password)) {
    p4NetworkPhase = P4_NET_AP_FAILED;
    netEventRecord(P4_NET_NOW_MS(), NET_EV_AP_FAIL, (int32_t)p4NetworkPhase);
    return false;
  }
  p4NetworkPhase = P4_NET_READY;
  // This admission gate only opens after the first successful AP start. Runtime
  // SSID changes reuse the active Hosted transport, including an active BLE host.
  __atomic_store_n(&p4NetworkApStarted, true, __ATOMIC_RELEASE);
  netEventRecord(P4_NET_NOW_MS(), NET_EV_AP_UP);
  return true;
}

static void p4NetworkReserveStaRadio(bool reserved) {
  __atomic_store_n(&p4NetworkStaRadioReserved, reserved, __ATOMIC_RELEASE);
}

static bool p4NetworkStaOwnsRadio() {
  return __atomic_load_n(&p4NetworkStaRadioReserved, __ATOMIC_ACQUIRE);
}

static void p4NetworkMarkApDown() {
  __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
}

// AP health is the conjunction of the event-driven admission gate, the
// lifecycle phase and the live mode/address facts. An AP_STOP event clears the
// gate even when the stale mode and IP still look valid.
static bool p4NetworkApHealthy(bool modeHasAp, bool hasAddress) {
  const bool up = __atomic_load_n(&p4NetworkApStarted, __ATOMIC_ACQUIRE) &&
                  p4NetworkPhase == P4_NET_READY && modeHasAp && hasAddress;
  if (!up) __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
  return up;
}

static bool p4NetworkAllowsBle() {
  return __atomic_load_n(&p4NetworkApStarted, __ATOMIC_ACQUIRE) &&
         !p4NetworkStaOwnsRadio();
}
