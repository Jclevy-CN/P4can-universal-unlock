#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef ARDUINO
#include "nvs_checked.h"
using ConfigReadPreferences = CheckedPreferences;
static inline bool configReadHealthy(CheckedPreferences &p) { return p.ok(); }
#else
using ConfigReadPreferences = Preferences;
static inline bool configReadHealthy(Preferences &) { return true; }
#endif

// Two durable slots and a separate committed generation. Never choose a newer
// candidate merely because its payload is valid. All callers serialize writes
// with their feature's TX barrier; legacy keys are read-only migration sources.
namespace configtxn {
struct Keys { const char *a; const char *b; const char *commit; };
enum class Result { Missing, Valid, Fault };
constexpr size_t MaxPayload=112, Header=12;
inline void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
inline uint32_t get32(const uint8_t *p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
inline uint32_t crc(const uint8_t *data,size_t n){
  uint32_t c=~uint32_t(0);for(size_t i=0;i<n;++i){c^=data[i];for(int b=0;b<8;++b)c=(c>>1)^((c&1u)?0xedb88320u:0u);}return ~c;
}
inline const char *slot(Keys k,uint32_t gen){return (gen&1u)?k.a:k.b;}
inline Result generation(ConfigReadPreferences &p,Keys k,uint32_t &gen){
  gen=0; const bool has=p.isKey(k.commit);
  if(!configReadHealthy(p))return Result::Fault;
  if(!has)return Result::Missing;
  uint8_t raw[8]={};
  if(p.getBytesLength(k.commit)!=sizeof(raw)||p.getBytes(k.commit,raw,sizeof(raw))!=sizeof(raw)||!configReadHealthy(p))return Result::Fault;
  gen=get32(raw);
  return gen&&get32(raw+4)==~gen?Result::Valid:Result::Fault;
}
inline bool record(ConfigReadPreferences &p,const char *key,uint32_t gen,uint8_t *out,size_t cap,size_t &len){
  uint8_t raw[Header+MaxPayload]={};
  const size_t n=p.getBytesLength(key);
  if(n<Header||n>sizeof(raw)||p.getBytes(key,raw,n)!=n||!configReadHealthy(p))return false;
  if(raw[0]!=0x50||raw[1]!=0x34||raw[2]!=1u||raw[3]!=n-Header||get32(raw+4)!=gen||n-Header>cap)return false;
  const uint32_t expected=get32(raw+8);put32(raw+8,0);
  if(crc(raw,n)!=expected)return false;
  len=n-Header;memcpy(out,raw+Header,len);return true;
}
inline Result load(const char *ns,Keys k,uint8_t *out,size_t cap,size_t &len){
  ConfigReadPreferences p; if(!p.begin(ns,true))return Result::Fault;
  uint32_t gen=0;const auto status=generation(p,k,gen);
  if(status==Result::Missing){
    const bool staged=p.isKey(k.a)||p.isKey(k.b);
    return staged||!configReadHealthy(p)?Result::Fault:Result::Missing;
  }
  if(status!=Result::Valid||!record(p,slot(k,gen),gen,out,cap,len))return Result::Fault;
  // An interrupted newer write is evidence of an uncertain configuration.
  // Do not silently re-arm the older committed settings on reboot.
  const char *other=slot(k,gen^1u);
  if(p.isKey(other)){
    uint8_t old[MaxPayload];size_t oldLen=0;
    if(gen<=1u||!record(p,other,gen-1u,old,sizeof(old),oldLen))return Result::Fault;
  }
  return configReadHealthy(p)?Result::Valid:Result::Fault;
}
inline bool writeVerified(Preferences &p,const char *key,const uint8_t *raw,size_t n){
  uint8_t read[Header+MaxPayload]={};
  return n<=sizeof(read)&&p.putBytes(key,raw,n)==n&&p.getBytesLength(key)==n&&p.getBytes(key,read,n)==n&&memcmp(raw,read,n)==0;
}
// Read only the acknowledged committed generation, ignoring any prepared
// successor. A damaged marker is never guessed.
inline Result loadCommitted(const char *ns,Keys k,uint8_t *out,size_t cap,size_t &len){
  ConfigReadPreferences p;if(!p.begin(ns,true))return Result::Fault;
  uint32_t gen=0;const auto status=generation(p,k,gen);
  if(status!=Result::Valid)return status;
  if(record(p,slot(k,gen),gen,out,cap,len))return Result::Valid;
  return Result::Fault;
}
// Timings include staging, verification and publication under the caller's
// barrier. Count completed attempts, not contention before the lock.
#ifdef ARDUINO
static uint32_t attempts=0, maxSaveMs=0, overWindow=0;
struct SaveTimer {
  const uint32_t started=millis();
  ~SaveTimer(){
    const uint32_t ms=millis()-started;
    __atomic_fetch_add(&attempts,1u,__ATOMIC_RELAXED);
    if(ms>14u)__atomic_fetch_add(&overWindow,1u,__ATOMIC_RELAXED);
    uint32_t old=__atomic_load_n(&maxSaveMs,__ATOMIC_RELAXED);
    while(old<ms&&!__atomic_compare_exchange_n(&maxSaveMs,&old,ms,false,__ATOMIC_RELAXED,__ATOMIC_RELAXED)){}
  }
};
#endif
inline bool save(const char *ns,Keys k,const uint8_t *payload,size_t len){
#ifdef ARDUINO
  SaveTimer timer;
#endif
  if(!payload||!len||len>MaxPayload)return false;
  ConfigReadPreferences r; if(!r.begin(ns,true))return false;
  uint32_t gen=0;const auto status=generation(r,k,gen);
  // The current slot will become the predecessor checked by load(). Do
  // not publish a generation that cannot survive that exact boot check.
  // A damaged committed baseline requires an explicit settings reset.
  if(status==Result::Valid){
    uint8_t previous[MaxPayload];size_t n=0;
    if(!record(r,slot(k,gen),gen,previous,sizeof(previous),n))return false;
  }else if(status==Result::Missing&&r.isKey(k.b))return false;
  if(!configReadHealthy(r))return false;
  r.end();
  if(status==Result::Fault||gen==UINT32_MAX)return false;
  const uint32_t next=gen+1u;uint8_t raw[Header+MaxPayload]={0x50,0x34,1u,uint8_t(len)};
  put32(raw+4,next);memcpy(raw+Header,payload,len);put32(raw+8,crc(raw,Header+len));
  Preferences p;if(!p.begin(ns,false))return false;
  uint8_t marker[8];put32(marker,next);put32(marker+4,~next);
  // Preferences::putBytes acknowledges the NVS commit. For callers that
  // stage/verify before committing, do not turn a successful final commit
  // into a reported failure merely because a subsequent read is unavailable.
  const bool saved=writeVerified(p,slot(k,next),raw,Header+len)&&
    p.putBytes(k.commit,marker,sizeof(marker))==sizeof(marker);
  p.end();return saved;
}
}
