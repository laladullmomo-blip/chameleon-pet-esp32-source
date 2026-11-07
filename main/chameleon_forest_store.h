// SPDX-License-Identifier: MIT
#pragma once
#include "chameleon_forest.h"
#include <cstddef>
#include <cstdint>

namespace ch_forest_store {
enum class LoadStatus:uint8_t { Fresh,Loaded,Unavailable,Invalid };
enum class SaveStatus:uint8_t { None,Saved,Rejected,Uncertain };
constexpr size_t kRecordBytes=64;
// The existing ch_forest/forest v1 wire record is retained byte for byte.
// An uncertain device write closes this session. Normal boot must recover
// NVS and read the actual record before any action is offered again.
class Store {
public:
 Store()=default;
 ~Store();
 Store(const Store&)=delete;
 Store& operator=(const Store&)=delete;
 LoadStatus open(bool storage_ready,ch_forest::State &state);
 bool save(const ch_forest::State &state);
 bool writable() const{return opened_;}
 SaveStatus last_save_status() const{return status_;}
private:
 void close();
 uint32_t handle_=0;
 bool opened_=false;
 SaveStatus status_=SaveStatus::None;
};
}
