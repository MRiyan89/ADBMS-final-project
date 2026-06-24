#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cassert>

struct SdsHeader {
    size_t len;
    size_t cap;
};

class Sds {
public:
    explicit Sds(size_t reserve = 0) {
        alloc(reserve);
        hdr()->len  = 0;
        data_[0]    = '\0';
    }

    Sds(const char *s) {
        size_t n = s ? strlen(s) : 0;
        alloc(n);
        if (n) memcpy(data_, s, n);
        hdr()->len = n;
        data_[n]   = '\0';
    }

    Sds(const char *s, size_t n) {
        alloc(n);
        if (n && s) memcpy(data_, s, n);
        hdr()->len = n;
        data_[n]   = '\0';
    }

    Sds(Sds &&other) noexcept : data_(other.data_) {
        other.data_ = nullptr;
    }

    Sds &operator=(Sds &&other) noexcept {
        if (this != &other) {
            free_buf();
            data_       = other.data_;
            other.data_ = nullptr;
        }
        return *this;
    }

    Sds(const Sds &)            = delete;
    Sds &operator=(const Sds &) = delete;

    ~Sds() { free_buf(); }

    Sds copy() const {
        return Sds(data_, hdr()->len);
    }

    size_t len() const { return data_ ? hdr()->len : 0; }
    size_t cap() const { return data_ ? hdr()->cap : 0; }
    bool   empty() const { return len() == 0; }

    const char *data() const { return data_; }
    char       *data()       { return data_; }

    const char *c_str() const { return data_; }

    char operator[](size_t i) const { return data_[i]; }
    char &operator[](size_t i)      { return data_[i]; }

    bool operator==(const Sds &other) const {
        if (len() != other.len()) return false;
        return memcmp(data_, other.data_, len()) == 0;
    }
    bool operator!=(const Sds &other) const { return !(*this == other); }

    bool operator==(const char *s) const {
        size_t slen = s ? strlen(s) : 0;
        if (len() != slen) return false;
        return memcmp(data_, s, len()) == 0;
    }
    bool operator!=(const char *s) const { return !(*this == s); }

    int compare(const char *s, size_t slen) const {
        size_t minlen = len() < slen ? len() : slen;
        int    r      = memcmp(data_, s, minlen);
        if (r != 0)       return r;
        if (len() < slen) return -1;
        if (len() > slen) return  1;
        return 0;
    }

    Sds &append(const char *s, size_t n) {
        size_t new_len = hdr()->len + n;
        if (new_len > hdr()->cap)
            grow(new_len);
        memcpy(data_ + hdr()->len, s, n);
        hdr()->len  = new_len;
        data_[new_len] = '\0';
        return *this;
    }

    Sds &append(const char *s) {
        return append(s, strlen(s));
    }

    Sds &append(const Sds &other) {
        return append(other.data_, other.len());
    }

    Sds &append(char c) {
        return append(&c, 1);
    }

    void clear() {
        if (data_) {
            hdr()->len = 0;
            data_[0]   = '\0';
        }
    }

    void consume(size_t n) {
        assert(n <= len());
        size_t remaining = len() - n;
        if (remaining > 0)
            memmove(data_, data_ + n, remaining);
        hdr()->len       = remaining;
        data_[remaining] = '\0';
    }

private:
    char *data_ = nullptr;

    SdsHeader *hdr() const {
        return reinterpret_cast<SdsHeader *>(data_ - sizeof(SdsHeader));
    }

    void alloc(size_t cap) {
        if (cap == 0) cap = 8;
        void *raw = ::operator new(sizeof(SdsHeader) + cap + 1);
        SdsHeader *h = static_cast<SdsHeader *>(raw);
        h->len  = 0;
        h->cap  = cap;
        data_   = reinterpret_cast<char *>(h + 1);
    }

    void grow(size_t needed) {
        size_t new_cap = hdr()->cap;
        if (new_cap == 0) new_cap = 8;
        while (new_cap < needed)
            new_cap *= 2;
        size_t old_len = hdr()->len;
        void  *raw     = ::operator new(sizeof(SdsHeader) + new_cap + 1);
        SdsHeader *nh  = static_cast<SdsHeader *>(raw);
        nh->len = old_len;
        nh->cap = new_cap;
        char *new_data = reinterpret_cast<char *>(nh + 1);
        memcpy(new_data, data_, old_len + 1);
        free_buf();
        data_ = new_data;
    }

    void free_buf() {
        if (data_) {
            ::operator delete(hdr());
            data_ = nullptr;
        }
    }
};
