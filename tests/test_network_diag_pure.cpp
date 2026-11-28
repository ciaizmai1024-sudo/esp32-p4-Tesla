#include "../network_diag_pure.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>

static void u16(std::vector<uint8_t>&p,uint16_t v){p.push_back(v>>8);p.push_back(v&255);}
static void name(std::vector<uint8_t>&p,const char*s){const char*b=s;while(*b){const char*e=strchr(b,'.');size_t n=e?(size_t)(e-b):strlen(b);p.push_back((uint8_t)n);p.insert(p.end(),b,b+n);b=e?e+1:b+n;}p.push_back(0);}

int main(){
  NetworkDiagLog l={};
  assert(networkDiagPhaseText(NETWORK_DIAG_PHASE_PLAY)[0]=='p');
  uint8_t phase=0; assert(networkDiagParsePhase("browse",phase)&&phase==NETWORK_DIAG_PHASE_BROWSE);
  assert(!networkDiagParsePhase("other",phase));
  uint32_t phaseSeq=networkDiagAppendPhase(l,100,NETWORK_DIAG_PHASE_LOGIN);
  uint32_t seq=networkDiagAppend(l,110,0x0104a8c0u,5353,1,"music.apple.com",NETWORK_DIAG_PENDING);
  assert(seq>phaseSeq&&l.count==2&&l.phase==NETWORK_DIAG_PHASE_LOGIN);
  assert(networkDiagUpdate(l,seq,NETWORK_DIAG_UPSTREAM_RCODE,3,35,0,"music.apple.com -> edge.apple.com"));
  NetworkDiagRecord e={}; assert(networkDiagRead(l,seq,e));
  assert(e.outcome==NETWORK_DIAG_UPSTREAM_RCODE&&e.rcode==3&&e.elapsedMs==35&&e.retries==0);
  assert(!strcmp(e.qname,"music.apple.com")&&!strcmp(e.cnameChain,"music.apple.com -> edge.apple.com"));
  assert(networkDiagAppend(l,120,1,53,28,"a.example",NETWORK_DIAG_BLOCKED));
  assert(networkDiagRead(l,phaseSeq,e)&&e.type==NETWORK_DIAG_PHASE);

  // Ring wrap must report overwritten history and reject updates for evicted seqs.
  for(unsigned i=0;i<NETWORK_DIAG_CAPACITY+3;i++)networkDiagAppend(l,200+i,i,53,1,"x.example",NETWORK_DIAG_CACHE);
  assert(l.count==NETWORK_DIAG_CAPACITY&&l.overwritten==6);
  assert(networkDiagOldest(l)>phaseSeq);
  assert(!networkDiagUpdate(l,phaseSeq,NETWORK_DIAG_TIMEOUT,2,0,0,nullptr));
  const uint32_t latest=networkDiagLatest(l); networkDiagClear(l);
  assert(l.count==0&&networkDiagLatest(l)==latest&&l.phase==NETWORK_DIAG_PHASE_LOGIN);

  // Two-hop compressed CNAME response: example.com -> edge.example.net -> cdn.example.org.
  std::vector<uint8_t> p(12,0); p[2]=0x81;p[3]=0x80;p[5]=1;p[7]=2;
  name(p,"example.com");u16(p,1);u16(p,1);
  p.push_back(0xC0);p.push_back(0x0C);u16(p,5);u16(p,1);p.insert(p.end(),{0,0,0,20});
  std::vector<uint8_t> target;name(target,"edge.example.net");u16(p,(uint16_t)target.size());const size_t targetOff=p.size();p.insert(p.end(),target.begin(),target.end());
  p.push_back(0xC0);p.push_back((uint8_t)targetOff);u16(p,5);u16(p,1);p.insert(p.end(),{0,0,0,10});
  std::vector<uint8_t> target2;name(target2,"cdn.example.org");u16(p,(uint16_t)target2.size());p.insert(p.end(),target2.begin(),target2.end());
  char chain[NETWORK_DIAG_CNAME_MAX];
  assert(networkDiagCnameChain(p.data(),p.size(),"example.com",chain,sizeof(chain)));
  assert(!strcmp(chain,"example.com -> edge.example.net -> cdn.example.org"));
  char shortChain[40]; assert(networkDiagCnameChain(p.data(),p.size(),"example.com",shortChain,sizeof(shortChain)));
  assert(!strcmp(shortChain,"example.com -> edge.example.net -> ..."));
  p.pop_back(); assert(!networkDiagCnameChain(p.data(),p.size(),"example.com",chain,sizeof(chain)));
  puts("PASS: bounded DNS diagnostic ring, phase markers, outcomes, update fences and compressed CNAME chain");
}
