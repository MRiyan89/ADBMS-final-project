#pragma once
// CRC-64/JONES — the same polynomial Redis uses.
// Implemented from scratch; no external library is used (prohibited).
// Poly: 0xad93d23594c935a9 (reflected form of the Jones polynomial).

#include <cstddef>
#include <cstdint>

namespace crc64 {

// Pre-computed lookup table (256 entries) built at first call.
namespace detail {

static constexpr uint64_t POLY = 0xad93d23594c935a9ULL;

inline uint64_t table_entry(uint8_t byte) {
    uint64_t crc = static_cast<uint64_t>(byte);
    for (int i = 0; i < 8; i++)
        crc = (crc >> 1) ^ ((crc & 1) ? POLY : 0);
    return crc;
}

struct Table {
    uint64_t t[256];
    Table() {
        for (int i = 0; i < 256; i++)
            t[i] = table_entry(static_cast<uint8_t>(i));
    }
};

inline const Table &get_table() {
    static const Table tbl;
    return tbl;
}

} // namespace detail

// Update a running CRC with `len` bytes of `data`.
// Start with crc = 0, finish with crc = final value (no post-inversion needed
// for this particular variant; the checksum is stored as-is).
inline uint64_t update(uint64_t crc, const void *data, size_t len) {
    const uint64_t *tbl = detail::get_table().t;
    const uint8_t  *p   = static_cast<const uint8_t *>(data);
    while (len--)
        crc = tbl[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return crc;
}

inline uint64_t compute(const void *data, size_t len) {
    return update(0ULL, data, len);
}

} // namespace crc64
