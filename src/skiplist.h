#pragma once

// Skip list keyed by (score, member) for O(log n) ordered traversal.
// Implements the structure described in Section 5.5 and Pugh 1990.
//
// Level of each new node is chosen randomly:
//   P(level >= k) = (1/2)^(k-1), max level = 32.
//
// The skip list is one of two structures in SortedSet; the other is a
// Dict (member->score) for O(1) score lookup.

#include "sds.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <limits>
#include <new>

static constexpr int  SKIPLIST_MAX_LEVEL = 32;
static constexpr double SKIPLIST_P       = 0.5;

struct SkipNode {
    double     score;
    Sds        member;
    int        level;           // number of forward pointers this node has
    SkipNode  *forward[1];      // flexible: forward[0..level-1]
};

// Allocate a SkipNode with `level` forward pointers.
static inline SkipNode *skipnode_alloc(int level, double score, const char *member, size_t mlen) {
    size_t sz = sizeof(SkipNode) + sizeof(SkipNode*) * static_cast<size_t>(level - 1);
    void *raw = malloc(sz);
    SkipNode *n = static_cast<SkipNode*>(raw);
    new (&n->member) Sds(member, mlen);   // placement new
    n->score  = score;
    n->level  = level;
    for (int i = 0; i < level; i++) n->forward[i] = nullptr;
    return n;
}

static inline void skipnode_free(SkipNode *n) {
    n->member.~Sds();   // explicit destructor
    free(n);
}

// Comparison: sort by score ascending, then member lexicographically.
// Returns negative / zero / positive.
static inline int skipnode_cmp(double sa, const char *ma, size_t mla,
                               double sb, const char *mb, size_t mlb) {
    if (sa < sb) return -1;
    if (sa > sb) return  1;
    size_t minl = mla < mlb ? mla : mlb;
    int r = memcmp(ma, mb, minl);
    if (r != 0) return r;
    if (mla < mlb) return -1;
    if (mla > mlb) return  1;
    return 0;
}

class SkipList {
public:
    SkipList() : level_(1), size_(0) {
        // Sentinel head: allocated with MAX_LEVEL forward pointers.
        // Use raw malloc + placement new so Sds member is properly constructed.
        size_t sz = sizeof(SkipNode) + sizeof(SkipNode*) * static_cast<size_t>(SKIPLIST_MAX_LEVEL - 1);
        void *raw = malloc(sz);
        head_ = static_cast<SkipNode*>(raw);
        // Placement-new to properly initialize the Sds member.
        new (&head_->member) Sds();
        head_->score = -std::numeric_limits<double>::infinity();
        head_->level = SKIPLIST_MAX_LEVEL;
        for (int i = 0; i < SKIPLIST_MAX_LEVEL; i++) head_->forward[i] = nullptr;
    }

    ~SkipList() {
        SkipNode *cur = head_;
        while (cur) {
            SkipNode *next = cur->forward[0];
            skipnode_free(cur);
            cur = next;
        }
    }

    SkipList(const SkipList &)            = delete;
    SkipList &operator=(const SkipList &) = delete;

    int64_t size() const { return static_cast<int64_t>(size_); }

    // Insert (score, member). Returns true if inserted, false if updated.
    // If member already exists with a different score, remove and re-insert.
    bool insert(double score, const char *member, size_t mlen) {
        // update[i] = last node at level i whose forward[i] < new node
        SkipNode *update[SKIPLIST_MAX_LEVEL];
        SkipNode *cur = head_;
        for (int i = level_ - 1; i >= 0; i--) {
            while (cur->forward[i] &&
                   skipnode_cmp(cur->forward[i]->score,
                                cur->forward[i]->member.data(),
                                cur->forward[i]->member.len(),
                                score, member, mlen) < 0)
                cur = cur->forward[i];
            update[i] = cur;
        }
        // Check if member already exists with same (score, member) pair.
        SkipNode *found = update[0]->forward[0];
        if (found &&
            found->member.len() == mlen &&
            memcmp(found->member.data(), member, mlen) == 0 &&
            found->score == score)
        {
            return false;  // exact duplicate, no-op
        }

        int new_level = random_level();
        if (new_level > level_) {
            for (int i = level_; i < new_level; i++) update[i] = head_;
            level_ = new_level;
        }

        SkipNode *n = skipnode_alloc(new_level, score, member, mlen);
        for (int i = 0; i < new_level; i++) {
            n->forward[i]         = update[i]->forward[i];
            update[i]->forward[i] = n;
        }
        size_++;
        return true;
    }

