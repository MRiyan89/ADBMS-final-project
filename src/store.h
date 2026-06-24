#pragma once

#include "sds.h"
#include "list.h"
#include "dict.h"
#include "zset.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// ── Object type tags ──────────────────────────────────────────────────────────
enum class ObjType : uint8_t {
    String = 0,
    List   = 1,
    Hash   = 2,
    ZSet   = 3,
};

// ── Tagged value (Section 5.1) ────────────────────────────────────────────────
// Uses a union for the heap-allocated pointer so move is straightforward.
struct Obj {
    ObjType  type;
    int64_t  expire_at_ms;   // 0 = no expiration

    Sds   str;               // ObjType::String

    union {
        List *list;          // ObjType::List
        Dict *hash;          // ObjType::Hash
        ZSet *zset;          // ObjType::ZSet
        void *ptr;           // generic for move
    };

    Obj() : type(ObjType::String), expire_at_ms(0), ptr(nullptr) {}

    explicit Obj(Sds s)
        : type(ObjType::String), expire_at_ms(0),
          str(std::move(s)), ptr(nullptr) {}

    explicit Obj(const char *s)
        : type(ObjType::String), expire_at_ms(0),
          str(s), ptr(nullptr) {}

    static Obj make_list() {
        Obj o; o.type = ObjType::List; o.list = new List(); return o;
    }
    static Obj make_hash() {
        Obj o; o.type = ObjType::Hash; o.hash = new Dict(); return o;
    }
    static Obj make_zset() {
        Obj o; o.type = ObjType::ZSet; o.zset = new ZSet(); return o;
    }

    Obj(Obj &&other) noexcept
        : type(other.type), expire_at_ms(other.expire_at_ms),
          str(std::move(other.str)), ptr(other.ptr)
    {
        other.ptr = nullptr;
    }

    Obj &operator=(Obj &&other) noexcept {
        if (this != &other) {
            free_payload();
            type         = other.type;
            expire_at_ms = other.expire_at_ms;
            str          = std::move(other.str);
            ptr          = other.ptr;
            other.ptr    = nullptr;
        }
        return *this;
    }

    Obj(const Obj &)            = delete;
    Obj &operator=(const Obj &) = delete;

    ~Obj() { free_payload(); }

    const char *type_name() const {
        switch (type) {
            case ObjType::String: return "string";
            case ObjType::List:   return "list";
            case ObjType::Hash:   return "hash";
            case ObjType::ZSet:   return "zset";
        }
        return "none";
    }

private:
    void free_payload() {
        switch (type) {
            case ObjType::List: delete list; ptr = nullptr; break;
            case ObjType::Hash: delete hash; ptr = nullptr; break;
            case ObjType::ZSet: delete zset; ptr = nullptr; break;
            default: break;
        }
    }
};

// ── Top-level key-value store ─────────────────────────────────────────────────
class Store {
public:
    Obj *get(const char *key, size_t klen);
    Obj *get(const Sds &key) { return get(key.data(), key.len()); }

    void set(const char *key, size_t klen, Obj obj);
    void set(const Sds &key, Obj obj) { set(key.data(), key.len(), std::move(obj)); }

    bool del(const char *key, size_t klen);
    bool del(const Sds &key) { return del(key.data(), key.len()); }

    size_t size() const { return entries_.size(); }

    static int64_t now_ms();

    template<typename F>
    void foreach_live(F fn) {
        int64_t now = now_ms();
        for (auto &pair : entries_) {
            Obj &o = pair.second;
            if (o.expire_at_ms != 0 && now >= o.expire_at_ms) continue;
            fn(pair.first, o);
        }
    }

    template<typename F>
    void foreach_raw(F fn) const {
        for (auto &pair : entries_) fn(pair.first, pair.second);
    }

    void flush() { entries_.clear(); }

    std::vector<std::string> keys_matching(const char *pattern, size_t plen);

private:
    std::unordered_map<std::string, Obj> entries_;
};
