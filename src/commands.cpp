#include "commands.h"
#include "server.h"   // for SAVE / BGSAVE access to Server::do_save / do_bgsave

#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <climits>
#include <algorithm>

// Pointer set by main() so SAVE/BGSAVE handlers can call server methods.
// Only one Server instance ever exists; this mirrors the g_server pattern
// already used in main.cpp for signal handling.
static Server *g_server_instance = nullptr;
void cmd_set_server(Server *s) { g_server_instance = s; }

// ── Command dispatch table ────────────────────────────────────────────────────
static const Command cmd_table[] = {
    // Connection / server
    { "PING",          1, 2,  cmd_ping   },
    { "ECHO",          2, 2,  cmd_echo   },
    { "QUIT",          1, 1,  cmd_quit   },
    { "SELECT",        2, 2,  cmd_select },
    { "DBSIZE",        1, 1,  cmd_dbsize },
    { "FLUSHDB",       1, 1,  cmd_flushdb},
    // Generic
    { "DEL",           2, -1, cmd_del    },
    { "EXISTS",        2, -1, cmd_exists },
    { "TYPE",          2, 2,  cmd_type   },
    { "EXPIRE",        3, 3,  cmd_expire },
    { "TTL",           2, 2,  cmd_ttl    },
    { "PERSIST",       2, 2,  cmd_persist},
    { "KEYS",          2, 2,  cmd_keys   },
    // String
    { "SET",           3, 3,  cmd_set    },
    { "GET",           2, 2,  cmd_get    },
    { "SETNX",         3, 3,  cmd_setnx  },
    { "APPEND",        3, 3,  cmd_append },
    { "STRLEN",        2, 2,  cmd_strlen },
    { "INCR",          2, 2,  cmd_incr   },
    { "INCRBY",        3, 3,  cmd_incrby },
    { "DECR",          2, 2,  cmd_decr   },
    { "DECRBY",        3, 3,  cmd_decrby },
    // List
    { "LPUSH",         3, -1, cmd_lpush  },
    { "RPUSH",         3, -1, cmd_rpush  },
    { "LPOP",          2, 2,  cmd_lpop   },
    { "RPOP",          2, 2,  cmd_rpop   },
    { "LLEN",          2, 2,  cmd_llen   },
    { "LRANGE",        4, 4,  cmd_lrange },
    { "LINDEX",        3, 3,  cmd_lindex },
    // Hash
    { "HSET",          4, -1, cmd_hset   },
    { "HGET",          3, 3,  cmd_hget   },
    { "HDEL",          3, -1, cmd_hdel   },
    { "HEXISTS",       3, 3,  cmd_hexists},
    { "HLEN",          2, 2,  cmd_hlen   },
    { "HKEYS",         2, 2,  cmd_hkeys  },
    { "HVALS",         2, 2,  cmd_hvals  },
    { "HGETALL",       2, 2,  cmd_hgetall},
    // Sorted set
    { "ZADD",          4, -1, cmd_zadd   },
    { "ZSCORE",        3, 3,  cmd_zscore },
    { "ZRANGE",        4, 5,  cmd_zrange },
    { "ZRANGEBYSCORE", 4, -1, cmd_zrangebyscore },
    { "ZRANK",         3, 3,  cmd_zrank  },
    { "ZCARD",         2, 2,  cmd_zcard  },
    { "ZREM",          3, -1, cmd_zrem   },
    { "CONFIG",        1, -1, cmd_config },
    // Persistence (Phase 3)
    { "SAVE",          1, 1,  cmd_save   },
    { "BGSAVE",        1, 1,  cmd_bgsave },
};

const Command *cmd_lookup(const char *name, size_t len) {
    for (const auto &cmd : cmd_table) {
        size_t clen = strlen(cmd.name);
        if (clen != len) continue;
        bool match = true;
        for (size_t i = 0; i < len; i++) {
            if (toupper(static_cast<unsigned char>(name[i])) != cmd.name[i]) {
                match = false; break;
            }
        }
        if (match) return &cmd;
    }
    return nullptr;
}

// ── Helpers ───────────────────────────────────────────────────────────────────

// Parse int64 from Sds. Returns false on error.
static bool parse_int64(const Sds &s, int64_t &out) {
    if (s.len() == 0) return false;
    char *end;
    errno = 0;
    long long v = strtoll(s.data(), &end, 10);
    if (errno != 0 || end != s.data() + s.len()) return false;
    out = static_cast<int64_t>(v);
    return true;
}

