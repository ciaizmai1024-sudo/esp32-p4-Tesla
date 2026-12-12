#include "../ap_network_config_pure.h"
#include <cassert>
#include <cstdio>

int main(){
  assert(P4_AP_IPV4[0]==100&&P4_AP_IPV4[1]==64&&P4_AP_IPV4[2]==66&&P4_AP_IPV4[3]==1);
  assert(P4_AP_GATEWAY_IPV4[0]==100&&P4_AP_GATEWAY_IPV4[1]==64&&P4_AP_GATEWAY_IPV4[2]==66&&P4_AP_GATEWAY_IPV4[3]==1);
  assert(P4_AP_NETMASK_IPV4[0]==255&&P4_AP_NETMASK_IPV4[1]==255&&P4_AP_NETMASK_IPV4[2]==255&&P4_AP_NETMASK_IPV4[3]==0);
  assert(P4_AP_DHCP_LEASE_START_IPV4[3]==2);
  const uint8_t sameSubnet[]={100,64,66,20},sameMask[]={255,255,255,0};
  const uint8_t neighborSubnet[]={100,64,67,20};
  const uint8_t carrierIp[]={100,64,1,7},carrierMask[]={255,192,0,0};
  const uint8_t homeIp[]={192,168,1,5},homeMask[]={255,255,255,0};
  assert(p4ApStaSubnetRelationPure(sameSubnet,sameMask)==P4_SUBNET_OVERLAP);
  assert(p4ApStaSubnetRelationPure(neighborSubnet,sameMask)==P4_SUBNET_DISJOINT);
  assert(p4ApStaSubnetRelationPure(carrierIp,carrierMask)==P4_SUBNET_OVERLAP);
  assert(p4ApStaSubnetRelationPure(homeIp,homeMask)==P4_SUBNET_DISJOINT);
  const uint8_t noIp[]={0,0,0,0};
  assert(p4ApStaSubnetRelationPure(noIp,sameMask)==P4_SUBNET_UNKNOWN);
  const uint8_t badMask[]={255,0,255,0};
  assert(p4ApStaSubnetRelationPure(homeIp,badMask)==P4_SUBNET_INVALID_MASK);
  assert(p4ApStaSubnetRelationPure(nullptr,homeMask)==P4_SUBNET_INVALID_MASK);
  puts("PASS: AP IP/gateway/mask/DHCP start and STA subnet overlap detection");
}
