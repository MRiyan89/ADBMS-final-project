#pragma once

#include "sds.h"
#include <cstddef>
#include <cstdint>
#include <utility>

// Doubly-linked list of Sds values (Section 5.3)
// Each node owns its value.

struct ListNode {
    Sds        value;
    ListNode  *prev;
    ListNode  *next;

    explicit ListNode(Sds v)
        : value(std::move(v)), prev(nullptr), next(nullptr) {}
};

class List {
public:
    List()  : head_(nullptr), tail_(nullptr), len_(0) {}
    ~List() { clear(); }

    List(const List &)            = delete;
    List &operator=(const List &) = delete;
    List(List &&other) noexcept
        : head_(other.head_), tail_(other.tail_), len_(other.len_)
    {
        other.head_ = other.tail_ = nullptr;
        other.len_ = 0;
    }

    // Push to head (LPUSH pushes left; multiple args each prepend,
    // so the last arg ends up at the head - we push one at a time).
    void push_head(Sds val) {
        ListNode *n = new ListNode(std::move(val));
        n->next = head_;
        n->prev = nullptr;
        if (head_) head_->prev = n;
        else        tail_ = n;
        head_ = n;
        len_++;
    }

    // Push to tail.
    void push_tail(Sds val) {
        ListNode *n = new ListNode(std::move(val));
        n->prev = tail_;
        n->next = nullptr;
        if (tail_) tail_->next = n;
        else        head_ = n;
        tail_ = n;
        len_++;
    }

    // Pop from head. Returns false if list is empty.
    bool pop_head(Sds &out) {
        if (!head_) return false;
        ListNode *n = head_;
        head_ = n->next;
        if (head_) head_->prev = nullptr;
        else        tail_ = nullptr;
        out = std::move(n->value);
        delete n;
        len_--;
        return true;
    }

    // Pop from tail.
    bool pop_tail(Sds &out) {
        if (!tail_) return false;
        ListNode *n = tail_;
        tail_ = n->prev;
        if (tail_) tail_->next = nullptr;
        else        head_ = nullptr;
        out = std::move(n->value);
        delete n;
        len_--;
        return true;
    }

    // Random access by index (0-based). Returns nullptr if out of range.
    const Sds *index(int64_t idx) const {
        int64_t len = static_cast<int64_t>(len_);
        if (idx < 0) idx = len + idx;
        if (idx < 0 || idx >= len) return nullptr;
        // Walk from nearest end.
        ListNode *cur;
        if (idx <= len / 2) {
            cur = head_;
            for (int64_t i = 0; i < idx; i++) cur = cur->next;
        } else {
            cur = tail_;
            for (int64_t i = len - 1; i > idx; i--) cur = cur->prev;
        }
        return &cur->value;
    }

    int64_t  len()  const { return static_cast<int64_t>(len_); }
    bool     empty() const { return len_ == 0; }
    ListNode *head() const { return head_; }
    ListNode *tail() const { return tail_; }

    void clear() {
        ListNode *cur = head_;
        while (cur) {
            ListNode *next = cur->next;
            delete cur;
            cur = next;
        }
        head_ = tail_ = nullptr;
        len_ = 0;
    }

private:
    ListNode *head_;
    ListNode *tail_;
    size_t    len_;
};