// Parse double from Sds. Returns false on error.
static bool parse_double(const Sds &s, double &out) {
    if (s.len() == 0) return false;
    char *end;
    errno = 0;
    double v = strtod(s.data(), &end);
    if (errno != 0 || end != s.data() + s.len()) return false;
    out = v;
    return true;
}

// Write a double score as a bulk string (no trailing zeros when integer).
static void write_score(Sds &out, double score) {
    char buf[64];
    // Use %.17g to preserve precision, then strip trailing zeros.
    snprintf(buf, sizeof(buf), "%.17g", score);
    resp_write_bulk(out, buf, strlen(buf));
}

// Case-insensitive string compare for option flags.
static bool arg_is(const Sds &s, const char *lit) {
    size_t n = strlen(lit);
    if (s.len() != n) return false;
    for (size_t i = 0; i < n; i++)
        if (toupper(static_cast<unsigned char>(s[i])) != toupper(static_cast<unsigned char>(lit[i])))
            return false;
    return true;
}

#define KEY(argv, i) ((argv)[i].str.data()), ((argv)[i].str.len())

// ── Connection / Server ───────────────────────────────────────────────────────

bool cmd_ping(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store;
    if (argv.size() == 1) resp_write_simple(out, "PONG");
    else                   resp_write_bulk(out, argv[1].str);
    return false;
}

bool cmd_echo(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store;
    resp_write_bulk(out, argv[1].str);
    return false;
}

bool cmd_quit(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store; (void)argv;
    resp_write_simple(out, "OK");
    return true;
}

// SELECT: accept but ignore (single-database server per §6.1).
bool cmd_select(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store;
    int64_t idx;
    if (!parse_int64(argv[1].str, idx) || idx < 0) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    resp_write_simple(out, "OK");
    return false;
}

bool cmd_dbsize(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)argv;
    // Count only live keys.
    int64_t count = 0;
    store.foreach_live([&](const std::string &, Obj &){ count++; });
    resp_write_integer(out, count);
    return false;
}

bool cmd_flushdb(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)argv;
    store.flush();
    resp_write_simple(out, "OK");
    return false;
}

// ── Generic ───────────────────────────────────────────────────────────────────

bool cmd_del(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t deleted = 0;
    for (size_t i = 1; i < argv.size(); i++)
        if (store.del(KEY(argv, i))) deleted++;
    resp_write_integer(out, deleted);
    return false;
}

bool cmd_exists(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t count = 0;
    for (size_t i = 1; i < argv.size(); i++)
        if (store.get(KEY(argv, i))) count++;
    resp_write_integer(out, count);
    return false;
}

bool cmd_type(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_simple(out, "none"); return false; }
    resp_write_simple(out, obj->type_name());
    return false;
}

bool cmd_expire(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    int64_t secs;
    if (!parse_int64(argv[2].str, secs)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    obj->expire_at_ms = Store::now_ms() + secs * 1000;
    resp_write_integer(out, 1);
    return false;
}

bool cmd_ttl(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, -2); return false; }
    if (obj->expire_at_ms == 0) { resp_write_integer(out, -1); return false; }
    int64_t ms = obj->expire_at_ms - Store::now_ms();
    resp_write_integer(out, ms <= 0 ? -2 : (ms + 999) / 1000);
    return false;
}

bool cmd_persist(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj || obj->expire_at_ms == 0) { resp_write_integer(out, 0); return false; }
    obj->expire_at_ms = 0;
    resp_write_integer(out, 1);
    return false;
}

bool cmd_keys(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    const Sds &pat = argv[1].str;
    auto matches = store.keys_matching(pat.data(), pat.len());
    resp_write_array_header(out, static_cast<int64_t>(matches.size()));
    for (auto &k : matches)
        resp_write_bulk(out, k.data(), k.size());
    return false;
}

// ── String ────────────────────────────────────────────────────────────────────

bool cmd_set(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    store.set(KEY(argv, 1), Obj(argv[2].str.copy()));
    resp_write_simple(out, "OK");
    return false;
}

bool cmd_get(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::String) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_bulk(out, obj->str);
    return false;
}

bool cmd_setnx(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    if (store.get(KEY(argv, 1))) { resp_write_integer(out, 0); return false; }
    store.set(KEY(argv, 1), Obj(argv[2].str.copy()));
    resp_write_integer(out, 1);
    return false;
}

