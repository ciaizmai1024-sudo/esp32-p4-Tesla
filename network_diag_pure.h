#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Bounded, RAM-only network diagnostic log. It records DNS questions observed by
// the AP DNS responder; it is not a packet capture and cannot see DNS bypass/DoH.
#ifndef NETWORK_DIAG_CAPACITY
#define NETWORK_DIAG_CAPACITY 64
#endif
#define NETWORK_DIAG_NAME_MAX 253
#define NETWORK_DIAG_CNAME_MAX 512
#define NETWORK_DIAG_PHASE_MAX 8

enum NetworkDiagEventType : uint8_t { NETWORK_DIAG_DNS = 1, NETWORK_DIAG_PHASE = 2 };
enum NetworkDiagOutcome : uint8_t {
  NETWORK_DIAG_PENDING = 0, NETWORK_DIAG_BLOCKED, NETWORK_DIAG_POLICY_FAIL,
  NETWORK_DIAG_CACHE, NETWORK_DIAG_UPSTREAM, NETWORK_DIAG_UPSTREAM_RCODE,
  NETWORK_DIAG_TIMEOUT, NETWORK_DIAG_NO_UPSTREAM, NETWORK_DIAG_SEND_FAIL,
  NETWORK_DIAG_CONTEXT_CHANGED
};
enum NetworkDiagPhase : uint8_t {
  NETWORK_DIAG_PHASE_IDLE = 0, NETWORK_DIAG_PHASE_LOGIN,
  NETWORK_DIAG_PHASE_BROWSE, NETWORK_DIAG_PHASE_PLAY
};

struct NetworkDiagRecord {
  uint32_t seq, atMs, clientAddr, elapsedMs;
  uint16_t clientPort, qtype;
  uint8_t type, outcome, rcode, retries, phase;
  char qname[NETWORK_DIAG_NAME_MAX + 1];
  char cnameChain[NETWORK_DIAG_CNAME_MAX];
};
struct NetworkDiagLog {
  NetworkDiagRecord entries[NETWORK_DIAG_CAPACITY];
  uint32_t nextSeq, total, overwritten;
  uint16_t head, count;
  uint8_t phase;
};

