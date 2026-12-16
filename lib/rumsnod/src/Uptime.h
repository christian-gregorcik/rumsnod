#pragma once
#include <stdint.h>

namespace rumsnod {

// millis() wraps after ~49.7 days. Anything that subtracts two second-counts
// derived from it breaks at the wrap, so we extend it to 64 bits here and let
// the rest of the code work with a monotonic seconds counter.
class Uptime {
public:
    uint64_t update(uint32_t millisNow) {
        if (millisNow < last_) high_ += 1ULL << 32;
        last_ = millisNow;
        return high_ | millisNow;
    }

    uint32_t seconds(uint32_t millisNow) { return static_cast<uint32_t>(update(millisNow) / 1000); }

private:
    uint64_t high_ = 0;
    uint32_t last_ = 0;
};

}  // namespace rumsnod