bool cmd_append(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (obj && obj->type != ObjType::String) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    if (!obj) {
        store.set(KEY(argv, 1), Obj(argv[2].str.copy()));
        obj = store.get(KEY(argv, 1));
    } else {
        obj->str.append(argv[2].str);
    }
    resp_write_integer(out, static_cast<int64_t>(obj->str.len()));
    return false;
}

bool cmd_strlen(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::String) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_integer(out, static_cast<int64_t>(obj->str.len()));
    return false;
}

// Shared helper for INCR/INCRBY/DECR/DECRBY.
static bool do_incrby(Store &store, const std::vector<RespVal> &argv,
                      Sds &out, int64_t delta) {
    Obj *obj = store.get(KEY(argv, 1));
    int64_t val = 0;
    if (obj) {
        if (obj->type != ObjType::String) {
            resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
            return false;
        }
        if (!parse_int64(obj->str, val)) {
            resp_write_error(out, "ERR value is not an integer or out of range");
            return false;
        }
    }
    // Check overflow.
    if ((delta > 0 && val > INT64_MAX - delta) ||
        (delta < 0 && val < INT64_MIN - delta)) {
        resp_write_error(out, "ERR increment or decrement would overflow");
        return false;
    }
    val += delta;
    char buf[24];
    int  n = snprintf(buf, sizeof(buf), "%lld", (long long)val);
    if (obj) {
        obj->str = Sds(buf, static_cast<size_t>(n));
    } else {
        store.set(KEY(argv, 1), Obj(Sds(buf, static_cast<size_t>(n))));
    }
    resp_write_integer(out, val);
    return false;
}

bool cmd_incr  (Store &s, const std::vector<RespVal> &a, Sds &o) { return do_incrby(s,a,o, 1); }
bool cmd_decr  (Store &s, const std::vector<RespVal> &a, Sds &o) { return do_incrby(s,a,o,-1); }

bool cmd_incrby(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t by;
    if (!parse_int64(argv[2].str, by)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    return do_incrby(store, argv, out, by);
}

bool cmd_decrby(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t by;
    if (!parse_int64(argv[2].str, by)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    return do_incrby(store, argv, out, -by);
}

// ── List ──────────────────────────────────────────────────────────────────────

// Get or create a List object. Returns nullptr on type error.
static List *get_or_create_list(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) {
        store.set(KEY(argv, 1), Obj::make_list());
        obj = store.get(KEY(argv, 1));
    } else if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return nullptr;
    }
    return obj->list;
}

bool cmd_lpush(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    List *lst = get_or_create_list(store, argv, out);
    if (!lst) return false;
    // Redis: LPUSH key v1 v2 v3 → v3 at head, v2, v1 (last arg at head overall
    //        because each push_head in order reverses the argument order).
    // Real Redis: "LPUSH key a b c" → list becomes [c, b, a].
    for (size_t i = 2; i < argv.size(); i++)
        lst->push_head(argv[i].str.copy());
    resp_write_integer(out, lst->len());
    return false;
}

bool cmd_rpush(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    List *lst = get_or_create_list(store, argv, out);
    if (!lst) return false;
    for (size_t i = 2; i < argv.size(); i++)
        lst->push_tail(argv[i].str.copy());
    resp_write_integer(out, lst->len());
    return false;
}

bool cmd_lpop(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    Sds val;
    if (!obj->list->pop_head(val)) { resp_write_null_bulk(out); return false; }
    if (obj->list->empty()) store.del(KEY(argv, 1));
    resp_write_bulk(out, val);
    return false;
}

bool cmd_rpop(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    Sds val;
    if (!obj->list->pop_tail(val)) { resp_write_null_bulk(out); return false; }
    if (obj->list->empty()) store.del(KEY(argv, 1));
    resp_write_bulk(out, val);
    return false;
}

bool cmd_llen(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_integer(out, obj->list->len());
    return false;
}