static inline const char *networkDiagPhaseText(uint8_t p) {
  switch (p) {
    case NETWORK_DIAG_PHASE_LOGIN: return "login";
    case NETWORK_DIAG_PHASE_BROWSE: return "browse";
    case NETWORK_DIAG_PHASE_PLAY: return "play";
    default: return "idle";
  }
}
static inline const char *networkDiagOutcomeText(uint8_t o) {
  switch (o) {
    case NETWORK_DIAG_BLOCKED: return "blocked";
    case NETWORK_DIAG_POLICY_FAIL: return "policy-fail";
    case NETWORK_DIAG_CACHE: return "cache";
    case NETWORK_DIAG_UPSTREAM: return "upstream-ok";
    case NETWORK_DIAG_UPSTREAM_RCODE: return "upstream-rcode";
    case NETWORK_DIAG_TIMEOUT: return "timeout";
    case NETWORK_DIAG_NO_UPSTREAM: return "no-upstream";
    case NETWORK_DIAG_SEND_FAIL: return "send-fail";
    case NETWORK_DIAG_CONTEXT_CHANGED: return "context-changed";
    default: return "pending";
  }
}
static inline const char *networkDiagQtypeText(uint16_t q) {
  switch (q) { case 1: return "A"; case 2: return "NS"; case 5: return "CNAME";
    case 6: return "SOA"; case 12: return "PTR"; case 15: return "MX";
    case 16: return "TXT"; case 28: return "AAAA"; case 33: return "SRV";
    case 65: return "HTTPS"; default: return "OTHER"; }
}
static inline uint8_t networkDiagRecord(NetworkDiagLog &l, const NetworkDiagRecord &src) {
  const uint16_t slot = l.head;
  NetworkDiagRecord &e = l.entries[slot];
  e = src; e.seq = ++l.nextSeq; e.phase = l.phase;
  l.head = (uint16_t)((l.head + 1u) % NETWORK_DIAG_CAPACITY);
  if (l.count < NETWORK_DIAG_CAPACITY) ++l.count; else ++l.overwritten;
  ++l.total;
  return (uint8_t)slot;
}
static inline uint32_t networkDiagAppend(NetworkDiagLog &l, uint32_t atMs, uint32_t clientAddr,
                                         uint16_t clientPort, uint16_t qtype,
                                         const char *qname, uint8_t outcome) {
  NetworkDiagRecord e = {};
  e.atMs=atMs; e.clientAddr=clientAddr; e.clientPort=clientPort; e.qtype=qtype;
  e.type=NETWORK_DIAG_DNS; e.outcome=outcome;
  if (qname) { strncpy(e.qname,qname,NETWORK_DIAG_NAME_MAX); e.qname[NETWORK_DIAG_NAME_MAX]='\0'; }
  const uint8_t slot=networkDiagRecord(l,e);
  return l.entries[slot].seq;
}
static inline uint32_t networkDiagAppendPhase(NetworkDiagLog &l, uint32_t atMs, uint8_t phase) {
  l.phase=phase;
  NetworkDiagRecord e={}; e.atMs=atMs; e.type=NETWORK_DIAG_PHASE; e.outcome=NETWORK_DIAG_UPSTREAM;
  strncpy(e.qname,networkDiagPhaseText(phase),NETWORK_DIAG_NAME_MAX);
  const uint8_t slot=networkDiagRecord(l,e);
  return l.entries[slot].seq;
}
static inline bool networkDiagUpdate(NetworkDiagLog &l, uint32_t seq, uint8_t outcome,
                                     uint8_t rcode, uint32_t elapsedMs, uint8_t retries,
                                     const char *chain) {
  if (!seq) return false;
  for (uint16_t i=0;i<l.count;i++) {
    const uint16_t slot=(uint16_t)((l.head+NETWORK_DIAG_CAPACITY-1u-i)%NETWORK_DIAG_CAPACITY);
    NetworkDiagRecord &e=l.entries[slot];
    if (e.seq!=seq) continue;
    e.outcome=outcome; e.rcode=rcode; e.elapsedMs=elapsedMs; e.retries=retries;
    if (chain) { strncpy(e.cnameChain,chain,NETWORK_DIAG_CNAME_MAX-1); e.cnameChain[NETWORK_DIAG_CNAME_MAX-1]='\0'; }
    return true;
  }
  return false;
}
static inline void networkDiagClear(NetworkDiagLog &l) {
  l.head=0; l.count=0; l.total=0; l.overwritten=0;
  // Keep the monotonic cursor and selected phase so clients can continue polling.
}
static inline uint32_t networkDiagLatest(const NetworkDiagLog &l) { return l.nextSeq; }
static inline uint32_t networkDiagOldest(const NetworkDiagLog &l) {
  return l.count ? l.entries[(l.head+NETWORK_DIAG_CAPACITY-l.count)%NETWORK_DIAG_CAPACITY].seq : 0;
}
static inline bool networkDiagRead(const NetworkDiagLog &l, uint32_t seq, NetworkDiagRecord &out) {
  if (!seq || !l.count) return false;
  for (uint16_t i=0;i<l.count;i++) {
    const uint16_t slot=(uint16_t)((l.head+NETWORK_DIAG_CAPACITY-l.count+i)%NETWORK_DIAG_CAPACITY);
    if (l.entries[slot].seq==seq) { out=l.entries[slot]; return true; }
  }
  return false;
}
static inline bool networkDiagParsePhase(const char *s, uint8_t &phase) {
  if (!s) return false;
  if (!strcmp(s,"idle")) phase=NETWORK_DIAG_PHASE_IDLE;
  else if (!strcmp(s,"login")) phase=NETWORK_DIAG_PHASE_LOGIN;
  else if (!strcmp(s,"browse")) phase=NETWORK_DIAG_PHASE_BROWSE;
  else if (!strcmp(s,"play")) phase=NETWORK_DIAG_PHASE_PLAY;
  else return false;
  return true;
}

