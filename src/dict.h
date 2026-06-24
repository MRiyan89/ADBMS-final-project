#pragma once

// A simple open-addressing (linear-probing) hash table that maps
// Sds keys to Sds values.  Used both as the Hash object (Section 5.4)
// and, indirectly, as the sorted-set member→score index.
//
// Keys are binary-safe because we use Sds throughout.

#include "sds.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <utility>

// FNV-1a 64-bit hash over arbitrary bytes.
static inline uint64_t fnv1a(const char *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= static_cast<uint8_t>(data[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

// Each slot in the table.
struct DictEntry {
    Sds  key;
    Sds  val;
    bool occupied = false;
    bool tombstone = false;  // deleted slot
};

class Dict {
public:
    static constexpr size_t INIT_CAP = 8;
    static constexpr double LOAD_MAX = 0.70;

    Dict()  { init(INIT_CAP); }
    ~Dict() { delete[] slots_; }

    Dict(const Dict &)            = delete;
    Dict &operator=(const Dict &) = delete;

    Dict(Dict &&other) noexcept
        : slots_(other.slots_), cap_(other.cap_),
          size_(other.size_), n_occupied_(other.n_occupied_)
    {
        other.slots_      = nullptr;
        other.cap_        = 0;
        other.size_        = 0;
        other.n_occupied_  = 0;
    }

    // Set key→val. Returns true if a new key was inserted, false on update.
    bool set(const char *key, size_t klen, const char *val, size_t vlen) {
        maybe_grow();
        size_t idx = find_slot(key, klen);
        if (slots_[idx].occupied) {
            // Update existing.
            slots_[idx].val = Sds(val, vlen);
            return false;
        }
        // New entry.
        if (slots_[idx].tombstone) {
            // Reusing a tombstone — occupied count stays same logically,
            // but tombstone→occupied so n_occupied_ doesn't rise.
            slots_[idx].tombstone = false;
        } else {
            n_occupied_++;
        }
        slots_[idx].key      = Sds(key, klen);
        slots_[idx].val      = Sds(val, vlen);
        slots_[idx].occupied = true;
        size_++;
        return true;
    }

    bool set(const Sds &key, const Sds &val) {
        return set(key.data(), key.len(), val.data(), val.len());
    }

    // Get value for key. Returns nullptr if not found.
    const Sds *get(const char *key, size_t klen) const {
        size_t idx = find_slot_ro(key, klen);
        if (idx == NPOS) return nullptr;
        return &slots_[idx].val;
    }

    const Sds *get(const Sds &key) const {
        return get(key.data(), key.len());
    }

    // Delete key. Returns true if found and deleted.
    bool del(const char *key, size_t klen) {
        size_t idx = find_slot_ro(key, klen);
        if (idx == NPOS) return false;
        slots_[idx].occupied  = false;
        slots_[idx].tombstone = true;
        // Reset value to release memory.
        slots_[idx].key = Sds();
        slots_[idx].val = Sds();
        size_--;
        return true;
    }

    bool del(const Sds &key) {
        return del(key.data(), key.len());
    }

    bool exists(const char *key, size_t klen) const {
        return find_slot_ro(key, klen) != NPOS;
    }

    bool exists(const Sds &key) const {
        return exists(key.data(), key.len());
    }

    size_t size() const { return size_; }
    bool   empty() const { return size_ == 0; }

    // Iterate over all live entries. F: (const Sds&key, const Sds&val)->void
    template<typename F>
    void foreach(F fn) const {
        for (size_t i = 0; i < cap_; i++) {
            if (slots_[i].occupied)
                fn(slots_[i].key, slots_[i].val);
        }
    }

private:
    static constexpr size_t NPOS = static_cast<size_t>(-1);

    DictEntry *slots_      = nullptr;
    size_t     cap_        = 0;
    size_t     size_       = 0;      // live entries
    size_t     n_occupied_ = 0;      // live + tombstones (for load factor)

    void init(size_t cap) {
        slots_ = new DictEntry[cap];
        cap_   = cap;
        size_   = 0;
        n_occupied_ = 0;
    }

    size_t slot_for(const char *key, size_t klen) const {
        return fnv1a(key, klen) & (cap_ - 1);  // cap is always power-of-2
    }

    // Find the slot where key lives or should be inserted (mutable).
    size_t find_slot(const char *key, size_t klen) {
        size_t h   = slot_for(key, klen);
        size_t first_tomb = NPOS;
        for (size_t i = 0; i < cap_; i++) {
            size_t idx = (h + i) & (cap_ - 1);
            DictEntry &e = slots_[idx];
            if (!e.occupied && !e.tombstone) {
                // Empty slot — key not present.
                return (first_tomb != NPOS) ? first_tomb : idx;
            }
            if (e.tombstone) {
                if (first_tomb == NPOS) first_tomb = idx;
                continue;
            }
            if (e.key.len() == klen && memcmp(e.key.data(), key, klen) == 0)
                return idx;  // found existing
        }
        // Table full of tombstones (shouldn't happen with proper load control).
        return (first_tomb != NPOS) ? first_tomb : h;
    }

    // Read-only probe: returns NPOS if not found.
    size_t find_slot_ro(const char *key, size_t klen) const {
        size_t h = slot_for(key, klen);
        for (size_t i = 0; i < cap_; i++) {
            size_t idx = (h + i) & (cap_ - 1);
            const DictEntry &e = slots_[idx];
            if (!e.occupied && !e.tombstone) return NPOS;
            if (e.tombstone) continue;
            if (e.key.len() == klen && memcmp(e.key.data(), key, klen) == 0)
                return idx;
        }
        return NPOS;
    }

    void maybe_grow() {
        if (n_occupied_ + 1 <= static_cast<size_t>(cap_ * LOAD_MAX)) return;
        size_t new_cap = cap_ * 2;
        DictEntry *old = slots_;
        size_t     old_cap = cap_;
        init(new_cap);
        for (size_t i = 0; i < old_cap; i++) {
            if (old[i].occupied) {
                set(old[i].key.data(), old[i].key.len(),
                    old[i].val.data(), old[i].val.len());
            }
        }
        delete[] old;
    }
};
