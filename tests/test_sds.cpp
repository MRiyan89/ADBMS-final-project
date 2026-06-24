#include <cstdio>
#include <cstring>
#include <utility>

#include "../src/sds.h"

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

static void test_header_pointer_trick() {
    printf("--- header pointer trick ---\n");

    Sds s("hello");

    const char *ptr = s.data();
    const SdsHeader *h = reinterpret_cast<const SdsHeader *>(ptr - sizeof(SdsHeader));

    check(h->len == 5,        "header->len is 5");
    check(h->cap >= 5,        "header->cap >= 5");
    check(s.len() == 5,       "s.len() is 5");
    check(s.cap() >= 5,       "s.cap() >= 5");
    check(s[5]    == '\0',    "null terminator at data()[len]");
}

static void test_empty_string() {
    printf("--- empty string ---\n");

    Sds s;
    check(s.len() == 0,       "default-constructed len is 0");
    check(s.empty(),          "empty() is true");
    check(s.data()[0] == '\0',"null terminated");
}

static void test_binary_safety() {
    printf("--- binary safety (embedded nulls) ---\n");
    const char raw[] = { 'a', 'b', '\0', 'c', 'd' };
    Sds s(raw, 5);
    check(s.len()   == 5,    "len is 5 despite embedded null");
    check(s[2]      == '\0', "byte 2 is the embedded null");
    check(s[3]      == 'c',  "byte 3 is 'c'");
    check(s.data()[5] == '\0', "terminator still present after embedded null");
}

static void test_copy() {
    printf("--- copy() ---\n");
    Sds original("world");
    Sds copy = original.copy();
    check(copy.len() == 5,                        "copy has same length");
    check(memcmp(copy.data(), "world", 5) == 0,   "copy has same content");
    check(copy.data() != original.data(),         "copy is a distinct allocation");
}

static void test_append_and_grow() {
    printf("--- append and grow ---\n");
    Sds s;
    s.append("hello", 5);
    check(s.len() == 5,                     "len is 5 after first append");
    s.append(", world", 7);
    check(s.len() == 12,                    "len is 12 after second append");
    check(memcmp(s.data(), "hello, world", 12) == 0, "content correct");
    Sds big;
    for (int i = 0; i < 200; i++)
        big.append('x');
    check(big.len() == 200, "200 single-char appends produce len 200");
    check(big.cap() >= 200, "capacity grew to fit");
}

static void test_compare() {
    printf("--- compare ---\n");

    Sds a("apple");
    Sds b("banana");
    Sds c("apple");

    check(a == c,            "apple == apple");
    check(!(a == b),         "apple != banana");
    check(a == "apple",      "Sds == C string");
    check(a.compare("apple", 5) == 0, "compare equal");
    check(a.compare("appl",  4) > 0,  "longer Sds > shorter raw");
    check(a.compare("applf", 5) < 0,  "apple < applf");
}

static void test_move_semantics() {
    printf("--- move semantics ---\n");

    Sds a("transfer me");
    const char *original_ptr = a.data();

    Sds b = std::move(a);

    check(b.len() == 11,          "moved-to has correct length");
    check(b.data() == original_ptr, "no allocation: same pointer");
    check(a.data() == nullptr,    "moved-from is null");
}

static void test_clear() {
    printf("--- clear ---\n");

    Sds s("some content");
    size_t old_cap = s.cap();
    s.clear();

    check(s.len() == 0,       "len is 0 after clear");
    check(s.empty(),          "empty() is true after clear");
    check(s.cap() == old_cap, "capacity unchanged (no realloc)");
    check(s.data()[0] == '\0',"still null-terminated after clear");
}

static void test_consume() {
    printf("--- consume (used by event loop) ---\n");

    Sds s("hello world");
    s.consume(6);

    check(s.len() == 5,                   "len is 5 after consume(6)");
    check(memcmp(s.data(), "world", 5) == 0, "remaining content is 'world'");
    check(s.data()[5] == '\0',            "still null-terminated");
}

static void test_c_str_compatibility() {
    printf("--- c_str compatibility ---\n");

    Sds s("compatible");
    check(strlen(s.c_str()) == 10, "strlen(c_str()) gives correct length");
    check(strcmp(s.c_str(), "compatible") == 0, "strcmp works on c_str()");
}

int main() {
    test_header_pointer_trick();
    test_empty_string();
    test_binary_safety();
    test_copy();
    test_append_and_grow();
    test_compare();
    test_move_semantics();
    test_clear();
    test_consume();
    test_c_str_compatibility();

    printf("\n%d / %d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
