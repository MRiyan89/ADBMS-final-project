#pragma once
// rdb.h — snapshot persistence (Phase 3, Section 7).
//
// Binary format:
//   [0..3]   magic  'M','R','D','B'
//   [4..7]   version uint32  = 1
//   [8..15]  key_count uint64
//   per key:
//     type      uint8   (0=string 1=list 2=hash 3=zset)
//     expire_at int64   (ms, 0 = no expiry)
//     key_len   uint32
//     key       bytes
//     body      type-specific (see rdb.cpp)
//   [end]    crc64   uint64  (over all preceding bytes)
//
// No external serialisation library is used (prohibited).

#include "store.h"
#include <string>

// Write the entire store to `path` (atomically via a .tmp rename).
// Returns true on success, false on any I/O or system error.
bool rdb_save(const Store &store, const std::string &path);

// Read `path` and populate `store` (which must be empty / flushed first).
// Returns true on success.
// Returns false and leaves store unchanged if the file is absent,
// corrupt, or has a CRC mismatch.
bool rdb_load(Store &store, const std::string &path);
