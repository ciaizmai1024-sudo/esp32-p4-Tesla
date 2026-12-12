#pragma once
#include <stdint.h>

// Single source of truth for the P4-CAN SoftAP network. DHCP remains managed
// by Arduino's SoftAP implementation; the explicit lease start is AP + 1.
static constexpr uint8_t P4_AP_IPV4[4] = {100, 64, 66, 1};
static constexpr uint8_t P4_AP_GATEWAY_IPV4[4] = {100, 64, 66, 1};
static constexpr uint8_t P4_AP_NETMASK_IPV4[4] = {255, 255, 255, 0};
static constexpr uint8_t P4_AP_DHCP_LEASE_START_IPV4[4] = {100, 64, 66, 2};

// 100.64.66.0/24 has host addresses .1 through .254; the AP/gateway is .1.
static constexpr uint8_t P4_AP_DHCP_LEASE_SPAN = 10; // ESP32 core leases start through start+10 (.2..12)
static constexpr uint8_t P4_AP_DHCP_LEASE_END_IPV4[4] = {100, 64, 66, 12};

enum P4SubnetRelation : uint8_t {
  P4_SUBNET_UNKNOWN = 0,
  P4_SUBNET_DISJOINT,
  P4_SUBNET_OVERLAP,
  P4_SUBNET_INVALID_MASK
};
static inline const char *p4SubnetRelationName(P4SubnetRelation relation){
  switch(relation){case P4_SUBNET_DISJOINT:return "disjoint";case P4_SUBNET_OVERLAP:return "overlap";
    case P4_SUBNET_INVALID_MASK:return "invalid-mask";default:return "unknown";}
}

static inline bool p4Ipv4MaskContiguousPure(const uint8_t mask[4]) {
  if (!mask) return false;
  bool sawZero = false;
  for (uint8_t i = 0; i < 4; ++i) {
    for (int8_t bit = 7; bit >= 0; --bit) {
      const bool set = (mask[i] & (uint8_t)(1u << bit)) != 0;
      if (!set) sawZero = true;
      else if (sawZero) return false;
    }
  }
  return !sawZero || (mask[0] | mask[1] | mask[2] | mask[3]) != 0;
}

// Tests overlap for arbitrary contiguous IPv4 masks (including a STA /10).
// The intersection prefix is the bitwise AND of both masks.
static inline P4SubnetRelation p4Ipv4SubnetRelationPure(const uint8_t ipA[4], const uint8_t maskA[4],
                                                         const uint8_t ipB[4], const uint8_t maskB[4]) {
  if (!ipA || !maskA || !ipB || !maskB ||
      !p4Ipv4MaskContiguousPure(maskA) || !p4Ipv4MaskContiguousPure(maskB))
    return P4_SUBNET_INVALID_MASK;
  bool anyA=false,anyB=false;
  for (uint8_t i=0;i<4;i++){anyA|=ipA[i]!=0;anyB|=ipB[i]!=0;}
  if(!anyA||!anyB)return P4_SUBNET_UNKNOWN;
  for (uint8_t i = 0; i < 4; ++i) {
    const uint8_t commonPrefixMask = (uint8_t)(maskA[i] & maskB[i]);
    if ((ipA[i] & commonPrefixMask) != (ipB[i] & commonPrefixMask)) return P4_SUBNET_DISJOINT;
  }
  return P4_SUBNET_OVERLAP;
}

static inline P4SubnetRelation p4ApStaSubnetRelationPure(const uint8_t staIp[4], const uint8_t staMask[4]) {
  return p4Ipv4SubnetRelationPure(P4_AP_IPV4, P4_AP_NETMASK_IPV4, staIp, staMask);
}
