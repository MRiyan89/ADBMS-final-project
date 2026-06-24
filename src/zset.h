#pragma once

// Sorted Set (ZSet): Section 5.5
// Combines a skip list (ordered by (score, member)) with an
// unordered_map<string,double> (member→score) for O(1) score lookup.

#include "skiplist.h"
#include "sds.h"

#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <string>

class ZSet {
public:
    ZSet()  = default;
    ~ZSet() = default;

    ZSet(const ZSet &)            = delete;
    ZSet &operator=(const ZSet &) = delete;

    // Insert or update (score, member).
    // Returns true  → new member was added.
    // Returns false → existing member's score was updated (or no change).
    bool zadd(double score, const char *member, size_t mlen) {
        std::string key(member, mlen);
        auto it = scores_.find(key);
        if (it != scores_.end()) {
            if (it->second == score) return false;
            sl_.remove(it->second, member, mlen);
            it->second = score;
            sl_.insert(score, member, mlen);
            return false;
        }
        scores_[key] = score;
        sl_.insert(score, member, mlen);
        return true;
    }

    // Score lookup. Returns false if member not found.
    bool zscore(const char *member, size_t mlen, double &out) const {
        auto it = scores_.find(std::string(member, mlen));
        if (it == scores_.end()) return false;
        out = it->second;
        return true;
    }

    bool zscore(const Sds &member, double &out) const {
        return zscore(member.data(), member.len(), out);
    }

    // Remove member. Returns true if found and removed.
    bool zrem(const char *member, size_t mlen) {
        auto it = scores_.find(std::string(member, mlen));
        if (it == scores_.end()) return false;
        sl_.remove(it->second, member, mlen);
        scores_.erase(it);
        return true;
    }

    bool zrem(const Sds &member) {
        return zrem(member.data(), member.len());
    }

    // 0-based rank of member (score-ascending). Returns -1 if not found.
    int64_t zrank(const char *member, size_t mlen) const {
        auto it = scores_.find(std::string(member, mlen));
        if (it == scores_.end()) return -1;
        return sl_.rank(it->second, member, mlen);
    }

    int64_t zrank(const Sds &member) const {
        return zrank(member.data(), member.len());
    }

    int64_t zcard() const { return sl_.size(); }

    // Range by rank [start, stop] (0-based, negative indices wrap from tail).
    template<typename F>
    void zrange(int64_t start, int64_t stop, F fn) const {
        sl_.range_by_rank(start, stop, fn);
    }

    // Range by score [min_s, max_s] inclusive.
    template<typename F>
    void zrangebyscore(double min_s, double max_s, F fn) const {
        sl_.range_by_score(min_s, max_s, fn);
    }

    // Iterate all in score-ascending order.
    template<typename F>
    void foreach_asc(F fn) const {
        sl_.foreach_asc(fn);
    }

private:
    SkipList sl_;
    std::unordered_map<std::string, double> scores_;
};
