#include "commands.h"

#include <cctype>
#include <cstring>
#include <cstdio>

static const Command cmd_table[] = {
    { "PING", 1, 2, cmd_ping },
    { "ECHO", 2, 2, cmd_echo },
    { "QUIT", 1, 1, cmd_quit },
    { "SET", 3, 3, cmd_set },
    { "GET", 2, 2, cmd_get },
    { "DEL", 2, -1, cmd_del },
    { "EXISTS", 2, -1, cmd_exists },
    { "DBSIZE", 1, 1, cmd_dbsize },
};

const Command *cmd_lookup(const char *name, size_t len) {
    for (const auto &cmd : cmd_table) {
        size_t clen = strlen(cmd.name);
        if (clen != len) continue;
        bool match = true;
        for (size_t i = 0; i < len; i++) {
            if (toupper(static_cast<unsigned char>(name[i])) != cmd.name[i]) {
                match = false;
                break;
            }
        }
        if (match) return &cmd;
    }
    return nullptr;
}

bool cmd_ping(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)store;
    if (argv.size() == 1)
        resp_write_simple(out, "PONG");
    else
        resp_write_bulk(out, argv[1].str);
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

bool cmd_set(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    store.set(std::string(argv[1].str.data(), argv[1].str.len()),
              Obj(argv[2].str.copy()));
    resp_write_simple(out, "OK");
    return false;
}

bool cmd_get(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    Obj *obj = store.get(std::string(argv[1].str.data(), argv[1].str.len()));
    if (!obj) {
        resp_write_null_bulk(out);
        return false;
    }
    if (obj->type != ObjType::String) {
        resp_write_error(out, "WRONGTYPE Operation against a key holding the wrong kind of value");
        return false;
    }
    resp_write_bulk(out, obj->str);
    return false;
}

bool cmd_del(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t deleted = 0;
    for (size_t i = 1; i < argv.size(); i++) {
        if (store.del(std::string(argv[i].str.data(), argv[i].str.len())))
            deleted++;
    }
    resp_write_integer(out, deleted);
    return false;
}

bool cmd_exists(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    int64_t count = 0;
    for (size_t i = 1; i < argv.size(); i++) {
        if (store.get(std::string(argv[i].str.data(), argv[i].str.len())))
            count++;
    }
    resp_write_integer(out, count);
    return false;
}

bool cmd_dbsize(Store &store, const std::vector<RespVal> &argv, Sds &out) {
    (void)argv;
    resp_write_integer(out, static_cast<int64_t>(store.size()));
    return false;
}
