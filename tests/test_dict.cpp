// test_dict.cpp — unit tests for the Dict (open-addressing hash table).
#include "../src/dict.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

static bool test_set_get() {
    Dict d;
    assert(d.set(Sds("key"), Sds("value")));
    const Sds *v = d.get(Sds("key"));
    assert(v && strcmp(v->data(), "value") == 0);
    return true;
}

static bool test_update() {
    Dict d;
    d.set(Sds("k"), Sds("v1"));
    bool inserted = d.set(Sds("k"), Sds("v2"));
    assert(!inserted);
    const Sds *v = d.get(Sds("k"));
    assert(v && strcmp(v->data(), "v2") == 0);
    assert(d.size() == 1);
    return true;
}

static bool test_del() {
    Dict d;
    d.set(Sds("a"), Sds("1"));
    d.set(Sds("b"), Sds("2"));
    assert(d.del(Sds("a")));
    assert(!d.get(Sds("a")));
    assert(d.get(Sds("b")));
    assert(d.size() == 1);
    return true;
}

static bool test_del_nonexistent() {
    Dict d;
    assert(!d.del(Sds("nope")));
    return true;
}

static bool test_exists() {
    Dict d;
    d.set(Sds("x"), Sds("y"));
    assert(d.exists(Sds("x")));
    assert(!d.exists(Sds("z")));
    return true;
}

static bool test_rehash() {
    Dict d;
    for (int i = 0; i < 200; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), "key%d", i);
        d.set(Sds(buf), Sds(buf));
    }
    assert(d.size() == 200);
    for (int i = 0; i < 200; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), "key%d", i);
        const Sds *v = d.get(Sds(buf));
        assert(v && strcmp(v->data(), buf) == 0);
    }
    return true;
}

static bool test_tombstone_reuse() {
    Dict d;
    d.set(Sds("a"), Sds("1"));
    d.set(Sds("b"), Sds("2"));
    d.del(Sds("a"));
    // Re-insert key a — should reuse tombstone slot.
    d.set(Sds("a"), Sds("3"));
    assert(d.size() == 2);
    const Sds *v = d.get(Sds("a"));
    assert(v && strcmp(v->data(), "3") == 0);
    return true;
}

static bool test_binary_keys() {
    // Keys with embedded null bytes.
    Dict d;
    char k1[] = "ab\0cd";
    char k2[] = "ab\0ef";
    d.set(k1, 5, "v1", 2);
    d.set(k2, 5, "v2", 2);
    const Sds *v = d.get(k1, 5);
    assert(v && strcmp(v->data(), "v1") == 0);
    v = d.get(k2, 5);
    assert(v && strcmp(v->data(), "v2") == 0);
    return true;
}

static bool test_foreach() {
    Dict d;
    d.set(Sds("x"), Sds("1"));
    d.set(Sds("y"), Sds("2"));
    int count = 0;
    d.foreach([&](const Sds &, const Sds &) { count++; });
    assert(count == 2);
    return true;
}

int main() {
    printf("=== test_dict ===\n");
    TEST(test_set_get());
    TEST(test_update());
    TEST(test_del());
    TEST(test_del_nonexistent());
    TEST(test_exists());
    TEST(test_rehash());
    TEST(test_tombstone_reuse());
    TEST(test_binary_keys());
    TEST(test_foreach());
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
