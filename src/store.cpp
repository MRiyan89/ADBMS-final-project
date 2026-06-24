#include "store.h"
#include <chrono>
#include <cstring>

int64_t Store::now_ms() {
    using namespace std::chrono;
    auto t = steady_clock::now().time_since_epoch();
    return duration_cast<milliseconds>(t).count();
}

Obj *Store::get(const char *key, size_t klen) {
    auto it = entries_.find(std::string(key, klen));
    if (it == entries_.end()) return nullptr;
    Obj &obj = it->second;
    // Lazy expiry (Section 6.2)
    if (obj.expire_at_ms != 0 && now_ms() >= obj.expire_at_ms) {
        entries_.erase(it);
        return nullptr;
    }
    return &obj;
}

void Store::set(const char *key, size_t klen, Obj obj) {
    entries_[std::string(key, klen)] = std::move(obj);
}

bool Store::del(const char *key, size_t klen) {
    return entries_.erase(std::string(key, klen)) > 0;
}

// ── glob pattern matching (Section 6.2) ──────────────────────────────────────
// Supports: * (zero or more chars), ? (exactly one char), literal chars.
static bool glob_match(const char *pat, size_t plen,
                       const char *str, size_t slen) {
    size_t pi = 0, si = 0;
    size_t star_pi = (size_t)-1, star_si = (size_t)-1;

    while (si < slen) {
        if (pi < plen && (pat[pi] == '?' || pat[pi] == str[si])) {
            pi++; si++;
        } else if (pi < plen && pat[pi] == '*') {
            // Record star position; try matching zero chars first.
            star_pi = pi++;
            star_si = si;
        } else if (star_pi != (size_t)-1) {
            // Backtrack: star consumes one more char.
            pi = star_pi + 1;
            si = ++star_si;
        } else {
            return false;
        }
    }
    // Consume trailing stars.
    while (pi < plen && pat[pi] == '*') pi++;
    return pi == plen;
}

std::vector<std::string> Store::keys_matching(const char *pattern, size_t plen) {
    std::vector<std::string> result;
    int64_t now = now_ms();
    for (auto &pair : entries_) {
        const std::string &k = pair.first;
        Obj &o = pair.second;
        if (o.expire_at_ms != 0 && now >= o.expire_at_ms) continue;
        if (glob_match(pattern, plen, k.data(), k.size()))
            result.push_back(k);
    }
    return result;
}
