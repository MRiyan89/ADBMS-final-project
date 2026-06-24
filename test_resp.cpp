#include <cstdio>
#include <cstring>

#include "../src/resp.h"
#include "../src/sds.h"

static int tests_run    = 0;
static int tests_passed = 0;

#define check(cond, msg) do {                                   \
    tests_run++;                                                \
    if (cond) {                                                 \
        tests_passed++;                                         \
        printf("  PASS  %s\n", msg);                           \
    } else {                                                    \
        printf("  FAIL  %s  (line %d)\n", msg, __LINE__);      \
    }                                                           \
} while(0)

static bool parse_full(const char *wire, RespVal &out) {
    return resp_parse(wire, strlen(wire), out) > 0;
}

static bool parse_byte_by_byte(const char *wire, RespVal &out) {
    size_t len = strlen(wire);
    for (size_t i = 1; i <= len; i++) {
        int used = resp_parse(wire, i, out);
        if (used < 0) return false;
        if (used > 0) return true;
    }
    return false;
}

static void test_simple_string() {
    printf("--- simple string ---\n");
    RespVal v;
    check(parse_full("+OK\r\n", v),               "parses +OK");
    check(v.type == RespType::SimpleString,       "type is SimpleString");
    check(v.str  == "OK",                         "content is OK");
}

static void test_error() {
    printf("--- error ---\n");
    RespVal v;
    check(parse_full("-ERR something\r\n", v),    "parses error");
    check(v.type == RespType::Error,              "type is Error");
    check(memcmp(v.str.data(), "ERR", 3) == 0,     "starts with ERR");
}

static void test_integer() {
    printf("--- integer ---\n");
    RespVal v;
    check(parse_full(":1234\r\n", v),   "parses integer");
    check(v.type == RespType::Integer,  "type is Integer");
    check(v.integer == 1234,            "value is 1234");

    RespVal neg;
    check(parse_full(":-99\r\n", neg),  "parses negative integer");
    check(neg.integer == -99,           "value is -99");
}

static void test_bulk_string() {
    printf("--- bulk string ---\n");
    RespVal v;
    check(parse_full("$5\r\nhello\r\n", v),   "parses bulk string");
    check(v.type == RespType::BulkString,     "type is BulkString");
    check(v.str.len() == 5,                   "length is 5");
    check(v.str == "hello",                   "content is hello");

    RespVal n;
    check(parse_full("$-1\r\n", n),           "parses null bulk");
    check(n.is_null,                          "is_null is true");

    RespVal b;
    check(parse_full("$7\r\nhel\r\nlo\r\n", b), "bulk with embedded CRLF");
    check(b.str.len() == 7,                   "embedded CRLF: length 7");
    check(memcmp(b.str.data(), "hel\r\nlo", 7) == 0, "embedded CRLF: content");
}

static void test_array() {
    printf("--- array (SET greeting hello) ---\n");
    const char *wire =
        "*3\r\n$3\r\nSET\r\n$8\r\ngreeting\r\n$5\r\nhello\r\n";
    RespVal v;
    check(parse_full(wire, v),                  "parses array");
    check(v.type == RespType::Array,            "type is Array");
    check(v.children.size() == 3,               "count is 3");
    check(v.children[0].str == "SET",           "argv[0] is SET");
    check(v.children[1].str == "greeting",      "argv[1] is greeting");
    check(v.children[2].str == "hello",         "argv[2] is hello");
}

static void test_partial_simple() {
    printf("--- partial input: +PONG byte by byte ---\n");
    RespVal v;
    check(parse_byte_by_byte("+PONG\r\n", v),   "assembled from bytes");
    check(v.type == RespType::SimpleString,     "type correct");
    check(v.str == "PONG",                      "content correct");
}

static void test_partial_bulk() {
    printf("--- partial input: $5\\r\\nhello\\r\\n byte by byte ---\n");
    RespVal v;
    check(parse_byte_by_byte("$5\r\nhello\r\n", v), "assembled bulk from bytes");
    check(v.str == "hello",                         "content correct");
}

static void test_partial_array() {
    printf("--- partial input: SET command byte by byte ---\n");
    const char *wire = "*3\r\n$3\r\nSET\r\n$3\r\nfoo\r\n$3\r\nbar\r\n";
    RespVal v;
    check(parse_byte_by_byte(wire, v),          "assembled array from bytes");
    check(v.children.size() == 3,               "count is 3");
    check(v.children[0].str == "SET",           "argv[0] is SET");
    check(v.children[1].str == "foo",           "argv[1] is foo");
    check(v.children[2].str == "bar",           "argv[2] is bar");
}

static void test_incomplete_returns_zero() {
    printf("--- incomplete input returns 0 ---\n");
    RespVal v;
    check(resp_parse("+OK",        3,  v) == 0, "'+OK' (no CRLF) returns 0");
    check(resp_parse("$5\r\nhel",  7,  v) == 0, "partial bulk returns 0");
    check(resp_parse("*3\r\n$3\r\nSET\r\n", 13, v) == 0, "partial array returns 0");
}

static void test_protocol_error() {
    printf("--- protocol errors return -1 ---\n");
    RespVal v;
    check(resp_parse("NOTRESP\r\n",      9,  v) < 0, "unknown type byte returns -1");
    check(resp_parse("$abc\r\nhello\r\n",13, v) < 0, "non-numeric bulk len returns -1");
}

static void test_writer() {
    printf("--- resp writer (Sds output buffer) ---\n");

    Sds buf;

    resp_write_simple(buf, "OK");
    check(buf.len() == 5 && memcmp(buf.data(), "+OK\r\n", 5) == 0,
          "write_simple produces +OK\\r\\n");

    buf.clear();
    resp_write_error(buf, "ERR bad input");
    check(memcmp(buf.data(), "-ERR bad input\r\n", 16) == 0,
          "write_error correct");

    buf.clear();
    resp_write_integer(buf, 42);
    check(memcmp(buf.data(), ":42\r\n", 5) == 0,
          "write_integer correct");

    buf.clear();
    resp_write_bulk(buf, "hello", 5);
    check(memcmp(buf.data(), "$5\r\nhello\r\n", 11) == 0,
          "write_bulk correct");

    buf.clear();
    resp_write_null_bulk(buf);
    check(memcmp(buf.data(), "$-1\r\n", 5) == 0,
          "write_null_bulk correct");

    buf.clear();
    resp_write_array_header(buf, 3);
    check(memcmp(buf.data(), "*3\r\n", 4) == 0,
          "write_array_header correct");
}

int main() {
    test_simple_string();
    test_error();
    test_integer();
    test_bulk_string();
    test_array();
    test_partial_simple();
    test_partial_bulk();
    test_partial_array();
    test_incomplete_returns_zero();
    test_protocol_error();
    test_writer();

    printf("\n%d / %d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
