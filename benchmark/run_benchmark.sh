#!/bin/sh
# benchmark/run_benchmark.sh
# Phase 3 benchmark — Section 10.2.
#
# Usage:  sh benchmark/run_benchmark.sh
#
# Requires: redis-benchmark (sudo apt install redis-tools)
# The script builds minired, starts it on port 6399 (avoids clashing with a
# running Redis on 6379 or the default minired port 6380), runs all required
# benchmark suites, then cleanly shuts the server down.
#
# Prohibited tools NOT used:
#   - No Python at any layer
#   - No select/poll (the server itself uses epoll)
#   - No multithreaded architecture (single-threaded epoll)

set -e

BINARY=./minired
PORT=6399
DATA_DIR=/tmp/minired_bench_data
RDB_PATH=$DATA_DIR/dump.rdb
OUT_DIR=benchmark
OUT_FILE=$OUT_DIR/results.txt

mkdir -p "$DATA_DIR" "$OUT_DIR"
rm -f "$RDB_PATH"

# ── Build ─────────────────────────────────────────────────────────────────────
echo "[bench] building minired..."
make -s all
echo "[bench] build OK"

# ── Start server ──────────────────────────────────────────────────────────────
"$BINARY" --port "$PORT" --data "$RDB_PATH" &
SERVER_PID=$!
echo "[bench] minired started (pid $SERVER_PID) on port $PORT"

# Wait until server is ready (up to 5 s).
READY=0
for i in $(seq 1 50); do
    if redis-cli -p "$PORT" PING 2>/dev/null | grep -q PONG; then
        READY=1
        break
    fi
    sleep 0.1
done
if [ "$READY" -eq 0 ]; then
    echo "[bench] ERROR: server did not start in time"
    kill "$SERVER_PID" 2>/dev/null
    exit 1
fi
echo "[bench] server ready"

# ── Run benchmarks ────────────────────────────────────────────────────────────
{
echo "============================================================"
echo " MiniRed Phase 3 Benchmark — $(date)"
echo " Port: $PORT"
echo "============================================================"
echo ""

echo "------------------------------------------------------------"
echo " PING baseline (n=100 000)"
echo "------------------------------------------------------------"
redis-benchmark -p "$PORT" -t ping -n 100000 --csv
echo ""

echo "------------------------------------------------------------"
echo " SET / GET — 10 000 distinct keys (n=100 000)"
echo "------------------------------------------------------------"
redis-benchmark -p "$PORT" -t set,get -n 100000 -r 10000 --csv
echo ""

echo "------------------------------------------------------------"
echo " LPUSH / LPOP (n=50 000)"
echo "------------------------------------------------------------"
redis-benchmark -p "$PORT" -t lpush,lpop -n 50000 --csv
echo ""

echo "------------------------------------------------------------"
echo " HSET (n=50 000)"
echo "------------------------------------------------------------"
redis-benchmark -p "$PORT" -t hset -n 50000 --csv
echo ""

echo "------------------------------------------------------------"
echo " ZADD — sorted set / skip list (n=50 000)"
echo "------------------------------------------------------------"
redis-benchmark -p "$PORT" -t zadd -n 50000 --csv
echo ""

echo "============================================================"
echo " Benchmark complete"
echo "============================================================"
} 2>&1 | tee "$OUT_FILE"

# ── Shutdown ──────────────────────────────────────────────────────────────────
redis-cli -p "$PORT" SAVE  > /dev/null 2>&1 || true
redis-cli -p "$PORT" QUIT  > /dev/null 2>&1 || true
sleep 0.5
kill "$SERVER_PID" 2>/dev/null || true
wait "$SERVER_PID" 2>/dev/null || true

echo ""
echo "[bench] results saved to $OUT_FILE"
echo "[bench] done."