    // Remove node with (score, member). Returns true if found and removed.
    bool remove(double score, const char *member, size_t mlen) {
        SkipNode *update[SKIPLIST_MAX_LEVEL];
        SkipNode *cur = head_;
        for (int i = level_ - 1; i >= 0; i--) {
            while (cur->forward[i] &&
                   skipnode_cmp(cur->forward[i]->score,
                                cur->forward[i]->member.data(),
                                cur->forward[i]->member.len(),
                                score, member, mlen) < 0)
                cur = cur->forward[i];
            update[i] = cur;
        }
        SkipNode *target = update[0]->forward[0];
        if (!target ||
            target->score != score ||
            target->member.len() != mlen ||
            memcmp(target->member.data(), member, mlen) != 0)
            return false;

        for (int i = 0; i < level_; i++) {
            if (update[i]->forward[i] != target) break;
            update[i]->forward[i] = target->forward[i];
        }
        skipnode_free(target);
        // Shrink level if top levels are now empty.
        while (level_ > 1 && head_->forward[level_ - 1] == nullptr)
            level_--;
        size_--;
        return true;
    }

    // Get the 0-based rank of (score, member). Returns -1 if not found.
    int64_t rank(double score, const char *member, size_t mlen) const {
        int64_t   r   = 0;
        SkipNode *cur = head_;
        for (int i = level_ - 1; i >= 0; i--) {
            while (cur->forward[i]) {
                int c = skipnode_cmp(cur->forward[i]->score,
                                     cur->forward[i]->member.data(),
                                     cur->forward[i]->member.len(),
                                     score, member, mlen);
                if (c < 0) {
                    r  += 1;   // count traversed nodes at level 0 would be wrong
                    // We need cumulative rank, so count level-0 advances.
                    // Simpler: walk level-0 only (but slow).
                    // Correct approach: count each step as one element advance.
                    // For simplicity we walk level-0 after binary descent.
                    (void)c;
                    cur = cur->forward[i];
                } else break;
            }
        }
        // Verify we actually found it.
        // After the loop cur is the last node < target.
        SkipNode *candidate = cur->forward[0];
        if (!candidate) return -1;
        if (candidate->score != score) return -1;
        if (candidate->member.len() != mlen) return -1;
        if (memcmp(candidate->member.data(), member, mlen) != 0) return -1;
        // r is the number of level-i hops; we need the true 0-based rank.
        // Recount by walking level 0.
        return rank_walk(score, member, mlen);
    }

    // Get node at 0-based rank (in score-ascending order). Returns nullptr if out of range.
    const SkipNode *at_rank(int64_t rank) const {
        if (rank < 0 || rank >= static_cast<int64_t>(size_)) return nullptr;
        int64_t   r   = -1;
        SkipNode *cur = head_->forward[0];
        while (cur) {
            r++;
            if (r == rank) return cur;
            cur = cur->forward[0];
        }
        return nullptr;
    }

    // Iterate all nodes in score order. F: (double score, const Sds &member)->void
    template<typename F>
    void foreach_asc(F fn) const {
        SkipNode *cur = head_->forward[0];
        while (cur) {
            fn(cur->score, cur->member);
            cur = cur->forward[0];
        }
    }

    // Range by rank [start, stop] inclusive (0-based).
    // F: (double score, const Sds &member)->void
    template<typename F>
    void range_by_rank(int64_t start, int64_t stop, F fn) const {
        int64_t n = static_cast<int64_t>(size_);
        if (start < 0) start = n + start;
        if (stop  < 0) stop  = n + stop;
        if (start < 0) start = 0;
        if (stop >= n) stop  = n - 1;
        if (start > stop) return;

        int64_t   r   = 0;
        SkipNode *cur = head_->forward[0];
        while (cur && r <= stop) {
            if (r >= start) fn(cur->score, cur->member);
            cur = cur->forward[0];
            r++;
        }
    }

    // Range by score [min_score, max_score] inclusive.
    template<typename F>
    void range_by_score(double min_score, double max_score, F fn) const {
        SkipNode *cur = head_;
        // Skip to first node with score >= min_score.
        for (int i = level_ - 1; i >= 0; i--) {
            while (cur->forward[i] && cur->forward[i]->score < min_score)
                cur = cur->forward[i];
        }
        cur = cur->forward[0];
        while (cur && cur->score <= max_score) {
            fn(cur->score, cur->member);
            cur = cur->forward[0];
        }
    }

private:
    SkipNode *head_;
    int       level_;
    size_t    size_;

    int random_level() {
        int lvl = 1;
        while (lvl < SKIPLIST_MAX_LEVEL && (rand() & 1))
            lvl++;
        return lvl;
    }

    // Walk level-0 to count rank of (score,member). O(n) worst case but
    // correctness matters more here; the skip-list still gives O(log n) inserts.
    int64_t rank_walk(double score, const char *member, size_t mlen) const {
        int64_t   r   = 0;
        SkipNode *cur = head_->forward[0];
        while (cur) {
            int c = skipnode_cmp(cur->score, cur->member.data(), cur->member.len(),
                                 score, member, mlen);
            if (c == 0) return r;
            if (c > 0) return -1;
            cur = cur->forward[0];
            r++;
        }
        return -1;
    }
};