// Decode DNS labels and RFC 1035 compression pointers with a strict jump bound.
static inline bool networkDiagReadName(const uint8_t *p,size_t len,size_t &off,char *out,size_t cap) {
  if (!p || !out || cap<2 || off>=len) return false;
  size_t pos=off, used=0, resume=0; bool jumped=false; unsigned jumps=0;
  while (pos<len) {
    const uint8_t n=p[pos];
    if ((n&0xC0)==0xC0) {
      if (pos+1>=len || ++jumps>16) return false;
      const size_t ptr=((size_t)(n&0x3F)<<8)|p[pos+1]; if(ptr>=len)return false;
      if(!jumped){resume=pos+2;jumped=true;} pos=ptr; continue;
    }
    if(n&0xC0)return false;
    ++pos;
    if(n==0){off=jumped?resume:pos;out[used]='\0';return used>0;}
    if(n>63 || pos+n>len)return false;
    if(used && used+1<cap)out[used++]='.';
    else if(used)return false;
    if(used+n>=cap)return false;
    for(uint8_t i=0;i<n;i++){
      uint8_t c=p[pos+i]; if(c>=65&&c<=90)c=(uint8_t)(c+32);
      out[used++]=(c>=33&&c<=126)?(char)c:'?';
    }
    pos+=n;
  }
  return false;
}

// Decode a single CNAME mapping by rescanning the bounded DNS answer section.
// Rescanning avoids a multi-kilobyte static index in scarce internal RAM.
static inline int8_t networkDiagFindCname(const uint8_t *p,size_t len,const char *ownerName,
                                          char *target,size_t targetCap) {
  if(!p||!ownerName||!target||targetCap<2||len<12)return -1;
  const uint16_t qd=(uint16_t)((p[4]<<8)|p[5]),an=(uint16_t)((p[6]<<8)|p[7]);
  size_t off=12; char name[NETWORK_DIAG_NAME_MAX+1];
  for(uint16_t i=0;i<qd;i++){
    if(!networkDiagReadName(p,len,off,name,sizeof(name))||off+4>len)return -1;
    off+=4;
  }
  for(uint16_t i=0;i<an;i++){
    char owner[NETWORK_DIAG_NAME_MAX+1];
    if(!networkDiagReadName(p,len,off,owner,sizeof(owner))||off+10>len)return -1;
    const uint16_t type=(uint16_t)((p[off]<<8)|p[off+1]);
    const uint16_t cls=(uint16_t)((p[off+2]<<8)|p[off+3]);
    const uint16_t rdlen=(uint16_t)((p[off+8]<<8)|p[off+9]); off+=10;
    if(off+rdlen>len)return -1;
    if(type==5&&cls==1&&!strcmp(owner,ownerName)){
      size_t roff=off;
      if(!networkDiagReadName(p,len,roff,target,targetCap)||roff>off+rdlen)return -1;
      return 1;
    }
    off+=rdlen;
  }
  return 0;
}
static inline bool networkDiagCnameChain(const uint8_t *p,size_t len,const char *qname,
                                         char *out,size_t cap) {
  if(!p||!qname||!out||cap==0||len<12)return false;
  out[0]='\0';
  const uint16_t qd=(uint16_t)((p[4]<<8)|p[5]),an=(uint16_t)((p[6]<<8)|p[7]);
  if(!an||qd==0)return true;
  char current[NETWORK_DIAG_NAME_MAX+1],target[NETWORK_DIAG_NAME_MAX+1];
  strncpy(current,qname,sizeof(current)-1);current[sizeof(current)-1]='\0';
  uint8_t depth=0;
  for(;depth<8;depth++){
    const int8_t found=networkDiagFindCname(p,len,current,target,sizeof(target));
    if(found<0)return false;
    if(!found)return true;
    const size_t added=(out[0]?4u:strlen(current)+4u)+strlen(target);
    if(strlen(out)+added>=cap){
      if(!out[0]){strncpy(out,current,cap-1);out[cap-1]='\0';}
      const size_t used=strlen(out); if(used+8u<cap)strcat(out," -> ...");
      return true;
    }
    if(!out[0]){strcat(out,current);strcat(out," -> ");}
    else strcat(out," -> ");
    strcat(out,target);
    strncpy(current,target,sizeof(current)-1);current[sizeof(current)-1]='\0';
  }
  const int8_t more=networkDiagFindCname(p,len,current,target,sizeof(target));
  if(more<0)return false;
  if(more>0){const size_t used=strlen(out); if(used+8u<cap)strcat(out," -> ...");}
  return true;
}
