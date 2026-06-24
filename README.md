# MiniRed (ADBMS Final Project) — Phase 2: Full Command Set, All Data Types, Expiration

## Build

```bash
make          # builds ./minired
make run_tests  # builds and runs all 9 test suites
```

Requires: g++ with C++17 support, Linux (epoll).

## Run

```bash
./minired --port 6380
```

Connect with the real `redis-cli`:

```bash
redis-cli -p 6380
```

## Implemented Commands

### Connection / Server
`PING`, `ECHO`, `QUIT`, `SELECT` (accepted, ignored — single DB), `DBSIZE`, `FLUSHDB`

### Generic Key Operations
`DEL`, `EXISTS`, `TYPE`, `EXPIRE`, `TTL`, `PERSIST`, `KEYS` (glob: `*`, `?`, literals)

### String
`SET`, `GET`, `SETNX`, `APPEND`, `STRLEN`, `INCR`, `INCRBY`, `DECR`, `DECRBY`

### List
`LPUSH`, `RPUSH`, `LPOP`, `RPOP`, `LLEN`, `LRANGE`, `LINDEX`

### Hash
`HSET`, `HGET`, `HDEL`, `HEXISTS`, `HLEN`, `HKEYS`, `HVALS`, `HGETALL`

### Sorted Set
`ZADD`, `ZSCORE`, `ZRANGE` (with optional `WITHSCORES`), `ZRANGEBYSCORE`, `ZRANK`, `ZCARD`, `ZREM`

## Architecture

```
main.cpp
  └─ Server (server.cpp)           ← single-threaded epoll event loop
       ├─ Client                   ← per-fd non-blocking read/write Sds buffers
       ├─ RESP parser (resp.cpp)   ← incremental, handles partial TCP input
       ├─ Store (store.cpp)        ← unordered_map keyspace + lazy TTL expiry
       │    ├─ Obj (store.h)       ← tagged union: str / list / hash / zset
       │    ├─ List (list.h)       ← doubly-linked list of Sds values
       │    ├─ Dict (dict.h)       ← open-addressing hash table (sds→sds)
       │    └─ ZSet (zset.h)       ← skip list + score map
       │         └─ SkipList       ← probabilistic O(log n), Pugh 1990
       └─ Commands (commands.cpp)  ← 44-command dispatch table
```

### Key Design Decisions
- **Single-threaded epoll**: `EPOLLIN` always watched; `EPOLLOUT` only when output buffer non-empty
- **Incremental RESP parser**: never reads a whole command in one `recv`; handles arbitrary TCP chunking
- **Lazy expiration**: every `Store::get()` checks `expire_at_ms` and evicts on the spot if stale
- **Binary-safe keys**: store keys built from `std::string(data, len)` — embedded nulls preserved
- **Skip list sentinel**: head node allocated with `malloc`+placement-new for all 32 forward pointer levels

## Known Limitations
- No persistence (Phase 3)
- Single database only (`SELECT` is a no-op)
- `ZRANGEBYSCORE` does not support `-inf`/`+inf` special tokens yet
- No active expiration sweep (lazy-only per Phase 2 spec)
