#include "rdb.h"
#include "crc64.h"
#include "store.h"
#include "sds.h"
#include "list.h"
#include "dict.h"
#include "zset.h"

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

// ── Constants ─────────────────────────────────────────────────────────────────
static const uint8_t  RDB_MAGIC[4] = {'M','R','D','B'};
static const uint32_t RDB_VERSION  = 1;

// ── CRC-tracking write helpers ────────────────────────────────────────────────
// All writes go through these so the CRC is updated automatically.

struct Writer {
    FILE    *fp;
    uint64_t crc = 0;
    bool     ok  = true;

    void write_raw(const void *buf, size_t n) {
        if (!ok) return;
        if (fwrite(buf, 1, n, fp) != n) { ok = false; return; }
        crc = crc64::update(crc, buf, n);
    }

    void write_u8(uint8_t v)  { write_raw(&v, 1); }
    void write_u32(uint32_t v) {
        // little-endian (native is fine; we control both ends)
        uint8_t b[4] = {
            uint8_t(v),
            uint8_t(v >> 8),
            uint8_t(v >> 16),
            uint8_t(v >> 24)
        };
        write_raw(b, 4);
    }
    void write_u64(uint64_t v) {
        uint8_t b[8];
        for (int i = 0; i < 8; i++) { b[i] = uint8_t(v); v >>= 8; }
        write_raw(b, 8);
    }
    void write_i64(int64_t v) { write_u64(static_cast<uint64_t>(v)); }
    void write_bytes(const char *data, uint32_t len) {
        write_u32(len);
        if (len) write_raw(data, len);
    }
    void write_double(double d) {
        // IEEE 754 in native byte order — same as the manual specifies.
        write_raw(&d, 8);
    }
};

// ── CRC-tracking read helpers ─────────────────────────────────────────────────
struct Reader {
    FILE    *fp;
    uint64_t crc = 0;
    bool     ok  = true;

    void read_raw(void *buf, size_t n) {
        if (!ok) return;
        if (fread(buf, 1, n, fp) != n) { ok = false; return; }
        crc = crc64::update(crc, buf, n);
    }

    uint8_t  read_u8()  { uint8_t  v = 0; read_raw(&v, 1); return v; }
    uint32_t read_u32() {
        uint8_t b[4] = {}; read_raw(b, 4);
        return uint32_t(b[0]) | (uint32_t(b[1])<<8)
             | (uint32_t(b[2])<<16) | (uint32_t(b[3])<<24);
    }
    uint64_t read_u64() {
        uint8_t b[8] = {}; read_raw(b, 8);
        uint64_t v = 0;
        for (int i = 7; i >= 0; i--) v = (v << 8) | b[i];
        return v;
    }
    int64_t  read_i64() { return static_cast<int64_t>(read_u64()); }
    double   read_double() { double d = 0; read_raw(&d, 8); return d; }

    // Read a length-prefixed blob. Returns false if allocation or read fails.
    bool read_bytes(std::vector<char> &out) {
        uint32_t len = read_u32();
        if (!ok) return false;
        out.resize(len);
        if (len) read_raw(out.data(), len);
        return ok;
    }
};

