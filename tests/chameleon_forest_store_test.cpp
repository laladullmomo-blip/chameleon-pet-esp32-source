#include "chameleon_forest_store.h"
#include "nvs.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace {
using Bytes=std::vector<uint8_t>;
std::map<std::string,Bytes> db;
std::map<nvs_handle_t,std::string> handles;
nvs_handle_t serial=1;
unsigned writes=0,commits=0,closes=0,groups=0;
bool open_error=false,query_error=false,read_error=false;
enum class Failure { None,Before,After,Commit };
Failure failure=Failure::None;
constexpr const char *path="ch_forest/forest";
uint32_t crc(const Bytes &data){uint32_t value=~0u;for(size_t i=0;i<60;++i){value^=data[i];for(int bit=0;bit<8;++bit)value=(value>>1)^(0xedb88320u&static_cast<uint32_t>(-static_cast<int32_t>(value&1)));}return ~value;}
void checksum(Bytes &data){const auto c=crc(data);for(unsigned i=0;i<4;++i)data[60+i]=static_cast<uint8_t>(c>>(i*8));}
ch_forest::State sample(){ch_forest::State s;s.day=20261031;s.meals=18;s.strokes=23;s.encounters=4;s.materials[0]=7;s.forage_used=1;s.forage_wait_ms=12345;assert(ch_forest::valid_state(s));return s;}
Bytes legacy_record(){Bytes bytes(64);const uint32_t magic=0x43484631,version=1;const auto s=sample();std::memcpy(bytes.data(),&magic,4);std::memcpy(bytes.data()+4,&version,4);std::memcpy(bytes.data()+8,&s,52);checksum(bytes);return bytes;}
std::string key(nvs_handle_t h,const char *name){assert(handles.count(h));return handles.at(h)+"/"+name;}
void rejected(const Bytes &bytes,ch_forest_store::LoadStatus result=ch_forest_store::LoadStatus::Invalid){
 db[path]=bytes;const auto before=db;const auto old_writes=writes;ch_forest_store::Store store;auto state=sample();state.materials[0]=9;const auto initial=state;
 assert(store.open(true,state)==result&&!store.writable()&&std::memcmp(&state,&initial,sizeof(state))==0);
 assert(!store.save(sample())&&db==before&&writes==old_writes);
}
void run(const char *name,const std::function<void()> &test){
 assert(handles.empty());db.clear();serial=1;writes=commits=closes=0;open_error=query_error=read_error=false;failure=Failure::None;
 test();assert(handles.empty());++groups;std::printf("PASS %s\n",name);
}
}
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *out){assert(std::string(name)=="ch_forest"&&mode==NVS_READWRITE);if(open_error)return ESP_FAIL;*out=serial++;handles[*out]=name;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(handles.erase(h)==1);++closes;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *name,void *out,size_t *size){
 const auto p=key(h,name);assert(p==path);if((!out&&query_error)||(out&&read_error))return ESP_FAIL;
 if(!db.count(p))return ESP_ERR_NVS_NOT_FOUND;
 if(!out){*size=db.at(p).size();return ESP_OK;}
 if(*size<db.at(p).size()){*size=db.at(p).size();return ESP_ERR_NVS_INVALID_LENGTH;}
 std::memcpy(out,db.at(p).data(),db.at(p).size());*size=db.at(p).size();return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *name,const void *data,size_t size){
 ++writes;const auto p=key(h,name);assert(p==path&&size==64);if(failure==Failure::Before)return ESP_FAIL;
 const auto *bytes=static_cast<const uint8_t *>(data);db[p]=Bytes(bytes,bytes+size);return failure==Failure::After?static_cast<esp_err_t>(0x1108):ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h){assert(handles.count(h));++commits;return failure==Failure::Commit?ESP_FAIL:ESP_OK;}
int main(){
 using namespace ch_forest_store;
 run("fresh open preserves initialized receipts without writing",[]{Store store;auto s=sample();assert(store.open(true,s)==LoadStatus::Fresh&&s.meals==18&&s.strokes==23&&writes==0);});
 run("historical 64 byte wire record loads and saves identically",[]{db[path]=legacy_record();Store store;ch_forest::State s;assert(store.open(true,s)==LoadStatus::Loaded&&s.materials[0]==7);assert(store.save(s)&&db.at(path)==legacy_record()&&store.last_save_status()==SaveStatus::Saved);});
 run("all 512 single bit corruptions preserve the original record",[]{const auto bytes=legacy_record();for(size_t i=0;i<64;++i)for(unsigned bit=0;bit<8;++bit){auto bad=bytes;bad[i]^=static_cast<uint8_t>(1u<<bit);rejected(bad);}});
 run("bad sizes versions and valid CRC domain errors stay read only",[]{
  rejected({});auto b=legacy_record();b.pop_back();rejected(b);b=legacy_record();b.push_back(0);rejected(b);
  b=legacy_record();b[4]=2;checksum(b);rejected(b);b=legacy_record();b[8+offsetof(ch_forest::State,reserved)]=1;checksum(b);rejected(b);
 });
 run("open query and read errors do not expose partial state",[]{
  auto s=sample();Store store;open_error=true;assert(store.open(true,s)==LoadStatus::Unavailable&&s.meals==18);open_error=false;
  query_error=true;rejected(legacy_record(),LoadStatus::Unavailable);query_error=false;read_error=true;rejected(legacy_record(),LoadStatus::Unavailable);
 });
 run("prewrite failure is uncertain and cannot retry until a new session",[]{
  const auto old=legacy_record();db[path]=old;Store store;auto s=sample();assert(store.open(true,s)==LoadStatus::Loaded);s.materials[0]=8;failure=Failure::Before;
  assert(!store.save(s)&&store.last_save_status()==SaveStatus::Uncertain&&!store.writable()&&db.at(path)==old&&commits==0);
  failure=Failure::None;assert(!store.save(s)&&writes==1&&store.last_save_status()==SaveStatus::Uncertain);assert(store.open(true,s)==LoadStatus::Loaded&&s.materials[0]==7);
 });
 for(const auto f:{Failure::After,Failure::Commit})run(f==Failure::After?"postwrite error may already persist the new value":"commit error cannot be treated as a Flash rollback",[f]{
  db[path]=legacy_record();Store store;auto s=sample();assert(store.open(true,s)==LoadStatus::Loaded);s.materials[0]=8;failure=f;
  assert(!store.save(s)&&store.last_save_status()==SaveStatus::Uncertain&&!store.writable());const auto durable=db.at(path);failure=Failure::None;
  assert(!store.save(sample())&&writes==1&&db.at(path)==durable);assert(store.open(true,s)==LoadStatus::Loaded&&s.materials[0]==8&&store.save(s));
 });
 run("invalid outgoing state is rejected before any device call",[]{Store store;auto s=sample();assert(store.open(true,s)==LoadStatus::Fresh);s.reserved=1;assert(!store.save(s)&&writes==0&&store.last_save_status()==SaveStatus::Rejected&&!store.writable());});
 run("reopening releases the old handle and other namespaces remain intact",[]{
  db["chameleon/state"]={1,2};db["ch_world/life"]={3,4};db["ch_alarm/alarm"]={5,6};const auto before=db;Store store;auto s=sample();
  assert(store.open(true,s)==LoadStatus::Fresh&&store.open(true,s)==LoadStatus::Fresh&&closes==1);assert(store.save(s));
  for(const auto &entry:before)assert(db.at(entry.first)==entry.second);assert(handles.size()==1);
 });
 std::printf("Forest store checks: %u groups passed; unchanged 64-byte record.\n",groups);
}
