#pragma once

#include "resp.h"
#include "store.h"

#include <vector>
#include <functional>

using CmdFn = std::function<bool(Store &store, const std::vector<RespVal> &argv, Sds &out)>;
struct Command {
    const char *name;
    int min_args;
    int max_args;
    CmdFn fn;
};

const Command *cmd_lookup(const char *name, size_t len);

bool cmd_ping (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_echo (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_quit (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_set (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_get (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_del (Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_exists(Store &store, const std::vector<RespVal> &argv, Sds &out);
bool cmd_dbsize(Store &store, const std::vector<RespVal> &argv, Sds &out);
