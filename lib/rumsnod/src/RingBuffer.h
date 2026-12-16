#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rumsnod {

// Fixed-size queue for events waiting on the network. No heap.
// When full, the oldest entry is overwritten and dropped() goes up, so the
// server can tell that data was lost during a long outage.
template <typename T, size_t N>
class RingBuffer {
    static_assert(N > 0, "capacity must be non-zero");

public:
    void push(const T& item) {
        if (count_ == N) {
            tail_ = (tail_ + 1) % N;
            --count_;
            ++dropped_;
        }
        data_[head_] = item;
        head_ = (head_ + 1) % N;
        ++count_;
    }

    // Copies up to `max` of the oldest items without removing them. Call drop()
    // only once the server has acknowledged, otherwise a failed POST loses data.
    size_t peek(T* out, size_t max) const {
        size_t n = max < count_ ? max : count_;
        for (size_t i = 0; i < n; ++i) out[i] = data_[(tail_ + i) % N];
        return n;
    }

    void drop(size_t n) {
        if (n > count_) n = count_;
        tail_ = (tail_ + n) % N;
        count_ -= n;
    }

    size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }
    static constexpr size_t capacity() { return N; }
    uint32_t dropped() const { return dropped_; }
    void clearDropped() { dropped_ = 0; }

private:
    T data_[N]{};
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t count_ = 0;
    uint32_t dropped_ = 0;
};

}  // namespace rumsnod
