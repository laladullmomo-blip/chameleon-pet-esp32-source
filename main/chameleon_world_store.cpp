#include "chameleon_world_store.h"
#include "nvs.h"
#include <array>
#include <cstring>
#include <type_traits>

namespace ch_world_store {
namespace {
constexpr uint32_t kMagic=0x574c4431;
constexpr uint16_t kVersion=1;
constexpr size_t kStateOffset=12,kCrcOffset=kStateOffset+sizeof(ch_world::State);
using Record=std::array<uint8_t,kRecordBytes>;
static_assert(std::has_unique_object_representations<ch_world::State>::value,"World payload must not contain uninitialized padding");
static_assert(sizeof(nvs_handle_t)==sizeof(uint32_t),"NVS handle storage");
static_assert(kCrcOffset+4==kRecordBytes,"World record must contain no wire padding");

void put16(uint8_t *bytes,uint16_t value){bytes[0]=static_cast<uint8_t>(value);bytes[1]=static_cast<uint8_t>(value>>8);}
void put32(uint8_t *bytes,uint32_t value){for(unsigned i=0;i<4;++i)bytes[i]=static_cast<uint8_t>(value>>(8*i));}
uint16_t get16(const uint8_t *bytes){return static_cast<uint16_t>(bytes[0]|static_cast<uint16_t>(bytes[1])<<8);}
uint32_t get32(const uint8_t *bytes){uint32_t value=0;for(unsigned i=0;i<4;++i)value|=static_cast<uint32_t>(bytes[i])<<(8*i);return value;}
uint32_t crc32(const uint8_t *bytes,size_t size){
    uint32_t crc=0xffffffffu;
    while(size--){crc^=*bytes++;for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0xedb88320u:0);}
    return ~crc;
}
Record encode(const ch_world::State &state){
    Record record{};
    put32(record.data(),kMagic);put16(record.data()+4,kVersion);
    put16(record.data()+6,sizeof(state)); // bytes 8..11 reserved and zero.
    std::memcpy(record.data()+kStateOffset,&state,sizeof(state));
    put32(record.data()+kCrcOffset,crc32(record.data(),kCrcOffset));
    return record;
}
bool decode(const Record &record,ch_world::State &state){
    if(get32(record.data())!=kMagic||get16(record.data()+4)!=kVersion||
       get16(record.data()+6)!=sizeof(state)||get32(record.data()+8)!=0||
       get32(record.data()+kCrcOffset)!=crc32(record.data(),kCrcOffset))return false;
    ch_world::State decoded{};
    std::memcpy(&decoded,record.data()+kStateOffset,sizeof(decoded));
    if(!ch_world::valid_state(decoded))return false;
    state=decoded;return true;
}
}

Store::~Store(){close();}
void Store::close(){
    if(opened_)nvs_close(static_cast<nvs_handle_t>(handle_));
    handle_=0;opened_=writable_=false;
}
LoadStatus Store::open(bool storage_ready,ch_world::State &state){
    close();save_status_=SaveStatus::None;
    if(!storage_ready)return LoadStatus::Unavailable;
    nvs_handle_t handle=0;
    if(nvs_open("ch_world",NVS_READWRITE,&handle)!=ESP_OK)return LoadStatus::Unavailable;
    handle_=handle;opened_=true;
    size_t size=0;const auto query=nvs_get_blob(handle,"life",nullptr,&size);
    if(query==ESP_ERR_NVS_NOT_FOUND){state=ch_world::State{};writable_=true;return LoadStatus::Fresh;}
    if(query!=ESP_OK){close();return LoadStatus::Unavailable;}
    if(size!=kRecordBytes){close();return LoadStatus::Invalid;}
    Record record{};
    const auto read=nvs_get_blob(handle,"life",record.data(),&size);
    if(read!=ESP_OK){close();return LoadStatus::Unavailable;}
    if(size!=record.size()||!decode(record,state)){close();return LoadStatus::Invalid;}
    writable_=true;return LoadStatus::Loaded;
}
bool Store::save(const ch_world::State &state){
    if(!opened_||!writable_){
        if(save_status_!=SaveStatus::Uncertain)save_status_=SaveStatus::Rejected;
        return false;
    }
    if(!ch_world::valid_state(state)){save_status_=SaveStatus::Rejected;close();return false;}
    const auto record=encode(state);
    auto error=nvs_set_blob(static_cast<nvs_handle_t>(handle_),"life",record.data(),record.size());
    if(error==ESP_OK)error=nvs_commit(static_cast<nvs_handle_t>(handle_));
    // IDF's set_blob() writes immediately; commit() is not a transaction
    // boundary. Even a failed call (notably REMOVE_FAILED) may have persisted
    // the new record, so never promise that closing the handle rolls it back.
    if(error!=ESP_OK){save_status_=SaveStatus::Uncertain;close();return false;}
    save_status_=SaveStatus::Saved;
    return true;
}
} // namespace ch_world_store
