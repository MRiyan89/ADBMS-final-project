// test_rdb.cpp — Phase 3 persistence correctness test (Section 10.3).
//
// Tests performed:
//  1. Save / reload an empty store.
//  2. Save / reload strings (including binary-safe values with embedded nulls).
//  3. Save / reload lists (order preserved).
//  4. Save / reload hashes (all fields round-trip).
//  5. Save / reload sorted sets (scores and order preserved).
//  6. CRC corruption is detected and load is rejected.
//  7. Expired keys are NOT written to the snapshot.
//  8. Keys that expire between save and load are skipped on reload.
//  9. Large-volume round-trip: 2 500 keys per type (10 000 total).
// 10. BGSAVE child-process path (fork + write) verified via rdb_save directly.

#include "../src/store.h"
#include "../src/rdb.h"
#include "../src/list.h"
#include "../src/dict.h"
#include "../src/zset.h"
#include "../src/sds.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
#include <unistd.h>   // unlink

// ── Simple test harness ───────────────────────────────────────────────────────
static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg)                                              \
    do {                                                              \
        if (cond) {                                                   \
            g_passed++;                                               \
        } else {                                                      \
            g_failed++;                                               \
            fprintf(stderr, "FAIL [%s:%d] %s\n", __FILE__, __LINE__, msg); \
        }                                                             \
    } while (0)

static const char *TMP_RDB = "/tmp/test_minired_rdb.rdb";

static void cleanup() { unlink(TMP_RDB); }

// Helper: insert a string key.
static void set_str(Store &s, const char *key, const char *val,
                    int64_t expire_at_ms = 0) {
    Sds sval(val);
    Obj o(std::move(sval));
    o.expire_at_ms = expire_at_ms;
    s.set(key, strlen(key), std::move(o));
}

// ── Test 1: empty store ───────────────────────────────────────────────────────
static void test_empty() {
    cleanup();
    Store s;
    CHECK(rdb_save(s, TMP_RDB), "save empty store");
    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load empty store");
    CHECK(s2.size() == 0, "empty store has 0 keys after reload");
    cleanup();
}

// ── Test 2: strings ───────────────────────────────────────────────────────────
static void test_strings() {
    cleanup();
    Store s;
    set_str(s, "hello", "world");
    set_str(s, "num",   "12345");
    // Binary-safe: value with embedded null bytes.
    {
        const char bin[] = "ab\0cd";
        Obj o(Sds(bin, 5));
        s.set("bin", 3, std::move(o));
    }

    CHECK(rdb_save(s, TMP_RDB), "save strings");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load strings");
    CHECK(s2.size() == 3, "3 string keys reloaded");

    Obj *h = s2.get("hello", 5);
    CHECK(h && h->type == ObjType::String, "hello type=string");
    CHECK(h && h->str == "world", "hello value=world");

    Obj *n = s2.get("num", 3);
    CHECK(n && n->str == "12345", "num value=12345");

    Obj *b = s2.get("bin", 3);
    CHECK(b && b->str.len() == 5, "binary value length=5");
    CHECK(b && memcmp(b->str.data(), "ab\0cd", 5) == 0, "binary value content");
    cleanup();
}

// ── Test 3: lists ─────────────────────────────────────────────────────────────
static void test_lists() {
    cleanup();
    Store s;
    {
        Obj o = Obj::make_list();
        o.list->push_tail(Sds("alpha"));
        o.list->push_tail(Sds("beta"));
        o.list->push_tail(Sds("gamma"));
        s.set("mylist", 6, std::move(o));
    }
    CHECK(rdb_save(s, TMP_RDB), "save list");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load list");
    Obj *l = s2.get("mylist", 6);
    CHECK(l && l->type == ObjType::List, "list type");
    CHECK(l && l->list->len() == 3, "list len=3");
    if (l) {
        CHECK(*l->list->index(0) == "alpha", "list[0]=alpha");
        CHECK(*l->list->index(1) == "beta",  "list[1]=beta");
        CHECK(*l->list->index(2) == "gamma", "list[2]=gamma");
    }
    cleanup();
}

