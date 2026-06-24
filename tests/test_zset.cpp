// test_zset.cpp — unit tests for ZSet (sorted set).
#include "../src/zset.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <string>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

static bool test_zadd_new() {
    ZSet z;
    assert(z.zadd(1.0, "a", 1));   // new → true
    assert(z.zadd(2.0, "b", 1));
    assert(z.zcard() == 2);
    return true;
}

static bool test_zadd_update() {
    ZSet z;
    z.zadd(1.0, "a", 1);
    bool r = z.zadd(5.0, "a", 1);  // update → false
    assert(!r);
    assert(z.zcard() == 1);
    double sc;
    z.zscore("a", 1, sc);
    assert(sc == 5.0);
    return true;
}

static bool test_zadd_same_score_noop() {
    ZSet z;
    z.zadd(3.0, "x", 1);
    assert(!z.zadd(3.0, "x", 1));
    assert(z.zcard() == 1);
    return true;
}

static bool test_zscore_missing() {
    ZSet z;
    double sc;
    assert(!z.zscore("missing", 7, sc));
    return true;
}

static bool test_zrem() {
    ZSet z;
    z.zadd(1.0, "a", 1);
    z.zadd(2.0, "b", 1);
    assert(z.zrem("a", 1));
    assert(!z.zrem("a", 1));  // already gone
    assert(z.zcard() == 1);
    double sc;
    assert(!z.zscore("a", 1, sc));
    return true;
}

static bool test_zrank() {
    ZSet z;
    z.zadd(10.0, "a", 1);
    z.zadd(20.0, "b", 1);
    z.zadd(30.0, "c", 1);
    assert(z.zrank("a", 1) == 0);
    assert(z.zrank("b", 1) == 1);
    assert(z.zrank("c", 1) == 2);
    assert(z.zrank("z", 1) == -1);
    return true;
}

static bool test_zrange() {
    ZSet z;
    z.zadd(1.0, "a", 1);
    z.zadd(2.0, "b", 1);
    z.zadd(3.0, "c", 1);
    std::vector<std::string> res;
    z.zrange(0, -1, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 3);
    assert(res[0] == "a");
    assert(res[2] == "c");
    return true;
}

static bool test_zrangebyscore() {
    ZSet z;
    z.zadd(1.0, "a", 1);
    z.zadd(2.0, "b", 1);
    z.zadd(3.0, "c", 1);
    z.zadd(4.0, "d", 1);
    std::vector<std::string> res;
    z.zrangebyscore(2.0, 3.0, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 2);
    assert(res[0] == "b");
    assert(res[1] == "c");
    return true;
}

static bool test_zrange_negative_indices() {
    ZSet z;
    z.zadd(1.0, "a", 1);
    z.zadd(2.0, "b", 1);
    z.zadd(3.0, "c", 1);
    std::vector<std::string> res;
    z.zrange(-2, -1, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 2);
    assert(res[0] == "b");
    assert(res[1] == "c");
    return true;
}

static bool test_score_update_reorders() {
    ZSet z;
    z.zadd(10.0, "a", 1);
    z.zadd(20.0, "b", 1);
    z.zadd(30.0, "c", 1);
    // Move 'c' to score 5 — it should become rank 0.
    z.zadd(5.0, "c", 1);
    assert(z.zrank("c", 1) == 0);
    assert(z.zrank("a", 1) == 1);
    assert(z.zrank("b", 1) == 2);
    return true;
}

static bool test_leaderboard_example() {
    // Matches the manual's example session.
    ZSet z;
    z.zadd(100.0, "Ali",   3);
    z.zadd(85.0,  "Bilal", 5);
    z.zadd(92.0,  "Hira",  4);
    // Expected ZRANGE 0 -1: Bilal(85), Hira(92), Ali(100)
    std::vector<std::string> members;
    std::vector<double> scores;
    z.zrange(0, -1, [&](double sc, const Sds &m) {
        members.push_back(std::string(m.data(), m.len()));
        scores.push_back(sc);
    });
    assert(members[0] == "Bilal" && scores[0] == 85.0);
    assert(members[1] == "Hira"  && scores[1] == 92.0);
    assert(members[2] == "Ali"   && scores[2] == 100.0);
    return true;
}

int main() {
    printf("=== test_zset ===\n");
    TEST(test_zadd_new());
    TEST(test_zadd_update());
    TEST(test_zadd_same_score_noop());
    TEST(test_zscore_missing());
    TEST(test_zrem());
    TEST(test_zrank());
    TEST(test_zrange());
    TEST(test_zrangebyscore());
    TEST(test_zrange_negative_indices());
    TEST(test_score_update_reorders());
    TEST(test_leaderboard_example());
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