bool cmd_lrange(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t start, stop;
    if (!parse_int64(argv[2].str, start) || !parse_int64(argv[3].str, stop)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    List *lst = obj->list;
    int64_t n = lst->len();
    if (start < 0) start = n + start;
    if (stop  < 0) stop  = n + stop;
    if (start < 0) start = 0;
    if (stop >= n) stop  = n - 1;
    if (start > stop) { resp_write_array_header(out, 0); return false; }

    int64_t count = stop - start + 1;
    resp_write_array_header(out, count);
    int64_t idx = 0;
    for (ListNode *cur = lst->head(); cur && idx <= stop; cur = cur->next, idx++) {
        if (idx >= start) resp_write_bulk(out, cur->value);
    }
    return false;
}

bool cmd_lindex(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::List) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t idx;
    if (!parse_int64(argv[2].str, idx)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    const Sds *val = obj->list->index(idx);
    if (!val) { resp_write_null_bulk(out); return false; }
    resp_write_bulk(out, *val);
    return false;
}

// ── Hash ──────────────────────────────────────────────────────────────────────

static Dict *get_or_create_hash(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) {
        store.set(KEY(argv, 1), Obj::make_hash());
        obj = store.get(KEY(argv, 1));
    } else if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return nullptr;
    }
    return obj->hash;
}

bool cmd_hset(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    // HSET key field value [field value ...]
    if ((argv.size() - 2) % 2 != 0) {
        resp_write_error(out, "ERR wrong number of arguments for 'hset' command");
        return false;
    }
    Dict *h = get_or_create_hash(store, argv, out);
    if (!h) return false;
    int64_t added = 0;
    for (size_t i = 2; i < argv.size(); i += 2) {
        const Sds &field = argv[i].str;
        const Sds &val   = argv[i+1].str;
        if (h->set(field, val)) added++;
    }
    resp_write_integer(out, added);
    return false;
}

bool cmd_hget(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    const Sds *v = obj->hash->get(argv[2].str);
    if (!v) { resp_write_null_bulk(out); return false; }
    resp_write_bulk(out, *v);
    return false;
}

bool cmd_hdel(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t deleted = 0;
    for (size_t i = 2; i < argv.size(); i++)
        if (obj->hash->del(argv[i].str)) deleted++;
    if (obj->hash->empty()) store.del(KEY(argv, 1));
    resp_write_integer(out, deleted);
    return false;
}

bool cmd_hexists(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_integer(out, obj->hash->exists(argv[2].str) ? 1 : 0);
    return false;
}

bool cmd_hlen(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_integer(out, static_cast<int64_t>(obj->hash->size()));
    return false;
}

bool cmd_hkeys(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_array_header(out, static_cast<int64_t>(obj->hash->size()));
    obj->hash->foreach([&](const Sds &k, const Sds &) { resp_write_bulk(out, k); });
    return false;
}

bool cmd_hvals(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_array_header(out, static_cast<int64_t>(obj->hash->size()));
    obj->hash->foreach([&](const Sds &, const Sds &v) { resp_write_bulk(out, v); });
    return false;
}

bool cmd_hgetall(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::Hash) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_array_header(out, static_cast<int64_t>(obj->hash->size()) * 2);
    obj->hash->foreach([&](const Sds &k, const Sds &v) {
        resp_write_bulk(out, k);
        resp_write_bulk(out, v);
    });
    return false;
}

// ── Sorted Set ────────────────────────────────────────────────────────────────

static ZSet *get_or_create_zset(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) {
        store.set(KEY(argv, 1), Obj::make_zset());
        obj = store.get(KEY(argv, 1));
    } else if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return nullptr;
    }
    return obj->zset;
}

bool cmd_zadd(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    // ZADD key score member [score member ...]
    if ((argv.size() - 2) % 2 != 0) {
        resp_write_error(out, "ERR syntax error");
        return false;
    }
    ZSet *zs = get_or_create_zset(store, argv, out);
    if (!zs) return false;
    int64_t added = 0;
    for (size_t i = 2; i < argv.size(); i += 2) {
        double score;
        if (!parse_double(argv[i].str, score)) {
            resp_write_error(out, "ERR value is not a valid float");
            return false;
        }
        const Sds &member = argv[i+1].str;
        if (zs->zadd(score, member.data(), member.len())) added++;
    }
    resp_write_integer(out, added);
    return false;
}

bool cmd_zscore(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    double score;
    if (!obj->zset->zscore(argv[2].str, score)) {
        resp_write_null_bulk(out); return false;
    }
    write_score(out, score);
    return false;
}