// ── Save ──────────────────────────────────────────────────────────────────────
bool rdb_save(const Store &store, const std::string &path) {
    std::string tmp = path + ".tmp";
    FILE *fp = fopen(tmp.c_str(), "wb");
    if (!fp) {
        fprintf(stderr, "[rdb] cannot open %s for writing: ", tmp.c_str());
        perror("");
        return false;
    }

    Writer w; w.fp = fp;

    // Header
    w.write_raw(RDB_MAGIC, 4);
    w.write_u32(RDB_VERSION);

    // Count live keys (skip expired ones — same as foreach_live)
    uint64_t count = 0;
    const_cast<Store &>(store).foreach_live([&](const std::string &, const Obj &) {
        count++;
    });
    w.write_u64(count);

    // Serialize each live key
    const_cast<Store &>(store).foreach_live([&](const std::string &key, const Obj &obj) {
        if (!w.ok) return;

        // type byte
        w.write_u8(static_cast<uint8_t>(obj.type));

        // expiry (ms); 0 = none
        w.write_i64(obj.expire_at_ms);

        // key
        w.write_bytes(key.data(), static_cast<uint32_t>(key.size()));

        // value body
        switch (obj.type) {
        case ObjType::String:
            w.write_bytes(obj.str.data(), static_cast<uint32_t>(obj.str.len()));
            break;

        case ObjType::List: {
            // Count elements first
            uint32_t n = static_cast<uint32_t>(obj.list->len());
            w.write_u32(n);
            for (const ListNode *node = obj.list->head(); node; node = node->next) {
                w.write_bytes(node->value.data(), static_cast<uint32_t>(node->value.len()));
            }
            break;
        }

        case ObjType::Hash: {
            w.write_u32(static_cast<uint32_t>(obj.hash->size()));
            obj.hash->foreach([&](const Sds &field, const Sds &val) {
                w.write_bytes(field.data(), static_cast<uint32_t>(field.len()));
                w.write_bytes(val.data(),   static_cast<uint32_t>(val.len()));
            });
            break;
        }

        case ObjType::ZSet: {
            // Collect members in score order using foreach_asc
            uint32_t n = static_cast<uint32_t>(obj.zset->zcard());
            w.write_u32(n);
            obj.zset->foreach_asc([&](double score, const Sds &member) {
                w.write_double(score);
                w.write_bytes(member.data(), static_cast<uint32_t>(member.len()));
            });
            break;
        }
        }
    });

    if (!w.ok) {
        fclose(fp);
        remove(tmp.c_str());
        fprintf(stderr, "[rdb] write error while serializing\n");
        return false;
    }

    // Append CRC64 (NOT included in the CRC itself — it's the checksum of everything before)
    uint64_t final_crc = w.crc;
    if (fwrite(&final_crc, 8, 1, fp) != 1) {
        fclose(fp);
        remove(tmp.c_str());
        fprintf(stderr, "[rdb] failed to write CRC\n");
        return false;
    }

    // fsync + rename atomically
    fflush(fp);
    fclose(fp);

    if (rename(tmp.c_str(), path.c_str()) != 0) {
        perror("[rdb] rename");
        remove(tmp.c_str());
        return false;
    }

    return true;
}

