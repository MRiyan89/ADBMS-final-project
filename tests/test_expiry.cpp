// test_expiry.cpp — TTL / lazy expiry tests (Section 6.2, Section 9).
#include "../src/store.h"
#include "../src/resp.h"
#include "../src/commands.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
#include <vector>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

// Helper: run a command string and return the raw RESP output.
static std::string run_cmd(Store &store, std::initializer_list<const char*> args) {
    std::vector<RespVal> argv;
    for (const char *a : args) {
        RespVal v;
        v.type = RespType::BulkString;
        v.str  = Sds(a);
        argv.push_back(std::move(v));
    }
    Sds out;
    const Command *cmd = cmd_lookup(argv[0].str.data(), argv[0].str.len());
    if (cmd) cmd->fn(store, argv, out);
    return std::string(out.data(), out.len());
}

static bool test_ttl_no_expiry() {
    Store s;
    run_cmd(s, {"SET", "k", "v"});
    std::string r = run_cmd(s, {"TTL", "k"});
    assert(r == ":-1\r\n");
    return true;
}

static bool test_ttl_missing_key() {
    Store s;
    std::string r = run_cmd(s, {"TTL", "nokey"});
    assert(r == ":-2\r\n");
    return true;
}

static bool test_expire_and_ttl() {
    Store s;
    run_cmd(s, {"SET", "k", "v"});
    run_cmd(s, {"EXPIRE", "k", "10"});
    std::string r = run_cmd(s, {"TTL", "k"});
    // TTL should be 10 (ceiling rounding may give 10).
    assert(r == ":10\r\n");
    return true;
}

static bool test_persist() {
    Store s;
    run_cmd(s, {"SET", "k", "v"});
    run_cmd(s, {"EXPIRE", "k", "100"});
    run_cmd(s, {"PERSIST", "k"});
    std::string r = run_cmd(s, {"TTL", "k"});
    assert(r == ":-1\r\n");
    return true;
}

static bool test_lazy_expiry() {
    Store s;
    run_cmd(s, {"SET", "k", "v"});
    // Set expiry 1 ms in the future.
    {
        Obj *obj = s.get("k", 1);
        assert(obj);
        obj->expire_at_ms = Store::now_ms() + 50;
    }
    // Not yet expired — should still be there.
    assert(s.get("k", 1) != nullptr);
    // Wait 60 ms.
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    // Now get() should return nullptr and delete the key.
    assert(s.get("k", 1) == nullptr);
    assert(s.size() == 0);
    return true;
}

static bool test_expire_returns_0_for_missing_key() {
    Store s;
    std::string r = run_cmd(s, {"EXPIRE", "nokey", "10"});
    assert(r == ":0\r\n");
    return true;
}

static bool test_persist_no_expiry() {
    Store s;
    run_cmd(s, {"SET", "k", "v"});
    // PERSIST on key without TTL returns 0.
    std::string r = run_cmd(s, {"PERSIST", "k"});
    assert(r == ":0\r\n");
    return true;
}

static bool test_dbsize_excludes_expired() {
    Store s;
    run_cmd(s, {"SET", "alive", "v"});
    run_cmd(s, {"SET", "dying", "v"});
    {
        Obj *obj = s.get("dying", 5);
        obj->expire_at_ms = Store::now_ms() + 50;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    std::string r = run_cmd(s, {"DBSIZE"});
    assert(r == ":1\r\n");
    return true;
}

static bool test_get_expired_returns_null() {
    Store s;
    run_cmd(s, {"SET", "k", "hello"});
    {
        Obj *obj = s.get("k", 1);
        obj->expire_at_ms = Store::now_ms() + 50;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    std::string r = run_cmd(s, {"GET", "k"});
    assert(r == "$-1\r\n");
    return true;
}

static bool test_type_command() {
    Store s;
    run_cmd(s, {"SET",   "str",  "v"});
    run_cmd(s, {"LPUSH", "lst",  "v"});
    run_cmd(s, {"HSET",  "hsh",  "f", "v"});
    run_cmd(s, {"ZADD",  "zst",  "1.0", "m"});
    assert(run_cmd(s, {"TYPE", "str"}) == "+string\r\n");
    assert(run_cmd(s, {"TYPE", "lst"}) == "+list\r\n");
    assert(run_cmd(s, {"TYPE", "hsh"}) == "+hash\r\n");
    assert(run_cmd(s, {"TYPE", "zst"}) == "+zset\r\n");
    assert(run_cmd(s, {"TYPE", "none"}) == "+none\r\n");
    return true;
}

static bool test_keys_glob() {
    Store s;
    run_cmd(s, {"SET", "hello", "1"});
    run_cmd(s, {"SET", "world", "2"});
    run_cmd(s, {"SET", "help",  "3"});
    // KEYS hel* should match hello and help.
    Sds out;
    {
        std::vector<RespVal> argv;
        for (const char *a : {"KEYS", "hel*"}) {
            RespVal v; v.type = RespType::BulkString; v.str = Sds(a);
            argv.push_back(std::move(v));
        }
        const Command *cmd = cmd_lookup("KEYS", 4);
        cmd->fn(s, argv, out);
    }
    std::string r(out.data(), out.len());
    // Array of 2 elements.
    assert(r.substr(0, 2) == "*2");
    return true;
}

static bool test_flushdb() {
    Store s;
    run_cmd(s, {"SET", "a", "1"});
    run_cmd(s, {"SET", "b", "2"});
    run_cmd(s, {"FLUSHDB"});
    assert(s.size() == 0);
    return true;
}

int main() {
    printf("=== test_expiry ===\n");
    TEST(test_ttl_no_expiry());
    TEST(test_ttl_missing_key());
    TEST(test_expire_and_ttl());
    TEST(test_persist());
    TEST(test_lazy_expiry());
    TEST(test_expire_returns_0_for_missing_key());
    TEST(test_persist_no_expiry());
    TEST(test_dbsize_excludes_expired());
    TEST(test_get_expired_returns_null());
    TEST(test_type_command());
    TEST(test_keys_glob());
    TEST(test_flushdb());
    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
