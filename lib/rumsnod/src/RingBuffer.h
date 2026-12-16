#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rumsnod {

// Fast buffert utan heap-allokering för händelser som väntar på nätverk.
// När den är full skrivs den äldsta över och `dropped()` räknas upp, så att servern
// kan se att data har gått förlorad under ett långt avbrott.
template <typename T, size_t N>
class RingBuffer {
    static_assert(N > 0, "kapaciteten måste vara större än noll");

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

    // Kopierar upp till `max` äldsta element utan att ta bort dem. Ta bort med `drop`
    // först när servern har kvitterat, annars försvinner data vid ett misslyckat anrop.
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
