#pragma once

// Personal-testing mode requested by the operator. NVS stores plaintext.
// A single blob avoids an inconsistent key/code pair if a write fails.
struct CockpitAmapConfig { char key[65]; char code[65]; };
static_assert(sizeof(CockpitAmapConfig)==130, "AMap config record layout");

static bool cockpitAmapCredentialValid(const char *s,size_t n){
  if(n<8||n>64)return false;
  for(size_t i=0;i<n;++i){const char c=s[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')))return false;}
  return true;
}

static void httpCockpitAmapConfig(){
  cockpitHeaders();
  const IPAddress ap=WiFi.softAPIP(),peer=server.client().remoteIP();
  const String host=ap.toString(),requestHost=server.hostHeader(),origin=server.header("Origin");
  const String expected=String("http://")+host;
  auto reply=[](int status,const char *json){server.send(status,"application/json",json);};
  // The absence of a user passphrase is intentional, not a public secret API:
  // require the management AP interface and an origin-bound custom POST header.
  if(!p4NetworkApAddressMatches(ap)||server.client().localIP()!=ap||
      peer[0]!=ap[0]||peer[1]!=ap[1]||peer[2]!=ap[2]||
      (requestHost!=host&&requestHost!=host+":80")||
      (origin!=expected&&origin!=expected+":80")||server.header("X-Cockpit-Config")!="1"){
    reply(403,"{\"error\":\"local_ap_only\"}");return;
  }
  const String action=server.arg("action");
  if(action!="read"&&action!="save"&&action!="clear"){
    reply(400,"{\"error\":\"invalid_action\"}");return;
  }
  CockpitAmapConfig record={};
  if(action=="save"){
    const String key=server.arg("key"),code=server.arg("security");
    if(!cockpitAmapCredentialValid(key.c_str(),key.length())||!cockpitAmapCredentialValid(code.c_str(),code.length())){
      reply(400,"{\"error\":\"invalid_credentials\"}");return;
    }
    memcpy(record.key,key.c_str(),key.length());memcpy(record.code,code.c_str(),code.length());
  }
  if(action!="read"){
    static bool seen;
    static uint32_t last;
    const uint32_t now=millis();
    if(seen&&(uint32_t)(now-last)<1000u){
      server.sendHeader("Retry-After","1");reply(429,"{\"error\":\"retry\"}");return;
    }
    seen=true;last=now;
  }
  Preferences prefs;
  if(!prefs.begin("amapvault",action=="read")){
    reply(action=="read"?404:503,action=="read"?"{\"error\":\"not_saved\"}":"{\"error\":\"nvs_open_failed\"}");return;
  }
  if(action=="read"){
    const bool exists=prefs.isKey("plain1");
    const bool ok=exists&&prefs.getBytesLength("plain1")==sizeof(record)&&
        prefs.getBytes("plain1",&record,sizeof(record))==sizeof(record);
    prefs.end();
    if(!exists){reply(404,"{\"error\":\"not_saved\"}");return;}
    if(!ok||!cockpitAmapCredentialValid(record.key,strnlen(record.key,sizeof(record.key)))||
        !cockpitAmapCredentialValid(record.code,strnlen(record.code,sizeof(record.code)))){
      reply(503,"{\"error\":\"nvs_read_failed\"}");return;
    }
    char json[176];
    snprintf(json,sizeof(json),"{\"ok\":true,\"key\":\"%s\",\"security\":\"%s\"}",record.key,record.code);
    reply(200,json);
    return;
  }
  if(action=="save"){
    const bool ok=prefs.putBytes("plain1",&record,sizeof(record))==sizeof(record);
    // Supersede, do not try to decrypt, the previous encrypted version.
    if(ok&&prefs.isKey("v1")) (void)prefs.remove("v1");
    prefs.end();
    reply(ok?200:503,ok?"{\"ok\":true}":"{\"error\":\"nvs_write_failed\"}");
    return;
  }
  const bool plainOk=!prefs.isKey("plain1")||prefs.remove("plain1");
  const bool legacyOk=!prefs.isKey("v1")||prefs.remove("v1");
  prefs.end();
  reply(plainOk&&legacyOk?200:503,plainOk&&legacyOk?"{\"ok\":true}":"{\"error\":\"nvs_clear_failed\"}");
}
