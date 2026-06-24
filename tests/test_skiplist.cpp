// test_skiplist.cpp — unit tests for the SkipList (in isolation).
// Manual §5.5 and §5.6 require the skip list to be tested in isolation.
#include "../src/skiplist.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

static bool test_insert_size() {
    SkipList sl;
    assert(sl.size() == 0);
    sl.insert(1.0, "a", 1);
    sl.insert(2.0, "b", 1);
    sl.insert(3.0, "c", 1);
    assert(sl.size() == 3);
    return true;
}

static bool test_order() {
    SkipList sl;
    sl.insert(30.0, "c", 1);
    sl.insert(10.0, "a", 1);
    sl.insert(20.0, "b", 1);
    std::vector<std::string> order;
    sl.foreach_asc([&](double, const Sds &m) { order.push_back(std::string(m.data(), m.len())); });
    assert(order.size() == 3);
    assert(order[0] == "a");
    assert(order[1] == "b");
    assert(order[2] == "c");
    return true;
}

static bool test_remove() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    sl.insert(2.0, "b", 1);
    sl.insert(3.0, "c", 1);
    assert(sl.remove(2.0, "b", 1));
    assert(sl.size() == 2);
    std::vector<std::string> order;
    sl.foreach_asc([&](double, const Sds &m) { order.push_back(std::string(m.data(), m.len())); });
    assert(order[0] == "a");
    assert(order[1] == "c");
    return true;
}

static bool test_remove_nonexistent() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    assert(!sl.remove(1.0, "x", 1));   // wrong member
    assert(!sl.remove(9.0, "a", 1));   // wrong score
    assert(sl.size() == 1);
    return true;
}

static bool test_rank() {
    SkipList sl;
    sl.insert(10.0, "a", 1);
    sl.insert(20.0, "b", 1);
    sl.insert(30.0, "c", 1);
    assert(sl.rank(10.0, "a", 1) == 0);
    assert(sl.rank(20.0, "b", 1) == 1);
    assert(sl.rank(30.0, "c", 1) == 2);
    assert(sl.rank(99.0, "z", 1) == -1);
    return true;
}

static bool test_at_rank() {
    SkipList sl;
    sl.insert(5.0,  "e", 1);
    sl.insert(3.0,  "c", 1);
    sl.insert(1.0,  "a", 1);
    // Sorted: a(1), c(3), e(5)
    const SkipNode *n = sl.at_rank(0);
    assert(n && n->score == 1.0 && strcmp(n->member.data(), "a") == 0);
    n = sl.at_rank(2);
    assert(n && n->score == 5.0 && strcmp(n->member.data(), "e") == 0);
    assert(sl.at_rank(3) == nullptr);
    assert(sl.at_rank(-1) == nullptr);
    return true;
}

static bool test_range_by_rank() {
    SkipList sl;
    for (int i = 0; i < 5; i++) {
        char buf[4]; snprintf(buf, sizeof(buf), "%c", 'a' + i);
        sl.insert(static_cast<double>(i + 1), buf, 1);
    }
    std::vector<std::string> res;
    sl.range_by_rank(1, 3, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 3);
    assert(res[0] == "b");
    assert(res[1] == "c");
    assert(res[2] == "d");
    return true;
}

static bool test_range_by_rank_negative() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    sl.insert(2.0, "b", 1);
    sl.insert(3.0, "c", 1);
    std::vector<std::string> res;
    // 0 -1 = whole list
    sl.range_by_rank(0, -1, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 3);
    return true;
}

static bool test_range_by_score() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    sl.insert(2.0, "b", 1);
    sl.insert(3.0, "c", 1);
    sl.insert(4.0, "d", 1);
    std::vector<std::string> res;
    sl.range_by_score(2.0, 3.0, [&](double, const Sds &m) { res.push_back(std::string(m.data(), m.len())); });
    assert(res.size() == 2);
    assert(res[0] == "b");
    assert(res[1] == "c");
    return true;
}

static bool test_same_score_tiebreak_by_member() {
    SkipList sl;
    // Same score — order by member lex.
    sl.insert(5.0, "banana", 6);
    sl.insert(5.0, "apple",  5);
    sl.insert(5.0, "cherry", 6);
    std::vector<std::string> order;
    sl.foreach_asc([&](double, const Sds &m) { order.push_back(std::string(m.data(), m.len())); });
    assert(order[0] == "apple");
    assert(order[1] == "banana");
    assert(order[2] == "cherry");
    return true;
}

static bool test_duplicate_insert_no_op() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    bool inserted = sl.insert(1.0, "a", 1);
    assert(!inserted);  // exact duplicate → false
    assert(sl.size() == 1);
    return true;
}

static bool test_large_insert_order() {
    srand(42);
    SkipList sl;
    std::vector<int> vals;
    for (int i = 0; i < 1000; i++) vals.push_back(i);
    // Shuffle insert order.
    for (int i = 999; i > 0; i--) std::swap(vals[i], vals[rand() % (i+1)]);
    for (int v : vals) {
        char buf[8]; snprintf(buf, sizeof(buf), "%d", v);
        sl.insert(static_cast<double>(v), buf, strlen(buf));
    }
    // Verify sorted order.
    int prev = -1;
    bool ok = true;
    sl.foreach_asc([&](double sc, const Sds &) {
        if (static_cast<int>(sc) <= prev) ok = false;
        prev = static_cast<int>(sc);
    });
    assert(ok);
    assert(sl.size() == 1000);
    return true;
}

static bool test_remove_all() {
    SkipList sl;
    sl.insert(1.0, "a", 1);
    sl.insert(2.0, "b", 1);
    sl.remove(1.0, "a", 1);
    sl.remove(2.0, "b", 1);
    assert(sl.size() == 0);
    // Should be safe to iterate empty list.
    int count = 0;
    sl.foreach_asc([&](double, const Sds &) { count++; });
    assert(count == 0);
    return true;
}

int main() {
    printf("=== test_skiplist ===\n");
    TEST(test_insert_size());
    TEST(test_order());
    TEST(test_remove());
    TEST(test_remove_nonexistent());
    TEST(test_rank());
    TEST(test_at_rank());
    TEST(test_range_by_rank());
    TEST(test_range_by_rank_negative());
    TEST(test_range_by_score());
    TEST(test_same_score_tiebreak_by_member());
    TEST(test_duplicate_insert_no_op());
    TEST(test_large_insert_order());
    TEST(test_remove_all());
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
