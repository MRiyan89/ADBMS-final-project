#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/store.h"
#include "../src/resp.h"
#include "../src/commands.h"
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

static std::vector<RespVal> make_argv(std::initializer_list<const char *> words) {
    std::vector<RespVal> argv;
    for (const char *w : words)
        argv.push_back(RespVal::make_bulk(w));
    return argv;
}

static Sds run(CmdFn fn, Store &store, std::initializer_list<const char *> words) {
    auto argv = make_argv(words);
    Sds  out;
    fn(store, argv, out);
    return out;
}

static bool eq(const Sds &s, const char *expected) {
    size_t elen = strlen(expected);
    if (s.len() != elen) return false;
    return memcmp(s.data(), expected, elen) == 0;
}

static void test_ping() {
    printf("--- PING ---\n");
    Store store;
    check(eq(run(cmd_ping, store, {"PING"}),         "+PONG\r\n"),
          "PING no arg returns +PONG");
    check(eq(run(cmd_ping, store, {"PING", "hello"}), "$5\r\nhello\r\n"),
          "PING message returns bulk string");
}

static void test_echo() {
    printf("--- ECHO ---\n");
    Store store;
    check(eq(run(cmd_echo, store, {"ECHO", "minired"}), "$7\r\nminired\r\n"),
          "ECHO returns bulk string");
}

static void test_quit() {
    printf("--- QUIT ---\n");
    Store store;
    auto  argv = make_argv({"QUIT"});
    Sds   out;
    bool  should_close = cmd_quit(store, argv, out);
    check(eq(out, "+OK\r\n"),   "QUIT replies +OK");
    check(should_close,         "QUIT returns true (close flag)");
}

static void test_set_and_get() {
    printf("--- SET / GET ---\n");
    Store store;

    check(eq(run(cmd_set, store, {"SET", "greeting", "hello"}), "+OK\r\n"),
          "SET returns +OK");
    check(eq(run(cmd_get, store, {"GET", "greeting"}), "$5\r\nhello\r\n"),
          "GET returns the value");
    check(eq(run(cmd_get, store, {"GET", "nosuchkey"}), "$-1\r\n"),
          "GET missing key returns null bulk");

    run(cmd_set, store, {"SET", "greeting", "world"});
    check(eq(run(cmd_get, store, {"GET", "greeting"}), "$5\r\nworld\r\n"),
          "GET after overwrite returns new value");
}

static void test_del() {
    printf("--- DEL ---\n");
    Store store;
    run(cmd_set, store, {"SET", "a", "1"});
    run(cmd_set, store, {"SET", "b", "2"});

    check(eq(run(cmd_del, store, {"DEL", "a", "b", "nosuchkey"}), ":2\r\n"),
          "DEL returns count 2");
    check(eq(run(cmd_get, store, {"GET", "a"}), "$-1\r\n"),
          "GET deleted key returns null bulk");
}

static void test_exists() {
    printf("--- EXISTS ---\n");
    Store store;
    run(cmd_set, store, {"SET", "x", "1"});

    check(eq(run(cmd_exists, store, {"EXISTS", "x"}),          ":1\r\n"),
          "EXISTS present key returns 1");
    check(eq(run(cmd_exists, store, {"EXISTS", "nosuchkey"}),  ":0\r\n"),
          "EXISTS missing key returns 0");
    check(eq(run(cmd_exists, store, {"EXISTS", "x", "x"}),     ":2\r\n"),
          "EXISTS same key twice returns 2");
    check(eq(run(cmd_exists, store, {"EXISTS", "x", "nope"}),  ":1\r\n"),
          "EXISTS mixed returns correct count");
}

static void test_dbsize() {
    printf("--- DBSIZE ---\n");
    Store store;
    check(eq(run(cmd_dbsize, store, {"DBSIZE"}), ":0\r\n"),
          "DBSIZE empty store is 0");

    run(cmd_set, store, {"SET", "a", "1"});
    run(cmd_set, store, {"SET", "b", "2"});
    run(cmd_set, store, {"SET", "c", "3"});
    check(eq(run(cmd_dbsize, store, {"DBSIZE"}), ":3\r\n"),
          "DBSIZE after 3 SETs is 3");

    run(cmd_del, store, {"DEL", "a"});
    check(eq(run(cmd_dbsize, store, {"DBSIZE"}), ":2\r\n"),
          "DBSIZE after DEL is 2");
}

static void test_cmd_lookup() {
    printf("--- cmd_lookup (case insensitive) ---\n");
    check(cmd_lookup("PING", 4) != nullptr, "PING found");
    check(cmd_lookup("ping", 4) != nullptr, "ping found");
    check(cmd_lookup("Ping", 4) != nullptr, "Ping found");
    check(cmd_lookup("set",  3) != nullptr, "set found");
    check(cmd_lookup("NOPE", 4) == nullptr, "unknown not found");
}

int main() {
    test_ping();
    test_echo();
    test_quit();
    test_set_and_get();
    test_del();
    test_exists();
    test_dbsize();
    test_cmd_lookup();

    printf("\n%d / %d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
