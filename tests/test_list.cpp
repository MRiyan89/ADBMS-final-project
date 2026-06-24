// test_list.cpp — unit tests for the List (doubly-linked list) data type.
#include "../src/list.h"
#include <cassert>
#include <cstring>
#include <cstdio>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

static bool test_push_pop_head() {
    List lst;
    lst.push_head(Sds("a"));
    lst.push_head(Sds("b"));
    lst.push_head(Sds("c"));
    assert(lst.len() == 3);
    Sds v;
    lst.pop_head(v); assert(strcmp(v.data(), "c") == 0);
    lst.pop_head(v); assert(strcmp(v.data(), "b") == 0);
    lst.pop_head(v); assert(strcmp(v.data(), "a") == 0);
    assert(lst.empty());
    return true;
}

static bool test_push_pop_tail() {
    List lst;
    lst.push_tail(Sds("x"));
    lst.push_tail(Sds("y"));
    lst.push_tail(Sds("z"));
    Sds v;
    lst.pop_tail(v); assert(strcmp(v.data(), "z") == 0);
    lst.pop_tail(v); assert(strcmp(v.data(), "y") == 0);
    lst.pop_tail(v); assert(strcmp(v.data(), "x") == 0);
    assert(lst.empty());
    return true;
}

static bool test_lpush_order() {
    // LPUSH a b c → list should be [c, b, a] (Redis semantics)
    List lst;
    lst.push_head(Sds("a"));
    lst.push_head(Sds("b"));
    lst.push_head(Sds("c"));
    assert(strcmp(lst.head()->value.data(), "c") == 0);
    assert(strcmp(lst.tail()->value.data(), "a") == 0);
    return true;
}

static bool test_rpush_order() {
    List lst;
    lst.push_tail(Sds("a"));
    lst.push_tail(Sds("b"));
    lst.push_tail(Sds("c"));
    assert(strcmp(lst.head()->value.data(), "a") == 0);
    assert(strcmp(lst.tail()->value.data(), "c") == 0);
    return true;
}

static bool test_lindex() {
    List lst;
    lst.push_tail(Sds("zero"));
    lst.push_tail(Sds("one"));
    lst.push_tail(Sds("two"));
    assert(strcmp(lst.index(0)->data(),  "zero") == 0);
    assert(strcmp(lst.index(1)->data(),  "one")  == 0);
    assert(strcmp(lst.index(2)->data(),  "two")  == 0);
    assert(strcmp(lst.index(-1)->data(), "two")  == 0);
    assert(strcmp(lst.index(-2)->data(), "one")  == 0);
    assert(strcmp(lst.index(-3)->data(), "zero") == 0);
    assert(lst.index(3)  == nullptr);
    assert(lst.index(-4) == nullptr);
    return true;
}

static bool test_pop_empty() {
    List lst;
    Sds v;
    assert(!lst.pop_head(v));
    assert(!lst.pop_tail(v));
    return true;
}

static bool test_len() {
    List lst;
    assert(lst.len() == 0);
    lst.push_tail(Sds("a"));
    assert(lst.len() == 1);
    lst.push_tail(Sds("b"));
    assert(lst.len() == 2);
    Sds v;
    lst.pop_head(v);
    assert(lst.len() == 1);
    return true;
}

static bool test_single_element() {
    List lst;
    lst.push_head(Sds("only"));
    assert(lst.head() == lst.tail());
    Sds v;
    lst.pop_head(v);
    assert(lst.head() == nullptr);
    assert(lst.tail() == nullptr);
    return true;
}

static bool test_mixed_ops() {
    List lst;
    lst.push_tail(Sds("a"));
    lst.push_head(Sds("b"));
    lst.push_tail(Sds("c"));
    // Expected: b a c
    assert(strcmp(lst.index(0)->data(), "b") == 0);
    assert(strcmp(lst.index(1)->data(), "a") == 0);
    assert(strcmp(lst.index(2)->data(), "c") == 0);
    Sds v;
    lst.pop_head(v); assert(strcmp(v.data(), "b") == 0);
    lst.pop_tail(v); assert(strcmp(v.data(), "c") == 0);
    assert(lst.len() == 1);
    return true;
}

static bool test_large_list() {
    List lst;
    for (int i = 0; i < 10000; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", i);
        lst.push_tail(Sds(buf));
    }
    assert(lst.len() == 10000);
    // Check first and last.
    assert(strcmp(lst.index(0)->data(), "0") == 0);
    char buf[16]; snprintf(buf, sizeof(buf), "%d", 9999);
    assert(strcmp(lst.index(-1)->data(), buf) == 0);
    return true;
}

int main() {
    printf("=== test_list ===\n");
    TEST(test_push_pop_head());
    TEST(test_push_pop_tail());
    TEST(test_lpush_order());
    TEST(test_rpush_order());
    TEST(test_lindex());
    TEST(test_pop_empty());
    TEST(test_len());
    TEST(test_single_element());
    TEST(test_mixed_ops());
    TEST(test_large_list());
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