bool cmd_zrange(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    // ZRANGE key start stop [WITHSCORES]
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t start, stop;
    if (!parse_int64(argv[2].str, start) || !parse_int64(argv[3].str, stop)) {
        resp_write_error(out, "ERR value is not an integer or out of range");
        return false;
    }
    bool withscores = (argv.size() >= 5 && arg_is(argv[4].str, "WITHSCORES"));

    // Collect results first so we know count for header.
    std::vector<std::pair<double, Sds>> results;
    obj->zset->zrange(start, stop, [&](double sc, const Sds &mem) {
        results.push_back({sc, mem.copy()});
    });

    int64_t header_count = static_cast<int64_t>(results.size());
    if (withscores) header_count *= 2;
    resp_write_array_header(out, header_count);
    for (auto &[sc, mem] : results) {
        resp_write_bulk(out, mem);
        if (withscores) write_score(out, sc);
    }
    return false;
}

bool cmd_zrangebyscore(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    // ZRANGEBYSCORE key min max [WITHSCORES]
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_array_header(out, 0); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    double min_s, max_s;
    if (!parse_double(argv[2].str, min_s) || !parse_double(argv[3].str, max_s)) {
        resp_write_error(out, "ERR min or max is not a float");
        return false;
    }
    bool withscores = false;
    for (size_t i = 4; i < argv.size(); i++)
        if (arg_is(argv[i].str, "WITHSCORES")) withscores = true;

    std::vector<std::pair<double, Sds>> results;
    obj->zset->zrangebyscore(min_s, max_s, [&](double sc, const Sds &mem) {
        results.push_back({sc, mem.copy()});
    });

    int64_t hc = static_cast<int64_t>(results.size());
    if (withscores) hc *= 2;
    resp_write_array_header(out, hc);
    for (auto &[sc, mem] : results) {
        resp_write_bulk(out, mem);
        if (withscores) write_score(out, sc);
    }
    return false;
}

bool cmd_zrank(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_null_bulk(out); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t r = obj->zset->zrank(argv[2].str);
    if (r < 0) { resp_write_null_bulk(out); return false; }
    resp_write_integer(out, r);
    return false;
}

bool cmd_zcard(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_integer(out, obj->zset->zcard());
    return false;
}

bool cmd_zrem(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(KEY(argv, 1));
    if (!obj) { resp_write_integer(out, 0); return false; }
    if (obj->type != ObjType::ZSet) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    int64_t removed = 0;
    for (size_t i = 2; i < argv.size(); i++)
        if (obj->zset->zrem(argv[i].str)) removed++;
    if (obj->zset->zcard() == 0) store.del(KEY(argv, 1));
    resp_write_integer(out, removed);
    return false;
}
bool cmd_config(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store;
    if (argv.size() < 2) {
        resp_write_error(out, "ERR wrong number of arguments for 'config' command");
        return true;
    }
    std::string sub(argv[1].str.c_str());
    std::transform(sub.begin(), sub.end(), sub.begin(), ::toupper);
    if (sub == "GET") {
        resp_write_array_header(out, 0);
    } else if (sub == "SET" || sub == "RESETSTAT" || sub == "REWRITE") {
        resp_write_simple(out, "OK");
    } else {
        resp_write_error(out, "ERR Unknown subcommand or wrong number of arguments for CONFIG");
    }
    return true;
}
// ── Persistence (Phase 3) ─────────────────────────────────────────────────────

// SAVE — synchronous snapshot; blocks until the child process finishes writing.
bool cmd_save(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store; (void)argv;
    if (!g_server_instance || g_server_instance->rdb_path.empty()) {
        resp_write_error(out, "ERR persistence not configured (no --data path)");
        return false;
    }
    if (g_server_instance->bgsave_pid != -1) {
        resp_write_error(out, "ERR BGSAVE already in progress");
        return false;
    }
    if (g_server_instance->do_save()) {
        resp_write_simple(out, "OK");
    } else {
        resp_write_error(out, "ERR snapshot failed");
    }
    return false;
}

// BGSAVE — asynchronous snapshot; forks a child and replies immediately.
bool cmd_bgsave(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store; (void)argv;
    if (!g_server_instance || g_server_instance->rdb_path.empty()) {
        resp_write_error(out, "ERR persistence not configured (no --data path)");
        return false;
    }
    if (g_server_instance->bgsave_pid != -1) {
        resp_write_simple(out, "Background saving already in progress");
        return false;
    }
    if (g_server_instance->do_bgsave()) {
        resp_write_simple(out, "Background saving started");
    } else {
        resp_write_error(out, "ERR fork failed");
    }
    return false;
}
