#include "store.h"

int64_t Store::now_ms() {
    using namespace std::chrono;
    auto t = steady_clock::now().time_since_epoch();
    return duration_cast<milliseconds>(t).count();
}

Obj *Store::get(const std::string &key) {
    auto it = entries.find(key);
    if (it == entries.end())
        return nullptr;
    Obj &obj = it->second;
    if (obj.expire_at_ms != 0 && now_ms() >= obj.expire_at_ms) {
        entries.erase(it);
        return nullptr;
    }
    return &obj;
}

void Store::set(const std::string &key, Obj obj) {
    entries[key] = std::move(obj);
}

bool Store::del(const std::string &key) {
    return entries.erase(key) > 0;
}
