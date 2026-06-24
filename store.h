#pragma once

#include "sds.h"

#include <unordered_map>
#include <string>
#include <chrono>
#include <cstdint>

enum class ObjType {
    String = 0,
    List = 1,
    Hash = 2,
    ZSet = 3,
};

struct Obj {
    ObjType type;
    Sds str;
    int64_t expire_at_ms;
    Obj() : type(ObjType::String), str(), expire_at_ms(0) {}
    explicit Obj(const char *s) : type(ObjType::String), str(s), expire_at_ms(0) {}
    explicit Obj(Sds s) : type(ObjType::String), str(std::move(s)), expire_at_ms(0) {}
    Obj(Obj &&) = default;
    Obj &operator=(Obj &&) = default;
    Obj(const Obj &) = delete;
    Obj &operator=(const Obj &) = delete;
};

class Store {
public:
    Obj *get(const std::string &key);
    void set(const std::string &key, Obj obj);
    bool del(const std::string &key);
    size_t size() const { return entries.size(); }
    template<typename F>
    void foreach(F callback) const {
        for (auto &pair : entries)
            callback(pair.first, pair.second);
    }
    static int64_t now_ms();
private:
    std::unordered_map<std::string, Obj> entries;
};
