#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using String=std::string;
struct IPAddress {
  uint8_t octets[4];
  uint8_t operator[](unsigned i) const {return octets[i];}
  bool operator!=(const IPAddress &b) const {return memcmp(octets,b.octets,sizeof(octets))!=0;}
  String toString() const {return "100.64.66.1";}
};
const IPAddress ap={{100,64,66,1}},sta={{10,0,0,2}};
static bool p4NetworkApAddressMatches(IPAddress ip){return !(ip!=ap);}
struct {IPAddress softAPIP() const {return ap;}} WiFi;
static uint32_t now;
static uint32_t millis(){return now;}
static bool noStore;
static void cockpitHeaders(){noStore=true;}
struct {
 struct Client {IPAddress local=ap,peer={{100,64,66,2}};IPAddress localIP()const{return local;}IPAddress remoteIP()const{return peer;}} connection;
 Client &client(){return connection;}
 String host="100.64.66.1", result;
 std::map<String,String> headers={{"Origin","http://100.64.66.1"},{"X-Cockpit-Config","1"}},args;
 int status=0;
 String hostHeader()const{return host;}
 String header(const char *s){return headers[s];}
 String arg(const char *s){return args[s];}
 void send(int n,const char *,const char *s){assert(noStore);status=n;result=s;}
 void sendHeader(const char *,const char *){}
} server;
static bool openFail, writeFail;
static unsigned writes;
static std::map<String,std::vector<uint8_t>> nvs;
struct Preferences {
 bool readonly=false;
 bool begin(const char *name,bool ro){assert(String(name)=="amapvault");readonly=ro;return !openFail;}
 bool isKey(const char *key){return nvs.count(key)!=0;}
 size_t getBytesLength(const char *key){return nvs.at(key).size();}
 size_t getBytes(const char *key,void *out,size_t cap){const auto &v=nvs.at(key);if(v.size()>cap)return 0;memcpy(out,v.data(),v.size());return v.size();}
 size_t putBytes(const char *key,const void *data,size_t n){assert(!readonly);if(writeFail)return 0;++writes;auto p=(const uint8_t*)data;nvs[key]={p,p+n};return n;}
 bool remove(const char *key){assert(!readonly);return nvs.erase(key)!=0;}
 void end(){}
};
#include "../cockpit_amap_config.h"
static bool has(const char *field){return server.result.find(field)!=String::npos;}
int main(){
 server.args["action"]="read";httpCockpitAmapConfig();assert(server.status==404&&has("not_saved"));
 server.args={{"action","save"},{"key","TestOnlyAmapKey"},{"security","TestOnlyAmapCode"}};
 server.headers["Origin"]="null";httpCockpitAmapConfig();assert(server.status==403&&writes==0);
 server.headers["Origin"]="http://100.64.66.1";server.headers["X-Cockpit-Config"]="";httpCockpitAmapConfig();assert(server.status==403);
 server.headers["X-Cockpit-Config"]="1";server.connection.local=sta;httpCockpitAmapConfig();assert(server.status==403);
 server.connection.local=ap;server.host="100.64.66.1:80";
 nvs["v1"]={1,2,3};nvs["unrelated"]={42};openFail=true;httpCockpitAmapConfig();assert(server.status==503&&has("nvs_open_failed"));
 now=1000;openFail=false;writeFail=true;httpCockpitAmapConfig();assert(server.status==503&&has("nvs_write_failed")&&nvs.count("v1"));
 now=2000;writeFail=false;httpCockpitAmapConfig();assert(server.status==200&&writes==1&&!has("TestOnly")&&!nvs.count("v1"));
 assert(nvs.at("plain1").size()==130&&nvs.count("unrelated"));
 server.args={{"action","read"}};httpCockpitAmapConfig();assert(server.status==200&&has("TestOnlyAmapKey")&&has("TestOnlyAmapCode"));
 server.headers["Origin"]="http://other.invalid";httpCockpitAmapConfig();assert(server.status==403&&!has("TestOnly"));
 server.headers["Origin"]="http://100.64.66.1";nvs["plain1"].resize(1);httpCockpitAmapConfig();assert(server.status==503&&has("nvs_read_failed"));
 server.args={{"action","clear"}};httpCockpitAmapConfig();assert(server.status==429);now=3000;httpCockpitAmapConfig();assert(server.status==200&&nvs.count("unrelated")&&!nvs.count("plain1"));
 puts("PASS: AMap AP-origin scope, plaintext record, save/read/clear, legacy retention on failure, and distinct NVS errors");
}
