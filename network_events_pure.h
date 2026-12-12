#pragma once
#include <stdint.h>
#ifdef ARDUINO
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
static portMUX_TYPE netEventMux = portMUX_INITIALIZER_UNLOCKED;
#define NET_EVENT_LOCK() portENTER_CRITICAL(&netEventMux)
#define NET_EVENT_UNLOCK() portEXIT_CRITICAL(&netEventMux)
#else
#define NET_EVENT_LOCK() ((void)0)
#define NET_EVENT_UNLOCK() ((void)0)
#endif

// Fixed-capacity network event log (P0-06). Written from the Wi-Fi event task
// and the web/network services; readers copy out under a short critical section.
// No heap, no Serial, no NVS: nothing here can block or disturb the CAN protocol.
#ifndef NET_EVENT_CAPACITY
#define NET_EVENT_CAPACITY 128
#endif

enum NetEventType : uint8_t {
  NET_EV_NONE = 0,
  NET_EV_AP_UP,           // SoftAP started with address (arg0 unused)
  NET_EV_AP_DOWN,         // SoftAP stop event observed
  NET_EV_AP_FAIL,         // SoftAP start failed (arg0 = phase)
  NET_EV_CLIENT_JOIN,     // station joined the AP
  NET_EV_CLIENT_LEAVE,    // station left the AP (arg0 = driver disconnect reason)
  NET_EV_STA_JOIN_REQ,    // uplink join started
  NET_EV_STA_UP,          // uplink got an IP address
  NET_EV_STA_DOWN,        // uplink disconnected (arg0 = Wi-Fi reason code)
  NET_EV_STA_JOIN_TIMEOUT,
  NET_EV_NAPT_ON,
  NET_EV_NAPT_OFF,
  NET_EV_NAPT_FAIL,       // arg0 = 1 enable, 0 disable
  NET_EV_HOSTED_FAIL,     // Hosted start stage failed (arg0 = phase)
  NET_EV_STA_AP_SUBNET_CONFLICT, // STA/AP subnets overlap; arg0=1 conflict, 0 cleared
  NET_EV_STA_WAIT_IP,
  NET_EV_STA_IP_TIMEOUT,        // arg0 = STA-only disconnect request accepted
  NET_EV_STA_IP_LOST,
  NET_EV_STA_RETRY_SCHEDULED,   // arg0 = delay in ms
  NET_EV_TYPE_COUNT
};

struct NetEvent {
  uint32_t seq;   // 1-based, strictly increasing
  uint32_t ms;    // millis() at record time
  uint8_t type;   // NetEventType
  int32_t arg0;
  int32_t arg1;
};

struct NetEventLog {
  NetEvent ring[NET_EVENT_CAPACITY];
  uint32_t nextSeq = 1;   // sequence assigned to the next event
};

static NetEventLog netEventLog;

static inline const char *netEventTypeName(uint8_t type) {
  switch (type) {
    case NET_EV_AP_UP: return "AP_UP";
    case NET_EV_AP_DOWN: return "AP_DOWN";
    case NET_EV_AP_FAIL: return "AP_FAIL";
    case NET_EV_CLIENT_JOIN: return "CLIENT_JOIN";
    case NET_EV_CLIENT_LEAVE: return "CLIENT_LEAVE";
    case NET_EV_STA_JOIN_REQ: return "STA_JOIN_REQ";
    case NET_EV_STA_UP: return "STA_UP";
    case NET_EV_STA_DOWN: return "STA_DOWN";
    case NET_EV_STA_JOIN_TIMEOUT: return "STA_JOIN_TIMEOUT";
    case NET_EV_NAPT_ON: return "NAPT_ON";
    case NET_EV_NAPT_OFF: return "NAPT_OFF";
    case NET_EV_NAPT_FAIL: return "NAPT_FAIL";
    case NET_EV_HOSTED_FAIL: return "HOSTED_FAIL";
    case NET_EV_STA_AP_SUBNET_CONFLICT: return "STA_AP_SUBNET_CONFLICT";
    case NET_EV_STA_WAIT_IP: return "STA_WAIT_IP";
    case NET_EV_STA_IP_TIMEOUT: return "STA_IP_TIMEOUT";
    case NET_EV_STA_IP_LOST: return "STA_IP_LOST";
    case NET_EV_STA_RETRY_SCHEDULED: return "STA_RETRY_SCHEDULED";
    default: return "NONE";
  }
}

// Newest sequence number recorded, 0 when empty.
static inline uint32_t netEventLatestSeq(const NetEventLog &log) {
  return log.nextSeq - 1u;
}

// Oldest sequence still retained.
static inline uint32_t netEventOldestSeq(const NetEventLog &log) {
  const uint32_t latest = netEventLatestSeq(log);
  if (latest <= NET_EVENT_CAPACITY) return 1u;
  return latest - NET_EVENT_CAPACITY + 1u;
}

// Appends one event, overwriting the oldest when full. Caller holds the lock.
static inline void netEventAppend(NetEventLog &log, uint32_t ms, uint8_t type, int32_t arg0, int32_t arg1) {
  NetEvent &e = log.ring[(log.nextSeq - 1u) % NET_EVENT_CAPACITY];
  e.seq = log.nextSeq++;
  e.ms = ms;
  e.type = type;
  e.arg0 = arg0;
  e.arg1 = arg1;
}

// Locked append: safe from the Wi-Fi event task and from service tasks.
static inline void netEventRecord(uint32_t ms, uint8_t type, int32_t arg0 = 0, int32_t arg1 = 0) {
  NET_EVENT_LOCK();
  netEventAppend(netEventLog, ms, type, arg0, arg1);
  NET_EVENT_UNLOCK();
}

// Copies up to maxOut events with seq > since, oldest first, under the lock.
// *missed counts events newer than `since` that were already overwritten.
// Returns the number copied; *nextSince is the value to pass next time.
static inline uint32_t netEventRead(const NetEventLog &log, uint32_t since, NetEvent *out, uint32_t maxOut,
                                    uint32_t *missed, uint32_t *nextSince) {
  uint32_t count = 0;
  NET_EVENT_LOCK();
  const uint32_t latest = netEventLatestSeq(log);
  const uint32_t oldest = netEventOldestSeq(log);
  // A cursor from a previous boot (ahead of the log) restarts at the oldest event.
  if (since > latest) since = oldest - 1u;
  uint32_t start = since + 1u;
  if (start < oldest) start = oldest;
  *missed = (since + 1u < oldest) ? (oldest - (since + 1u)) : 0u;
  *nextSince = since;
  if (since >= latest) {
    NET_EVENT_UNLOCK();
    return 0;
  }
  for (uint32_t seq = start; seq <= latest && count < maxOut; ++seq) {
    out[count++] = log.ring[(seq - 1u) % NET_EVENT_CAPACITY];
    *nextSince = seq;
  }
  NET_EVENT_UNLOCK();
  return count;
}