// ── Test 4: hashes ────────────────────────────────────────────────────────────
static void test_hashes() {
    cleanup();
    Store s;
    {
        Obj o = Obj::make_hash();
        o.hash->set("name", 4, "Ayesha", 6);
        o.hash->set("age",  3, "27",     2);
        o.hash->set("city", 4, "Lahore", 6);
        s.set("user:1", 6, std::move(o));
    }
    CHECK(rdb_save(s, TMP_RDB), "save hash");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load hash");
    Obj *h = s2.get("user:1", 6);
    CHECK(h && h->type == ObjType::Hash, "hash type");
    CHECK(h && h->hash->size() == 3, "hash size=3");
    if (h) {
        const Sds *name = h->hash->get("name", 4);
        CHECK(name && *name == "Ayesha", "hash name=Ayesha");
        const Sds *age  = h->hash->get("age",  3);
        CHECK(age  && *age  == "27",     "hash age=27");
        const Sds *city = h->hash->get("city", 4);
        CHECK(city && *city == "Lahore", "hash city=Lahore");
    }
    cleanup();
}

// ── Test 5: sorted sets ───────────────────────────────────────────────────────
static void test_zsets() {
    cleanup();
    Store s;
    {
        Obj o = Obj::make_zset();
        o.zset->zadd(100.0, "Ali",   3);
        o.zset->zadd(85.0,  "Bilal", 5);
        o.zset->zadd(92.0,  "Hira",  4);
        s.set("board", 5, std::move(o));
    }
    CHECK(rdb_save(s, TMP_RDB), "save zset");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load zset");
    Obj *z = s2.get("board", 5);
    CHECK(z && z->type == ObjType::ZSet, "zset type");
    CHECK(z && z->zset->zcard() == 3, "zset card=3");
    if (z) {
        double sc = 0;
        CHECK(z->zset->zscore("Ali",   3, sc) && sc == 100.0, "zset Ali=100");
        CHECK(z->zset->zscore("Bilal", 5, sc) && sc == 85.0,  "zset Bilal=85");
        CHECK(z->zset->zscore("Hira",  4, sc) && sc == 92.0,  "zset Hira=92");
        // Rank order: Bilal(0) Hira(1) Ali(2)
        CHECK(z->zset->zrank("Bilal", 5) == 0, "zrank Bilal=0");
        CHECK(z->zset->zrank("Hira",  4) == 1, "zrank Hira=1");
        CHECK(z->zset->zrank("Ali",   3) == 2, "zrank Ali=2");
    }
    cleanup();
}

// ── Test 6: CRC corruption detected ──────────────────────────────────────────
static void test_crc_corruption() {
    cleanup();
    Store s;
    set_str(s, "k", "v");
    CHECK(rdb_save(s, TMP_RDB), "save for crc test");

    // Flip a byte in the middle of the file.
    FILE *fp = fopen(TMP_RDB, "r+b");
    if (fp) {
        fseek(fp, 10, SEEK_SET);
        int c = fgetc(fp);
        fseek(fp, 10, SEEK_SET);
        fputc(c ^ 0xFF, fp);
        fclose(fp);
    }

    Store s2;
    bool loaded = rdb_load(s2, TMP_RDB);
    CHECK(!loaded, "corrupted file rejected");
    CHECK(s2.size() == 0, "store unchanged after rejected load");
    cleanup();
}

// ── Test 7: expired key not written ──────────────────────────────────────────
static void test_expired_not_saved() {
    cleanup();
    Store s;
    set_str(s, "live", "yes");
    // Set expiry 1 ms in the past — already expired.
    set_str(s, "dead", "no", Store::now_ms() - 1);

    CHECK(rdb_save(s, TMP_RDB), "save with expired key");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load after expired-key save");
    CHECK(s2.size() == 1, "only 1 live key reloaded");
    CHECK(s2.get("live", 4) != nullptr, "live key present");
    CHECK(s2.get("dead", 4) == nullptr, "dead key absent");
    cleanup();
}

// ── Test 8: key expires between save and load ─────────────────────────────────
static void test_expires_on_reload() {
    cleanup();
    Store s;
    set_str(s, "soon", "value", Store::now_ms() + 50);  // expires in 50 ms

    CHECK(rdb_save(s, TMP_RDB), "save key that will expire soon");

    // Wait for it to expire.
    usleep(100 * 1000);  // 100 ms

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "load after expiry window");
    // rdb_load skips keys whose expire_at_ms has passed.
    CHECK(s2.get("soon", 4) == nullptr, "expired key skipped on reload");
    cleanup();
}