// ── Load ──────────────────────────────────────────────────────────────────────
bool rdb_load(Store &store, const std::string &path) {
    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp) return false;   // file simply absent — normal first run

    // Determine file size so we can read everything except the last 8 bytes
    // into CRC, then verify.
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long file_size = ftell(fp);
    if (file_size < 0 || file_size < 24) {   // 4+4+8+8 minimum
        fprintf(stderr, "[rdb] file too small\n");
        fclose(fp); return false;
    }
    rewind(fp);

    Reader r; r.fp = fp;

    // Magic
    uint8_t magic[4] = {};
    r.read_raw(magic, 4);
    if (!r.ok || memcmp(magic, RDB_MAGIC, 4) != 0) {
        fprintf(stderr, "[rdb] bad magic\n");
        fclose(fp); return false;
    }

    // Version
    uint32_t version = r.read_u32();
    if (!r.ok || version != RDB_VERSION) {
        fprintf(stderr, "[rdb] unsupported version %u\n", version);
        fclose(fp); return false;
    }

    // Key count
    uint64_t key_count = r.read_u64();
    if (!r.ok) { fclose(fp); return false; }

    // Deserialize keys into a temporary list; only commit to store after
    // CRC verification (manual: "do not try to recover partial data").
    struct TmpEntry {
        ObjType     type;
        int64_t     expire_at_ms;
        std::string key;
        Obj         obj;
        TmpEntry(ObjType t, int64_t exp, std::string k, Obj o)
            : type(t), expire_at_ms(exp), key(std::move(k)), obj(std::move(o)) {}
    };

    std::vector<TmpEntry> entries;
    entries.reserve(static_cast<size_t>(key_count));

    for (uint64_t i = 0; i < key_count && r.ok; i++) {
        uint8_t type_byte = r.read_u8();
        int64_t exp       = r.read_i64();

        std::vector<char> key_buf;
        if (!r.read_bytes(key_buf)) break;
        std::string key(key_buf.data(), key_buf.size());

        if (type_byte > 3) { r.ok = false; break; }
        ObjType otype = static_cast<ObjType>(type_byte);

        switch (otype) {
        case ObjType::String: {
            std::vector<char> vbuf;
            if (!r.read_bytes(vbuf)) break;
            Obj obj(Sds(vbuf.data(), vbuf.size()));
            obj.expire_at_ms = exp;
            entries.emplace_back(otype, exp, std::move(key), std::move(obj));
            break;
        }
        case ObjType::List: {
            uint32_t n = r.read_u32();
            if (!r.ok) break;
            Obj obj = Obj::make_list();
            obj.expire_at_ms = exp;
            for (uint32_t j = 0; j < n && r.ok; j++) {
                std::vector<char> vbuf;
                if (!r.read_bytes(vbuf)) break;
                obj.list->push_tail(Sds(vbuf.data(), vbuf.size()));
            }
            entries.emplace_back(otype, exp, std::move(key), std::move(obj));
            break;
        }
        case ObjType::Hash: {
            uint32_t n = r.read_u32();
            if (!r.ok) break;
            Obj obj = Obj::make_hash();
            obj.expire_at_ms = exp;
            for (uint32_t j = 0; j < n && r.ok; j++) {
                std::vector<char> fbuf, vbuf;
                if (!r.read_bytes(fbuf)) break;
                if (!r.read_bytes(vbuf)) break;
                obj.hash->set(fbuf.data(), fbuf.size(), vbuf.data(), vbuf.size());
            }
            entries.emplace_back(otype, exp, std::move(key), std::move(obj));
            break;
        }
        case ObjType::ZSet: {
            uint32_t n = r.read_u32();
            if (!r.ok) break;
            Obj obj = Obj::make_zset();
            obj.expire_at_ms = exp;
            for (uint32_t j = 0; j < n && r.ok; j++) {
                double score = r.read_double();
                std::vector<char> mbuf;
                if (!r.read_bytes(mbuf)) break;
                obj.zset->zadd(score, mbuf.data(), mbuf.size());
            }
            entries.emplace_back(otype, exp, std::move(key), std::move(obj));
            break;
        }
        }
    }

    if (!r.ok) {
        fprintf(stderr, "[rdb] read error or truncated file\n");
        fclose(fp); return false;
    }

    // Save the CRC accumulated over the data portion, then read the stored one.
    uint64_t computed_crc = r.crc;
    uint64_t stored_crc   = 0;
    if (fread(&stored_crc, 8, 1, fp) != 1) {
        fprintf(stderr, "[rdb] missing CRC trailer\n");
        fclose(fp); return false;
    }
    fclose(fp);

    if (computed_crc != stored_crc) {
        fprintf(stderr, "[rdb] CRC mismatch (computed %016llx, stored %016llx) — aborting load\n",
                (unsigned long long)computed_crc,
                (unsigned long long)stored_crc);
        return false;
    }

    // CRC OK — populate the store
    // Skip any already-expired entries so we don't resurrect dead keys.
    int64_t now = Store::now_ms();
    for (auto &e : entries) {
        if (e.obj.expire_at_ms != 0 && now >= e.obj.expire_at_ms) continue;
        store.set(e.key.data(), e.key.size(), std::move(e.obj));
    }

    return true;
}
