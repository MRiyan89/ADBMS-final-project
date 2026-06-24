#include "resp.h"

#include <cstring>
#include <cstdio>

static int find_crlf(const char *buf, size_t len) {
    for (size_t i = 0; i + 1 < len; i++) {
        if (buf[i] == '\r' && buf[i+1] == '\n')
            return static_cast<int>(i);
    }
    return -1;
}

static bool parse_int64(const char *buf, size_t len, int64_t &out) {
    if (len == 0) return false;
    int64_t sign = 1;
    size_t i = 0;
    int64_t val = 0;
    if (buf[0] == '-') { sign = -1; i = 1; }
    if (i == len) return false;
    for (; i < len; i++) {
        if (buf[i] < '0' || buf[i] > '9') return false;
        val = val * 10 + (buf[i] - '0');
    }
    out = sign * val;
    return true;
}

static int parse_one(const char *buf, size_t len, RespVal &out) {
    if (len == 0) return 0;
    char type_byte = buf[0];
    int crlf = find_crlf(buf + 1, len - 1);
    if (crlf < 0) return 0;
    const char *line = buf + 1;
    size_t line_len = static_cast<size_t>(crlf);
    size_t consumed = 1 + line_len + 2;

    switch (type_byte) {
    case '+':
        out = RespVal::make_simple(line, line_len);
        return static_cast<int>(consumed);
    case '-':
        out = RespVal::make_error(line, line_len);
        return static_cast<int>(consumed);
    case ':': {
        int64_t n = 0;
        if (!parse_int64(line, line_len, n)) return -1;
        out = RespVal::make_integer(n);
        return static_cast<int>(consumed);
    }
    case '$': {
        int64_t bulk_len = 0;
        if (!parse_int64(line, line_len, bulk_len)) return -1;
        if (bulk_len == -1) {
            out = RespVal::make_null_bulk();
            return static_cast<int>(consumed);
        }
        if (bulk_len < 0) return -1;
        size_t need = consumed + static_cast<size_t>(bulk_len) + 2;
        if (len < need) return 0;
        const char *data = buf + consumed;
        if (data[bulk_len] != '\r' || data[bulk_len + 1] != '\n') return -1;
        out = RespVal::make_bulk(data, static_cast<size_t>(bulk_len));
        return static_cast<int>(need);
    }
    case '*': {
        int64_t count = 0;
        if (!parse_int64(line, line_len, count)) return -1;
        if (count == -1) {
            RespVal v; v.type = RespType::Array; v.is_null = true;
            out = std::move(v);
            return static_cast<int>(consumed);
        }
        if (count < 0) return -1;
        std::vector<RespVal> children;
        children.reserve(static_cast<size_t>(count));
        size_t pos = consumed;
        for (int64_t i = 0; i < count; i++) {
            RespVal child;
            int used = parse_one(buf + pos, len - pos, child);
            if (used <= 0) return used;
            children.push_back(std::move(child));
            pos += static_cast<size_t>(used);
        }
        out = RespVal::make_array(std::move(children));
        return static_cast<int>(pos);
    }
    default: {
        int crlf2 = find_crlf(buf, len);
        if (crlf2 < 0) return 0;
        std::vector<RespVal> args;
        size_t i = 0;
        size_t end = static_cast<size_t>(crlf2);
        while (i < end) {
            while (i < end && buf[i] == ' ') i++;
            if (i >= end) break;
            size_t j = i;
            while (j < end && buf[j] != ' ') j++;
            args.push_back(RespVal::make_bulk(buf + i, j - i));
            i = j;
        }
        if (args.empty()) return -1;
        out = RespVal::make_array(std::move(args));
        return crlf2 + 2;
    }
}
}

int resp_parse(const char *buf, size_t len, RespVal &out) {
    return parse_one(buf, len, out);
}

static void append_int64(Sds &buf, int64_t n) {
    char tmp[24];
    int  neg = (n < 0);
    if (neg) n = -n;
    int  i   = 0;
    do {
        tmp[i++] = '0' + static_cast<char>(n % 10);
        n /= 10;
    } while (n > 0);
    if (neg) tmp[i++] = '-';
    for (int a = 0, b = i - 1; a < b; a++, b--) {
        char t = tmp[a]; tmp[a] = tmp[b]; tmp[b] = t;
    }
    buf.append(tmp, static_cast<size_t>(i));
}

void resp_write_simple(Sds &buf, const char *msg, size_t len) {
    buf.append('+'); buf.append(msg, len); buf.append("\r\n", 2);
}
void resp_write_simple(Sds &buf, const char *msg) {
    resp_write_simple(buf, msg, strlen(msg));
}
void resp_write_error(Sds &buf, const char *msg, size_t len) {
    buf.append('-'); buf.append(msg, len); buf.append("\r\n", 2);
}
void resp_write_error(Sds &buf, const char *msg) {
    resp_write_error(buf, msg, strlen(msg));
}
void resp_write_integer(Sds &buf, int64_t n) {
    buf.append(':'); append_int64(buf, n); buf.append("\r\n", 2);
}
void resp_write_bulk(Sds &buf, const char *data, size_t len) {
    buf.append('$'); append_int64(buf, static_cast<int64_t>(len));
    buf.append("\r\n", 2); buf.append(data, len); buf.append("\r\n", 2);
}
void resp_write_bulk(Sds &buf, const Sds &data) {
    resp_write_bulk(buf, data.data(), data.len());
}
void resp_write_null_bulk(Sds &buf) {
    buf.append("$-1\r\n", 5);
}
void resp_write_array_header(Sds &buf, int64_t count) {
    buf.append('*'); append_int64(buf, count); buf.append("\r\n", 2);
}