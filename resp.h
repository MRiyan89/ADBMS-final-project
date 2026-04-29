#pragma once

#include "sds.h"

#include <vector>
#include <cstdint>

enum class RespType {
    SimpleString,
    Error,
    Integer,
    BulkString,
    Array,
};

struct RespVal {
    RespType type;
    bool is_null = false;
    int64_t integer = 0;
    Sds str;
    std::vector<RespVal> children;

    static RespVal make_simple(const char *s, size_t n) {
        RespVal v; v.type = RespType::SimpleString; v.str = Sds(s, n); return v;
    }
    static RespVal make_error(const char *s, size_t n) {
        RespVal v; v.type = RespType::Error; v.str = Sds(s, n); return v;
    }
    static RespVal make_error(const char *s) {
        return make_error(s, strlen(s));
    }
    static RespVal make_integer(int64_t n) {
        RespVal v; v.type = RespType::Integer; v.integer = n; return v;
    }
    static RespVal make_bulk(const char *s, size_t n) {
        RespVal v; v.type = RespType::BulkString; v.str = Sds(s, n); return v;
    }
    static RespVal make_bulk(const char *s) {
        return make_bulk(s, strlen(s));
    }
    static RespVal make_null_bulk() {
        RespVal v; v.type = RespType::BulkString; v.is_null = true; return v;
    }
    static RespVal make_array(std::vector<RespVal> elems) {
        RespVal v; v.type = RespType::Array; v.children = std::move(elems); return v;
    }

    RespVal() : type(RespType::SimpleString), str() {}

    RespVal(RespVal &&) = default;
    RespVal &operator=(RespVal &&) = default;
    RespVal(const RespVal &) = delete;
    RespVal &operator=(const RespVal &) = delete;
};

int resp_parse(const char *buf, size_t len, RespVal &out);
void resp_write_simple (Sds &buf, const char *msg, size_t len);
void resp_write_simple (Sds &buf, const char *msg);
void resp_write_error (Sds &buf, const char *msg, size_t len);
void resp_write_error (Sds &buf, const char *msg);
void resp_write_integer (Sds &buf, int64_t n);
void resp_write_bulk (Sds &buf, const char *data, size_t len);
void resp_write_bulk (Sds &buf, const Sds &data);
void resp_write_null_bulk (Sds &buf);
void resp_write_array_header (Sds &buf, int64_t count);