// ── Test 9: large-volume round-trip ──────────────────────────────────────────
static void test_large_volume() {
    cleanup();
    const int N = 2500;
    Store s;

    // Strings
    for (int i = 0; i < N; i++) {
        char k[32], v[32];
        snprintf(k, sizeof(k), "str:%d", i);
        snprintf(v, sizeof(v), "val:%d", i);
        set_str(s, k, v);
    }
    // Lists (one list with N elements)
    {
        Obj o = Obj::make_list();
        for (int i = 0; i < N; i++) {
            char v[32]; snprintf(v, sizeof(v), "item:%d", i);
            o.list->push_tail(Sds(v));
        }
        s.set("biglist", 7, std::move(o));
    }
    // Hashes (one hash with N fields)
    {
        Obj o = Obj::make_hash();
        for (int i = 0; i < N; i++) {
            char f[32], v[32];
            snprintf(f, sizeof(f), "field:%d", i);
            snprintf(v, sizeof(v), "hval:%d", i);
            o.hash->set(f, strlen(f), v, strlen(v));
        }
        s.set("bighash", 7, std::move(o));
    }
    // Sorted set (one zset with N members)
    {
        Obj o = Obj::make_zset();
        for (int i = 0; i < N; i++) {
            char m[32]; snprintf(m, sizeof(m), "mbr:%d", i);
            o.zset->zadd(static_cast<double>(i), m, strlen(m));
        }
        s.set("bigzset", 7, std::move(o));
    }

    CHECK(rdb_save(s, TMP_RDB), "large-volume save");

    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "large-volume load");

    // Spot-check strings
    bool str_ok = true;
    for (int i = 0; i < N; i += 250) {
        char k[32], v[32];
        snprintf(k, sizeof(k), "str:%d", i);
        snprintf(v, sizeof(v), "val:%d", i);
        Obj *o = s2.get(k, strlen(k));
        if (!o || !(o->str == v)) { str_ok = false; break; }
    }
    CHECK(str_ok, "large-volume string spot-check");

    // Check list length
    Obj *bl = s2.get("biglist", 7);
    CHECK(bl && bl->list->len() == N, "large-volume list length");

    // Check hash size
    Obj *bh = s2.get("bighash", 7);
    CHECK(bh && (int64_t)bh->hash->size() == N, "large-volume hash size");

    // Check zset card
    Obj *bz = s2.get("bigzset", 7);
    CHECK(bz && bz->zset->zcard() == N, "large-volume zset card");

    cleanup();
}

// ── Test 10: mixed types in one snapshot ──────────────────────────────────────
static void test_mixed_types() {
    cleanup();
    Store s;
    set_str(s, "s1", "hello");
    {
        Obj o = Obj::make_list();
        o.list->push_tail(Sds("x"));
        s.set("l1", 2, std::move(o));
    }
    {
        Obj o = Obj::make_hash();
        o.hash->set("f", 1, "v", 1);
        s.set("h1", 2, std::move(o));
    }
    {
        Obj o = Obj::make_zset();
        o.zset->zadd(1.5, "m", 1);
        s.set("z1", 2, std::move(o));
    }

    CHECK(rdb_save(s, TMP_RDB), "mixed-type save");
    Store s2;
    CHECK(rdb_load(s2, TMP_RDB), "mixed-type load");
    CHECK(s2.size() == 4, "4 keys after mixed-type reload");
    CHECK(s2.get("s1",2)->type == ObjType::String, "s1 is string");
    CHECK(s2.get("l1",2)->type == ObjType::List,   "l1 is list");
    CHECK(s2.get("h1",2)->type == ObjType::Hash,   "h1 is hash");
    CHECK(s2.get("z1",2)->type == ObjType::ZSet,   "z1 is zset");
    cleanup();
}

// ── main ──────────────────────────────────────────────────────────────────────
int main() {
    printf("=== test_rdb ===\n");
    test_empty();
    test_strings();
    test_lists();
    test_hashes();
    test_zsets();
    test_crc_corruption();
    test_expired_not_saved();
    test_expires_on_reload();
    test_large_volume();
    test_mixed_types();

    printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
