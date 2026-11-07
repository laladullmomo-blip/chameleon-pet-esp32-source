#include "chameleon_world_store.h"
#include "nvs.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

namespace {
using Bytes=std::vector<uint8_t>;
using Database=std::map<std::string,Bytes>;
Database database;
std::map<nvs_handle_t,std::string> handles;
nvs_handle_t serial=1;
unsigned opens=0,closes=0,queries=0,reads=0,writes=0,commits=0;
bool fail_open=false,fail_query=false,fail_read=false,fail_set=false,fail_after_set=false,fail_commit=false;
constexpr esp_err_t kRemoveFailed=0x1108; // ESP_ERR_NVS_REMOVE_FAILED in fixed IDF6.0.2.
int returned_length_delta=0;
constexpr const char *kPath="ch_world/life";

std::string key(nvs_handle_t handle,const char *name){
    const auto found=handles.find(handle);assert(found!=handles.end());
    return found->second+"/"+name;
}
void reset_mock(){
    assert(handles.empty());database.clear();serial=1;
    opens=closes=queries=reads=writes=commits=0;
    fail_open=fail_query=fail_read=fail_set=fail_after_set=fail_commit=false;returned_length_delta=0;
}
uint32_t crc(const uint8_t *bytes,size_t size){
    uint32_t value=0xffffffffu;
    for(size_t i=0;i<size;++i){value^=bytes[i];for(unsigned bit=0;bit<8;++bit)value=(value>>1)^(0xedb88320u&static_cast<uint32_t>(-static_cast<int32_t>(value&1)));}
    return value^0xffffffffu;
}
void checksum(Bytes &bytes){
    assert(bytes.size()==ch_world_store::kRecordBytes);
    const uint32_t value=crc(bytes.data(),bytes.size()-4);
    for(unsigned i=0;i<4;++i)bytes[bytes.size()-4+i]=static_cast<uint8_t>(value>>(8*i));
}
ch_world::State sample(){
    ch_world::State state{};
    state.powered_ms=1234567;state.meals=18;state.strokes=23;state.games=8;
    state.visited_mask=0x2b;state.seeds=7;state.found_hide=2;state.found_clues=4;
    state.neighbor_visits[0]=3;state.neighbor_visits[1]=2;state.neighbor_visits[2]=1;
    state.traits[0]=8;state.traits[1]=6;state.traits[2]=11;
    state.food_counts[0]=4;state.food_counts[2]=3;
    state.plots[2].kind=static_cast<uint8_t>(ch_world::Plant::Flower);
    state.plots[2].growth_ms=600000;state.plots[2].water=1;state.plots[2].sun=1;
    state.plots[2].water_wait_ms=12345;state.plots[2].sun_wait_ms=23456;
    assert(ch_world::valid_state(state));return state;
}
Bytes valid_record(){
    ch_world_store::Store store;ch_world::State initial{};
    assert(store.open(true,initial)==ch_world_store::LoadStatus::Fresh);
    assert(store.save(sample()));return database.at(kPath);
}
void expect_rejected(const Bytes &bytes,ch_world_store::LoadStatus expected=ch_world_store::LoadStatus::Invalid){
    database[kPath]=bytes;const auto before=database;const unsigned old_writes=writes;
    ch_world_store::Store store;auto output=sample();output.seeds=11;const auto untouched=output;
    assert(store.open(true,output)==expected&&!store.writable());
    assert(std::memcmp(&output,&untouched,sizeof(output))==0);
    assert(!store.save(sample())&&writes==old_writes&&database==before);
}
}

esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *handle){
    ++opens;assert(std::string(name)=="ch_world"&&mode==NVS_READWRITE&&handle);
    if(fail_open)return ESP_FAIL;
    *handle=serial++;assert(!handles.count(*handle));handles[*handle]=name;return ESP_OK;
}
void nvs_close(nvs_handle_t handle){
    assert(handles.count(handle));++closes;handles.erase(handle);
}
esp_err_t nvs_get_blob(nvs_handle_t handle,const char *name,void *output,size_t *size){
    assert(size);const auto path=key(handle,name);assert(path==kPath);
    if(!output){++queries;if(fail_query)return ESP_FAIL;}
    else{++reads;if(fail_read)return ESP_FAIL;}
    const auto found=database.find(path);if(found==database.end())return ESP_ERR_NVS_NOT_FOUND;
    if(!output){*size=found->second.size();return ESP_OK;}
    if(*size<found->second.size()){*size=found->second.size();return ESP_ERR_NVS_INVALID_LENGTH;}
    std::memcpy(output,found->second.data(),found->second.size());
    *size=static_cast<size_t>(static_cast<int>(found->second.size())+returned_length_delta);return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t handle,const char *name,const void *data,size_t size){
    ++writes;const auto path=key(handle,name);assert(path==kPath&&data&&size==ch_world_store::kRecordBytes);
    if(fail_set)return ESP_FAIL;
    // SDK set_blob -> Storage::writeItem performs the Flash write before
    // returning. REMOVE_FAILED may mean only deletion of the old blob failed.
    const auto *bytes=static_cast<const uint8_t *>(data);database[path]=Bytes(bytes,bytes+size);
    return fail_after_set?kRemoveFailed:ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle){
    ++commits;assert(handles.count(handle));if(fail_commit)return ESP_FAIL;
    // NVSHandleSimple::commit is a no-op in the project's fixed SDK.
    return ESP_OK;
}

