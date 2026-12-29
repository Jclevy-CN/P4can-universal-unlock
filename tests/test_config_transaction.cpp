#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <cstdio>
std::map<std::string,std::vector<uint8_t>> store;
int failWrite=0,writeCount=0,failRead=0,readCount=0;
struct Preferences{
 bool begin(const char*,bool){return true;}
 void end(){}
 bool isKey(const char*k){return store.count(k);}
 size_t getBytesLength(const char*k){return isKey(k)?store[k].size():0;}
 size_t getBytes(const char*k,void*out,size_t n){
   if(++readCount==failRead||getBytesLength(k)!=n)return 0;
   memcpy(out,store[k].data(),n);return n;
 }
 size_t putBytes(const char*k,const void*in,size_t n){
   if(++writeCount==failWrite)return 0;
   auto p=static_cast<const uint8_t*>(in);store[k]={p,p+n};return n;
 }
};
#include "vehicle_profile_store.h"
using configtxn::Result;
constexpr configtxn::Keys keys{"a","b","commit"};
const uint8_t oldCfg[]={1,0,5},newCfg[]={1,1,9};
uint8_t out[8];size_t len;
Result load(){return configtxn::load("test",keys,out,sizeof(out),len);}
void counters(){failRead=failWrite=writeCount=readCount=0;}
int main(){
 assert(load()==Result::Missing);
 // Stage succeeded but marker failed on the first configuration.
 failWrite=2;assert(!configtxn::save("test",keys,oldCfg,sizeof(oldCfg)));
 counters();assert(load()==Result::Fault);
 assert(configtxn::save("test",keys,oldCfg,sizeof(oldCfg)));
 assert(load()==Result::Valid&&len==3&&memcmp(out,oldCfg,3)==0);
 // Interrupt after a replacement slot is written: never load the candidate
 // nor silently reactivate the previous generation.
 counters();failWrite=2;assert(!configtxn::save("test",keys,newCfg,sizeof(newCfg)));
 counters();assert(load()==Result::Fault);
 assert(configtxn::save("test",keys,newCfg,sizeof(newCfg)));
 assert(load()==Result::Valid&&memcmp(out,newCfg,3)==0);
 // Corrupt committed payload, then explicit replacement. No legacy fallback.
 store["b"].back()^=0x55;assert(load()==Result::Fault);
 // A corrupt predecessor must never result in a successful but unbootable save.
 counters();assert(!configtxn::save("test",keys,oldCfg,sizeof(oldCfg)));
 assert(writeCount==0&&load()==Result::Fault);
 store.clear();counters();
 // Read #1 verifies the staged payload. No read is allowed after publication.
 failRead=2;assert(configtxn::save("test",keys,newCfg,sizeof(newCfg)));
 assert(readCount==1);counters();
 assert(load()==Result::Valid&&memcmp(out,newCfg,3)==0);
 counters();failRead=2;assert(!configtxn::save("test",keys,oldCfg,sizeof(oldCfg)));
 assert(writeCount==0);counters();assert(load()==Result::Valid&&memcmp(out,newCfg,3)==0);
 counters();failRead=1;assert(load()==Result::Fault);counters();
 store["commit"][0]^=1;assert(load()==Result::Fault);
 assert(!configtxn::save("test",keys,newCfg,sizeof(newCfg)));
 store.clear();assert(load()==Result::Missing);
 VehicleProfileRecord profile = {};
 store["profile"]={3}; // old schema is not a transaction
 assert(vehicleProfileReadRecord(profile)==Result::Missing);
 assert(!vehicleProfileSave(4,2,0)&&!vehicleProfileSave(1,2,1));
 counters(); failWrite=2;
 assert(!vehicleProfileSave(4,2,2));
 counters(); assert(vehicleProfileReadRecord(profile)==Result::Fault);
 assert(vehicleProfileSave(4,2,2));
 assert(vehicleProfileReadRecord(profile)==Result::Valid&&profile.id==4&&profile.turn==2);
 counters();failWrite=1;assert(!vehicleProfileSave(1,1,1));
 counters();assert(vehicleProfileReadRecord(profile)==Result::Valid&&profile.id==4);
 counters();failWrite=2;assert(!vehicleProfileSave(1,1,1));
 counters();assert(vehicleProfileReadRecord(profile)==Result::Fault);
 assert(vehicleProfileSave(1,1,1));
 assert(vehicleProfileReadRecord(profile)==Result::Valid&&profile.id==1&&profile.topology==1&&profile.turn==1);
 store["profileB"].back()^=1;
 assert(vehicleProfileReadRecord(profile)==Result::Fault);
 store.clear();const uint8_t invalid[]={1,4,2,0};
 assert(configtxn::save(VEHICLE_PROFILE_NAMESPACE,profileKeys,invalid,sizeof(invalid)));
 assert(vehicleProfileReadRecord(profile)==Result::Fault);
 puts("PASS: atomic configuration slots, interrupted commit, corrupt payload/marker, explicit recovery, reset");
}
