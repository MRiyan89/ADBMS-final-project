#pragma once

#include "resp.h"
#include "store.h"

#include <vector>
#include <functional>

using CmdFn = std::function<bool(Store &store, const std::vector<RespVal> &argv, Sds &out)>;

struct Command {
    const char *name;
    int         min_args;
    int         max_args;   // -1 = unlimited
    CmdFn       fn;
};

const Command *cmd_lookup(const char *name, size_t len);

// ── Connection / Server ───────────────────────────────────────────────────────
bool cmd_ping   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_echo   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_quit   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_select (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_dbsize (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_flushdb(Store &, const std::vector<RespVal> &, Sds &);

// ── Generic key operations ────────────────────────────────────────────────────
bool cmd_del    (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_exists (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_type   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_expire (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_ttl    (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_persist(Store &, const std::vector<RespVal> &, Sds &);
bool cmd_keys   (Store &, const std::vector<RespVal> &, Sds &);

// ── String operations ─────────────────────────────────────────────────────────
bool cmd_set    (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_get    (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_setnx  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_append (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_strlen (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_incr   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_incrby (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_decr   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_decrby (Store &, const std::vector<RespVal> &, Sds &);

// ── List operations ───────────────────────────────────────────────────────────
bool cmd_lpush  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_rpush  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_lpop   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_rpop   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_llen   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_lrange (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_lindex (Store &, const std::vector<RespVal> &, Sds &);

// ── Hash operations ───────────────────────────────────────────────────────────
bool cmd_hset   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hget   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hdel   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hexists(Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hlen   (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hkeys  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hvals  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_hgetall(Store &, const std::vector<RespVal> &, Sds &);

// ── Sorted set operations ─────────────────────────────────────────────────────
bool cmd_zadd         (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zscore       (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zrange       (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zrangebyscore(Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zrank        (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zcard        (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_zrem         (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_config(Store &, const std::vector<RespVal> &, Sds &);

// ── Persistence (Phase 3) ─────────────────────────────────────────────────────
bool cmd_save  (Store &, const std::vector<RespVal> &, Sds &);
bool cmd_bgsave(Store &, const std::vector<RespVal> &, Sds &);

// Called by main() to wire the server instance into the command handlers.
class Server;
void cmd_set_server(Server *s);