int main(){
    using ch_world_store::LoadStatus;using ch_world_store::SaveStatus;using ch_world_store::Store;
    static_assert(sizeof(ch_world::State)==168&&ch_world_store::kRecordBytes==184,"Persistent ABI");
    static_assert(!std::is_copy_constructible<Store>::value&&!std::is_copy_assignable<Store>::value,"A storage handle has one owner");
    const auto *known=reinterpret_cast<const uint8_t *>("123456789");assert(crc(known,9)==0xcbf43926u);
    unsigned groups=0;
    const auto run=[&](const char *name,const std::function<void()> &body){reset_mock();body();assert(handles.empty()&&opens==closes+(fail_open?1u:0u));++groups;std::printf("PASS %s\n",name);};
    run("storage-not-ready leaves caller and all namespaces untouched",[]{
        Store store;auto output=sample();const auto before=output;
        assert(store.open(false,output)==LoadStatus::Unavailable&&!store.writable());
        assert(!store.save(sample())&&opens==0&&writes==0&&std::memcmp(&before,&output,sizeof(output))==0);
    });
    run("NVS open failure is unavailable and never writable",[]{
        fail_open=true;Store store;auto output=sample();const auto before=output;
        assert(store.open(true,output)==LoadStatus::Unavailable&&!store.writable());
        assert(!store.save(sample())&&writes==0&&std::memcmp(&before,&output,sizeof(output))==0);
    });
    run("fresh key returns defaults without writing or committing",[]{
        Store store;auto output=sample();assert(store.open(true,output)==LoadStatus::Fresh&&store.writable());
        const ch_world::State defaults{};assert(std::memcmp(&defaults,&output,sizeof(output))==0);
        assert(writes==0&&commits==0&&queries==1&&reads==0&&database.empty());
    });
    run("fresh defaults serialize to a stable padding-free version-one record",[]{
        Store store;ch_world::State state{};assert(store.open(true,state)==LoadStatus::Fresh&&store.save(state));
        const auto &bytes=database.at(kPath);assert(bytes.size()==184);
        const std::array<uint8_t,12> header{{0x31,0x44,0x4c,0x57,1,0,168,0,0,0,0,0}};
        assert(std::equal(header.begin(),header.end(),bytes.begin()));assert(std::memcmp(bytes.data()+12,&state,sizeof(state))==0);
        const uint32_t expected=crc(bytes.data(),180);for(unsigned i=0;i<4;++i)assert(bytes[180+i]==static_cast<uint8_t>(expected>>(8*i)));
        const auto original=bytes;assert(store.save(state)&&database.at(kPath)==original);
    });
    run("save and reload retains every personality garden and exploration byte",[]{
        const auto bytes=valid_record();assert(bytes.size()==184);Store store;ch_world::State output{};
        assert(store.open(true,output)==LoadStatus::Loaded&&store.writable());const auto expected=sample();
        assert(std::memcmp(&expected,&output,sizeof(output))==0&&reads==1&&writes==1&&commits==1);
    });
    run("pet forest network audio and alarm namespaces survive world writes",[]{
        for(const char *path:{"chameleon/state","ch_forest/forest","ch_alarm/alarm","ch_audio/levels","network/ssid","network/password"})database[path]={17,42,99};
        const auto old=database;valid_record();for(const auto &item:old)assert(database.at(item.first)==item.second);
        assert(database.size()==old.size()+1);
    });
    run("all 1472 single-bit corruptions reject without rewriting the original",[]{
        const auto bytes=valid_record();for(size_t position=0;position<bytes.size();++position)for(unsigned bit=0;bit<8;++bit){auto changed=bytes;changed[position]^=static_cast<uint8_t>(1u<<bit);expect_rejected(changed);}
    });
    run("unknown magic is rejected even with a correct checksum",[]{auto bytes=valid_record();bytes[0]^=1;checksum(bytes);expect_rejected(bytes);});
    run("unsupported version is retained without silent migration",[]{auto bytes=valid_record();bytes[4]=2;checksum(bytes);expect_rejected(bytes);});
    run("incorrect payload size field is retained",[]{auto bytes=valid_record();bytes[6]=0;checksum(bytes);expect_rejected(bytes);});
    run("nonzero header reserved bytes are rejected",[]{auto bytes=valid_record();bytes[8]=1;checksum(bytes);expect_rejected(bytes);});
    run("invalid domain state cannot bypass validation with a correct CRC",[]{
        auto bytes=valid_record();bytes[12+offsetof(ch_world::State,reserved)]=1;checksum(bytes);expect_rejected(bytes);
    });
    run("oversized pet receipts with a correct CRC are retained and rejected",[]{
        const auto original=valid_record();
        for(const auto offset:{offsetof(ch_world::State,meals),offsetof(ch_world::State,strokes)})for(uint32_t value:{1000001u,UINT32_MAX}){
            auto bytes=original;for(unsigned i=0;i<4;++i)bytes[12+offset+i]=static_cast<uint8_t>(value>>(8*i));checksum(bytes);expect_rejected(bytes);
        }
    });
    run("explicit payload tail bytes are validated and deterministic",[]{
        auto bytes=valid_record();bytes[12+offsetof(ch_world::State,reserved_tail)+3]=1;checksum(bytes);expect_rejected(bytes);
    });
    run("empty short and oversized existing blobs are not fresh saves",[]{
        const auto bytes=valid_record();expect_rejected({});auto short_record=bytes;short_record.pop_back();expect_rejected(short_record);
        auto long_record=bytes;long_record.push_back(0);expect_rejected(long_record);
    });
    run("size-query read errors are unavailable and preserve the old blob",[]{
        const auto bytes=valid_record();fail_query=true;expect_rejected(bytes,LoadStatus::Unavailable);
    });
    run("payload read failure does not expose partially loaded state",[]{
        const auto bytes=valid_record();fail_read=true;expect_rejected(bytes,LoadStatus::Unavailable);
    });
    run("changed lengths between query and read are rejected",[]{
        const auto bytes=valid_record();returned_length_delta=-1;expect_rejected(bytes);returned_length_delta=1;expect_rejected(bytes);
    });
    run("invalid outgoing state closes the session before any write",[]{
        Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Fresh);auto bad=sample();bad.reserved=1;
        assert(!store.save(bad)&&!store.writable()&&writes==0&&commits==0&&store.last_save_status()==SaveStatus::Rejected);
        assert(!store.save(sample())&&writes==0&&store.last_save_status()==SaveStatus::Rejected);
    });
    run("set-blob failure disables subsequent writes and avoids commit",[]{
        Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Fresh);fail_set=true;
        assert(!store.save(sample())&&!store.writable()&&writes==1&&commits==0&&store.last_save_status()==SaveStatus::Uncertain);fail_set=false;
        assert(!store.save(sample())&&writes==1&&database.empty()&&store.last_save_status()==SaveStatus::Uncertain);
    });
    run("a pre-write failure reopens the unchanged record without an extra write",[]{
        const auto original=valid_record();Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Loaded);
        output.seeds=8;fail_set=true;assert(!store.save(output)&&store.last_save_status()==SaveStatus::Uncertain);
        const auto attempts=writes;fail_set=false;assert(database.at(kPath)==original);
        auto invalid=output;invalid.reserved=1;assert(!store.save(invalid)&&store.last_save_status()==SaveStatus::Uncertain&&writes==attempts);
        ch_world::State recovered{};assert(store.open(true,recovered)==LoadStatus::Loaded&&recovered.seeds==7);
        assert(store.last_save_status()==SaveStatus::None&&writes==attempts);
    });
    run("REMOVE_FAILED retains a written plant and recovery never spends its seed twice",[]{
        Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Fresh&&store.last_save_status()==SaveStatus::None);
        assert(store.save(output)&&store.last_save_status()==SaveStatus::Saved);
        ch_world::Model world;assert(world.restore(output));assert(world.plant(ch::Scene::Forest,ch_world::Plant::Flower));
        fail_after_set=true;const auto before_commits=commits;
        assert(!store.save(world.state)&&!store.writable()&&store.last_save_status()==SaveStatus::Uncertain&&commits==before_commits);
        const auto attempts=writes;fail_after_set=false;assert(!store.save(output)&&writes==attempts&&store.last_save_status()==SaveStatus::Uncertain);
        assert(store.open(true,output)==LoadStatus::Loaded&&output.seeds==1&&output.plots[0].kind==1&&store.last_save_status()==SaveStatus::None);
        assert(writes==attempts&&world.restore(output));
        assert(!world.plant(ch::Scene::Forest,ch_world::Plant::Flower)&&world.state.seeds==1);
    });
    run("commit failure is uncertain because set-blob already persisted the new value",[]{
        const auto original=valid_record();Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Loaded);
        fail_commit=true;output.seeds=8;assert(!store.save(output)&&!store.writable()&&store.last_save_status()==SaveStatus::Uncertain);const auto attempts=writes;
        assert(database.at(kPath)!=original);fail_commit=false;
        assert(!store.save(output)&&writes==attempts&&store.last_save_status()==SaveStatus::Uncertain);
        ch_world::State recovered{};assert(store.open(true,recovered)==LoadStatus::Loaded&&store.writable());
        assert(recovered.seeds==8&&store.last_save_status()==SaveStatus::None&&writes==attempts);
    });
    run("read failure during recovery preserves caller state and cannot rewrite the record",[]{
        valid_record();Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Loaded);
        output.seeds=8;fail_after_set=true;assert(!store.save(output));fail_after_set=false;
        const auto bytes=database.at(kPath);const auto attempts=writes;auto sentinel=sample();sentinel.seeds=37;const auto before=sentinel;
        fail_read=true;assert(store.open(true,sentinel)==LoadStatus::Unavailable&&!store.writable());
        assert(std::memcmp(&sentinel,&before,sizeof(before))==0&&database.at(kPath)==bytes&&writes==attempts);
        assert(!store.save(before)&&database.at(kPath)==bytes&&writes==attempts);fail_read=false;
        assert(store.open(true,sentinel)==LoadStatus::Loaded&&sentinel.seeds==8&&writes==attempts);
    });
    run("corrupt data after an uncertain write is retained rather than replaced on recovery",[]{
        valid_record();Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Loaded);
        output.seeds=8;fail_after_set=true;assert(!store.save(output));fail_after_set=false;
        database[kPath][20]^=1;const auto broken=database.at(kPath);const auto attempts=writes;const auto before=output;
        assert(store.open(true,output)==LoadStatus::Invalid&&!store.writable()&&std::memcmp(&output,&before,sizeof(output))==0);
        assert(!store.save(sample())&&writes==attempts&&database.at(kPath)==broken);
    });
    run("reopen closes exactly one old handle and can recover after external repair",[]{
        const auto original=valid_record();Store store;ch_world::State output{};assert(store.open(true,output)==LoadStatus::Loaded);
        auto bad=original;bad[20]^=1;database[kPath]=bad;assert(store.open(true,output)==LoadStatus::Invalid&&!store.writable());
        database[kPath]=original;assert(store.open(true,output)==LoadStatus::Loaded&&store.writable());
        assert(store.open(false,output)==LoadStatus::Unavailable&&!store.writable());assert(handles.empty());
    });
    run("closed and never-opened stores reject saves without I/O",[]{
        Store store;assert(!store.save(sample())&&writes==0&&opens==0);ch_world::State output{};
        assert(store.open(true,output)==LoadStatus::Fresh);assert(store.open(false,output)==LoadStatus::Unavailable);
        assert(!store.save(sample())&&writes==0&&handles.empty());
    });
    std::printf("World store checks: %u groups passed; 184-byte independent record.\n",groups);
}
