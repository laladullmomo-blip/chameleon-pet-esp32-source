#pragma once
#include "chameleon_world.h"
#include <cstddef>
#include <cstdint>

namespace ch_world_store {
enum class LoadStatus : uint8_t { Fresh,Loaded,Unavailable,Invalid };
enum class SaveStatus : uint8_t { None,Saved,Rejected,Uncertain };
constexpr size_t kRecordBytes=sizeof(ch_world::State)+16;
static_assert(kRecordBytes==184,"World v1 record layout");

// Independent ch_world/life storage. Invalid or unreadable data is retained
// and becomes read-only for this session; reopening never erases a record.
class Store {
public:
    Store()=default;
    ~Store();
    Store(const Store&)=delete;
    Store& operator=(const Store&)=delete;
    LoadStatus open(bool storage_ready,ch_world::State &state);
    bool save(const ch_world::State &state);
    // A failed NVS write may already have changed Flash. Uncertain is sticky
    // until open() starts a new session and reads a valid record. After an
    // uncertain device write, let normal NVS boot recovery run before retrying;
    // reopening this handle is not a substitute for Flash recovery.
    SaveStatus last_save_status() const { return save_status_; }
    bool writable() const { return writable_; }
private:
    uint32_t handle_=0;
    bool opened_=false,writable_=false;
    SaveStatus save_status_=SaveStatus::None;
    void close();
};
} // namespace ch_world_store
