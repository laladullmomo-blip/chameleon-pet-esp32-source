// SPDX-License-Identifier: MIT
#include "chameleon_forest_store.h"
#include "nvs.h"
#include <cstring>
#include <type_traits>

namespace ch_forest_store {
namespace {
struct Record {uint32_t magic=0x43484631,version=1;ch_forest::State state;uint32_t crc=0;};
static_assert(sizeof(Record)==kRecordBytes&&offsetof(Record,state)==8&&offsetof(Record,crc)==60,"Forest v1 ABI");
static_assert(std::has_unique_object_representations<ch_forest::State>::value,"Forest payload has no padding");
static_assert(sizeof(nvs_handle_t)==sizeof(uint32_t),"NVS handle storage");
uint32_t checksum(const Record &record){
 auto *bytes=reinterpret_cast<const uint8_t *>(&record);uint32_t crc=0xffffffffu;
 for(size_t i=0;i<offsetof(Record,crc);++i){crc^=bytes[i];for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xedb88320u:0);}
 return ~crc;
}
}
Store::~Store(){close();}
void Store::close(){if(opened_)nvs_close(static_cast<nvs_handle_t>(handle_));opened_=false;handle_=0;}
LoadStatus Store::open(bool ready,ch_forest::State &state){
 close();status_=SaveStatus::None;if(!ready)return LoadStatus::Unavailable;
 nvs_handle_t handle=0;if(nvs_open("ch_forest",NVS_READWRITE,&handle)!=ESP_OK)return LoadStatus::Unavailable;
 handle_=handle;opened_=true;size_t size=0;const auto query=nvs_get_blob(handle,"forest",nullptr,&size);
 if(query==ESP_ERR_NVS_NOT_FOUND)return LoadStatus::Fresh; // Keep initialized receipts.
 if(query!=ESP_OK){close();return LoadStatus::Unavailable;}
 if(size!=kRecordBytes){close();return LoadStatus::Invalid;}
 Record record{};const auto read=nvs_get_blob(handle,"forest",&record,&size);
 if(read!=ESP_OK){close();return LoadStatus::Unavailable;}
 if(size!=kRecordBytes||record.magic!=0x43484631||record.version!=1||record.crc!=checksum(record)||!ch_forest::valid_state(record.state)){close();return LoadStatus::Invalid;}
 state=record.state;return LoadStatus::Loaded;
}
bool Store::save(const ch_forest::State &state){
 if(!opened_){if(status_!=SaveStatus::Uncertain)status_=SaveStatus::Rejected;return false;}
 if(!ch_forest::valid_state(state)){status_=SaveStatus::Rejected;close();return false;}
 Record record{};record.state=state;record.crc=checksum(record);
 auto result=nvs_set_blob(static_cast<nvs_handle_t>(handle_),"forest",&record,sizeof(record));
 if(result==ESP_OK)result=nvs_commit(static_cast<nvs_handle_t>(handle_));
 // set_blob writes immediately. Error does not establish a Flash rollback.
 if(result!=ESP_OK){status_=SaveStatus::Uncertain;close();return false;}
 status_=SaveStatus::Saved;return true;
}
}
