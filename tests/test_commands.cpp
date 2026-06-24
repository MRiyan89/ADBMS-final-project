// test_commands.cpp — integration tests for all Phase 2 commands.
// Each test exercises the command handler at the wire level.
#include "../src/commands.h"
#include "../src/resp.h"
#include "../src/store.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <initializer_list>

static int passed = 0, failed = 0;
#define TEST(name) do { \
    bool _ok = (name); \
    if (_ok) { passed++; printf("  PASS  %s\n", #name); } \
    else     { failed++; printf("  FAIL  %s  (line %d)\n", #name, __LINE__); } \
} while(0)

// Helper: build argv and run command. Returns raw RESP bytes.
static std::string R(Store &store, std::initializer_list<const char*> args) {
    std::vector<RespVal> argv;
    for (const char *a : args) {
        RespVal v; v.type = RespType::BulkString; v.str = Sds(a);
        argv.push_back(std::move(v));
    }
    Sds out;
    const Command *cmd = cmd_lookup(argv[0].str.data(), argv[0].str.len());
    assert(cmd && "command not found");
    cmd->fn(store, argv, out);
    return std::string(out.data(), out.len());
}

// ── Connection / Server ───────────────────────────────────────────────────────
static bool test_ping() {
    Store s;
    assert(R(s,{"PING"})        == "+PONG\r\n");
    assert(R(s,{"PING","hello"})== "$5\r\nhello\r\n");
    return true;
}
static bool test_echo() {
    Store s;
    assert(R(s,{"ECHO","world"}) == "$5\r\nworld\r\n");
    return true;
}
static bool test_select() {
    Store s;
    assert(R(s,{"SELECT","0"}) == "+OK\r\n");
    assert(R(s,{"SELECT","1"}) == "+OK\r\n");
    return true;
}
static bool test_dbsize() {
    Store s;
    assert(R(s,{"DBSIZE"}) == ":0\r\n");
    R(s,{"SET","a","1"});
    assert(R(s,{"DBSIZE"}) == ":1\r\n");
    return true;
}
static bool test_flushdb() {
    Store s;
    R(s,{"SET","a","1"});
    R(s,{"FLUSHDB"});
    assert(R(s,{"DBSIZE"}) == ":0\r\n");
    return true;
}

// ── Generic ───────────────────────────────────────────────────────────────────
static bool test_del() {
    Store s;
    R(s,{"SET","a","1"}); R(s,{"SET","b","2"});
    assert(R(s,{"DEL","a","b","c"}) == ":2\r\n");
    assert(R(s,{"EXISTS","a"}) == ":0\r\n");
    return true;
}
static bool test_exists_multi() {
    Store s;
    R(s,{"SET","a","1"}); R(s,{"SET","b","2"});
    // EXISTS counts duplicates.
    assert(R(s,{"EXISTS","a","a","b","c"}) == ":3\r\n");
    return true;
}
static bool test_type() {
    Store s;
    R(s,{"SET","s","v"});
    R(s,{"LPUSH","l","v"});
    R(s,{"HSET","h","f","v"});
    R(s,{"ZADD","z","1","m"});
    assert(R(s,{"TYPE","s"}) == "+string\r\n");
    assert(R(s,{"TYPE","l"}) == "+list\r\n");
    assert(R(s,{"TYPE","h"}) == "+hash\r\n");
    assert(R(s,{"TYPE","z"}) == "+zset\r\n");
    assert(R(s,{"TYPE","nope"}) == "+none\r\n");
    return true;
}

// ── String ────────────────────────────────────────────────────────────────────
static bool test_set_get() {
    Store s;
    assert(R(s,{"SET","k","hello"}) == "+OK\r\n");
    assert(R(s,{"GET","k"})         == "$5\r\nhello\r\n");
    assert(R(s,{"GET","missing"})   == "$-1\r\n");
    return true;
}
static bool test_setnx() {
    Store s;
    assert(R(s,{"SETNX","k","v"}) == ":1\r\n");
    assert(R(s,{"SETNX","k","x"}) == ":0\r\n");
    assert(R(s,{"GET","k"})       == "$1\r\nv\r\n");
    return true;
}
static bool test_append() {
    Store s;
    assert(R(s,{"APPEND","k","Hello"})  == ":5\r\n");
    assert(R(s,{"APPEND","k"," World"}) == ":11\r\n");
    assert(R(s,{"GET","k"})             == "$11\r\nHello World\r\n");
    return true;
}
static bool test_strlen() {
    Store s;
    R(s,{"SET","k","hello"});
    assert(R(s,{"STRLEN","k"})      == ":5\r\n");
    assert(R(s,{"STRLEN","missing"})== ":0\r\n");
    return true;
}
static bool test_incr_decr() {
    Store s;
    assert(R(s,{"INCR","c"})      == ":1\r\n");
    assert(R(s,{"INCR","c"})      == ":2\r\n");
    assert(R(s,{"INCRBY","c","8"})== ":10\r\n");
    assert(R(s,{"DECR","c"})      == ":9\r\n");
    assert(R(s,{"DECRBY","c","4"})== ":5\r\n");
    return true;
}
static bool test_incr_not_integer() {
    Store s;
    R(s,{"SET","k","notanumber"});
    std::string r = R(s,{"INCR","k"});
    assert(r.substr(0,1) == "-");
    return true;
}
static bool test_wrongtype_string() {
    Store s;
    R(s,{"LPUSH","l","v"});
    std::string r = R(s,{"GET","l"});
    assert(r.substr(0,10) == "-WRONGTYPE");
    return true;
}

// ── List ──────────────────────────────────────────────────────────────────────
static bool test_lpush_lrange() {
    Store s;
    // LPUSH a b c → list = [c, b, a]
    assert(R(s,{"LPUSH","mylist","a","b","c"}) == ":3\r\n");
    // LRANGE 0 -1 should yield c b a
    std::string r = R(s,{"LRANGE","mylist","0","-1"});
    assert(r == "*3\r\n$1\r\nc\r\n$1\r\nb\r\n$1\r\na\r\n");
    return true;
}
static bool test_rpush_lrange() {
    Store s;
    R(s,{"RPUSH","l","a","b","c"});
    std::string r = R(s,{"LRANGE","l","0","-1"});
    assert(r == "*3\r\n$1\r\na\r\n$1\r\nb\r\n$1\r\nc\r\n");
    return true;
}
static bool test_lpop_rpop() {
    Store s;
    R(s,{"RPUSH","l","a","b","c"});
    assert(R(s,{"LPOP","l"}) == "$1\r\na\r\n");
    assert(R(s,{"RPOP","l"}) == "$1\r\nc\r\n");
    assert(R(s,{"LLEN","l"}) == ":1\r\n");
    return true;
}
static bool test_lindex() {
    Store s;
    R(s,{"RPUSH","l","x","y","z"});
    assert(R(s,{"LINDEX","l","0"})  == "$1\r\nx\r\n");
    assert(R(s,{"LINDEX","l","-1"}) == "$1\r\nz\r\n");
    assert(R(s,{"LINDEX","l","99"}) == "$-1\r\n");
    return true;
}
static bool test_lrange_bounds() {
    Store s;
    R(s,{"RPUSH","l","a","b","c","d","e"});
    // Clamp stop beyond end.
    std::string r = R(s,{"LRANGE","l","0","999"});
    assert(r.substr(0,2) == "*5");
    // start > stop → empty.
    assert(R(s,{"LRANGE","l","3","1"}) == "*0\r\n");
    return true;
}
static bool test_list_pop_empty() {
    Store s;
    assert(R(s,{"LPOP","nolist"}) == "$-1\r\n");
    assert(R(s,{"RPOP","nolist"}) == "$-1\r\n");
    return true;
}
static bool test_list_auto_delete() {
    Store s;
    R(s,{"RPUSH","l","v"});
    R(s,{"LPOP","l"});
    // Key should no longer exist after last element removed.
    assert(R(s,{"TYPE","l"}) == "+none\r\n");
    return true;
}

// ── Hash ──────────────────────────────────────────────────────────────────────
static bool test_hset_hget() {
    Store s;
    assert(R(s,{"HSET","h","f1","v1","f2","v2"}) == ":2\r\n");
    assert(R(s,{"HGET","h","f1"}) == "$2\r\nv1\r\n");
    assert(R(s,{"HGET","h","missing"}) == "$-1\r\n");
    return true;
}
static bool test_hset_update() {
    Store s;
    R(s,{"HSET","h","f","old"});
    assert(R(s,{"HSET","h","f","new"}) == ":0\r\n");  // 0 new fields
    assert(R(s,{"HGET","h","f"}) == "$3\r\nnew\r\n");
    return true;
}
static bool test_hdel() {
    Store s;
    R(s,{"HSET","h","a","1","b","2","c","3"});
    assert(R(s,{"HDEL","h","a","c","x"}) == ":2\r\n");
    assert(R(s,{"HLEN","h"}) == ":1\r\n");
    return true;
}
static bool test_hexists() {
    Store s;
    R(s,{"HSET","h","f","v"});
    assert(R(s,{"HEXISTS","h","f"}) == ":1\r\n");
    assert(R(s,{"HEXISTS","h","x"}) == ":0\r\n");
    return true;
}
static bool test_hkeys_hvals() {
    Store s;
    R(s,{"HSET","h","name","Alice","age","30"});
    // Just check array size (iteration order unspecified).
    assert(R(s,{"HKEYS","h"}).substr(0,2) == "*2");
    assert(R(s,{"HVALS","h"}).substr(0,2) == "*2");
    return true;
}
static bool test_hgetall() {
    Store s;
    R(s,{"HSET","h","k","v"});
    // HGETALL returns field+value pairs → 2 elements for 1 field.
    assert(R(s,{"HGETALL","h"}).substr(0,2) == "*2");
    return true;
}
static bool test_hash_auto_delete() {
    Store s;
    R(s,{"HSET","h","f","v"});
    R(s,{"HDEL","h","f"});
    assert(R(s,{"TYPE","h"}) == "+none\r\n");
    return true;
}
// Full example from manual §2
static bool test_hash_manual_example() {
    Store s;
    assert(R(s,{"HSET","user:1","name","Ayesha","age","27","city","Lahore"}) == ":3\r\n");
    assert(R(s,{"HGET","user:1","name"}) == "$6\r\nAyesha\r\n");
    return true;
}

// ── Sorted Set ────────────────────────────────────────────────────────────────
static bool test_zadd_zcard() {
    Store s;
    assert(R(s,{"ZADD","z","1","a","2","b","3","c"}) == ":3\r\n");
    assert(R(s,{"ZCARD","z"}) == ":3\r\n");
    return true;
}
static bool test_zadd_update() {
    Store s;
    R(s,{"ZADD","z","1","a"});
    // Updating existing member: should return 0 new additions.
    assert(R(s,{"ZADD","z","5","a"}) == ":0\r\n");
    assert(R(s,{"ZCARD","z"}) == ":1\r\n");
    return true;
}
static bool test_zscore() {
    Store s;
    R(s,{"ZADD","z","42","m"});
    assert(R(s,{"ZSCORE","z","m"})       == "$2\r\n42\r\n");
    assert(R(s,{"ZSCORE","z","missing"}) == "$-1\r\n");
    return true;
}
static bool test_zrange_withscores() {
    Store s;
    R(s,{"ZADD","lb","100","Ali","85","Bilal","92","Hira"});
    std::string r = R(s,{"ZRANGE","lb","0","-1","WITHSCORES"});
    // 3 members * 2 (withscores) = *6
    assert(r.substr(0,2) == "*6");
    return true;
}
static bool test_zrank() {
    Store s;
    R(s,{"ZADD","z","1","a","2","b","3","c"});
    assert(R(s,{"ZRANK","z","a"}) == ":0\r\n");
    assert(R(s,{"ZRANK","z","b"}) == ":1\r\n");
    assert(R(s,{"ZRANK","z","c"}) == ":2\r\n");
    assert(R(s,{"ZRANK","z","x"}) == "$-1\r\n");
    return true;
}
static bool test_zrem() {
    Store s;
    R(s,{"ZADD","z","1","a","2","b"});
    assert(R(s,{"ZREM","z","a","x"}) == ":1\r\n");
    assert(R(s,{"ZCARD","z"}) == ":1\r\n");
    return true;
}
static bool test_zset_manual_example() {
    Store s;
    R(s,{"ZADD","leaderboard","100","Ali","85","Bilal","92","Hira"});
    std::string r = R(s,{"ZRANGE","leaderboard","0","-1","WITHSCORES"});
    // Should begin with *6
    assert(r.substr(0,2) == "*6");
    // Bilal should be first (lowest score).
    assert(r.find("Bilal") < r.find("Hira"));
    assert(r.find("Hira")  < r.find("Ali"));
    return true;
}
static bool test_zset_auto_delete() {
    Store s;
    R(s,{"ZADD","z","1","m"});
    R(s,{"ZREM","z","m"});
    assert(R(s,{"TYPE","z"}) == "+none\r\n");
    return true;
}

// ── WRONGTYPE errors ──────────────────────────────────────────────────────────
static bool test_wrongtype_all_types() {
    Store s;
    R(s,{"SET","str","v"});
    R(s,{"LPUSH","lst","v"});
    R(s,{"HSET","hsh","f","v"});
    R(s,{"ZADD","zst","1","m"});
    // Cross-type operations should all return WRONGTYPE.
    assert(R(s,{"LPUSH","str","x"}).substr(0,10) == "-WRONGTYPE");
    assert(R(s,{"GET","lst"}).substr(0,10)        == "-WRONGTYPE");
    assert(R(s,{"HGET","zst","f"}).substr(0,10)   == "-WRONGTYPE");
    assert(R(s,{"ZADD","hsh","1","m"}).substr(0,10)== "-WRONGTYPE");
    return true;
}

// ── KEYS glob ────────────────────────────────────────────────────────────────
static bool test_keys_star() {
    Store s;
    R(s,{"SET","foo","1"});
    R(s,{"SET","bar","2"});
    std::string r = R(s,{"KEYS","*"});
    assert(r.substr(0,2) == "*2");
    return true;
}
static bool test_keys_question() {
    Store s;
    R(s,{"SET","aa","1"});
    R(s,{"SET","ab","2"});
    R(s,{"SET","abc","3"});
    // "a?" matches aa and ab only.
    std::string r = R(s,{"KEYS","a?"});
    assert(r.substr(0,2) == "*2");
    return true;
}

int main() {
    printf("=== test_commands (phase 2) ===\n");
    // Connection / Server
    TEST(test_ping());
    TEST(test_echo());
    TEST(test_select());
    TEST(test_dbsize());
    TEST(test_flushdb());
    // Generic
    TEST(test_del());
    TEST(test_exists_multi());
    TEST(test_type());
    // String
    TEST(test_set_get());
    TEST(test_setnx());
    TEST(test_append());
    TEST(test_strlen());
    TEST(test_incr_decr());
    TEST(test_incr_not_integer());
    TEST(test_wrongtype_string());
    // List
    TEST(test_lpush_lrange());
    TEST(test_rpush_lrange());
    TEST(test_lpop_rpop());
    TEST(test_lindex());
    TEST(test_lrange_bounds());
    TEST(test_list_pop_empty());
    TEST(test_list_auto_delete());
    // Hash
    TEST(test_hset_hget());
    TEST(test_hset_update());
    TEST(test_hdel());
    TEST(test_hexists());
    TEST(test_hkeys_hvals());
    TEST(test_hgetall());
    TEST(test_hash_auto_delete());
    TEST(test_hash_manual_example());
    // Sorted Set
    TEST(test_zadd_zcard());
    TEST(test_zadd_update());
    TEST(test_zscore());
    TEST(test_zrange_withscores());
    TEST(test_zrank());
    TEST(test_zrem());
    TEST(test_zset_manual_example());
    TEST(test_zset_auto_delete());
    // Cross-type
    TEST(test_wrongtype_all_types());
    // KEYS
    TEST(test_keys_star());
    TEST(test_keys_question());

    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
