#include <cstdio>
#include <thread>
#include <chrono>

#include "../src/store.h"

static int tests_run    = 0;
static int tests_passed = 0;

#define check(cond, msg) do {                                   \
    tests_run++;                                                \
    if (cond) {                                                 \
        tests_passed++;                                         \
        printf("  PASS  %s\n", msg);                           \
    } else {                                                    \
        printf("  FAIL  %s  (line %d)\n", msg, __LINE__);      \
    }                                                           \
} while(0)

static void test_set_and_get() {
    printf("--- set / get ---\n");
    Store s;
    s.set("hello", Obj("world"));

    Obj *o = s.get("hello");
    check(o != nullptr,         "get existing key is non-null");
    check(o->str == "world",    "Sds value matches");
    check(s.get("nope") == nullptr, "missing key returns null");
}

static void test_sds_value_binary_safe() {
    printf("--- Sds value is binary-safe ---\n");
    Store s;

    const char raw[] = { 'a', '\0', 'b' };
    Obj obj(Sds(raw, 3));
    s.set("bin", std::move(obj));

    Obj *o = s.get("bin");
    check(o != nullptr,       "binary-safe key found");
    check(o->str.len() == 3,  "length is 3 despite embedded null");
    check(o->str[1]    == '\0',"embedded null is present");
    check(o->str[2]    == 'b', "byte after null is 'b'");
}

static void test_overwrite() {
    printf("--- overwrite ---\n");
    Store s;
    s.set("k", Obj("first"));
    s.set("k", Obj("second"));

    Obj *o = s.get("k");
    check(o != nullptr,       "overwritten key still exists");
    check(o->str == "second", "value is the new one");
    check(s.size() == 1,      "size is still 1");
}

static void test_del() {
    printf("--- del ---\n");
    Store s;
    s.set("a", Obj("1"));
    s.set("b", Obj("2"));

    check(s.del("a"),              "del existing returns true");
    check(!s.del("nosuchkey"),     "del missing returns false");
    check(s.get("a") == nullptr,   "deleted key not found");
    check(s.get("b") != nullptr,   "other key still present");
    check(s.size() == 1,           "size is 1 after one del");
}

static void test_expiry() {
    printf("--- lazy expiry ---\n");
    Store s;

    Obj obj("temporary");
    obj.expire_at_ms = Store::now_ms() + 50;
    s.set("temp", std::move(obj));

    check(s.get("temp") != nullptr, "key exists before TTL elapses");

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    check(s.get("temp") == nullptr, "key is gone after TTL elapses");
    check(s.size() == 0,            "size is 0 after lazy expiry");
}

int main() {
    test_set_and_get();
    test_sds_value_binary_safe();
    test_overwrite();
    test_del();
    test_expiry();

    printf("\n%d / %d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
