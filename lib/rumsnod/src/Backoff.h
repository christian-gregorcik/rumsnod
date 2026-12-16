#pragma once
#include <stdint.h>

namespace rumsnod {

// Exponential retry delay with a cap. jitter in [0, 1] shortens the delay by
// up to half, so a hotel full of nodes doesn't retry in lockstep after an outage.
class Backoff {
public:
    Backoff(uint32_t baseMs, uint32_t maxMs) : base_(baseMs), max_(maxMs) {}

    uint32_t nextDelayMs(float jitter = 0.0f) {
        uint32_t d = base_;
        for (uint8_t i = 0; i < attempts_ && d < max_; ++i) d = (d > max_ / 2) ? max_ : d * 2;
        if (d > max_) d = max_;
        if (attempts_ < 31) ++attempts_;
        if (jitter < 0) jitter = 0;
        if (jitter > 1) jitter = 1;
        return d - static_cast<uint32_t>(d * 0.5f * jitter);
    }

    void reset() { attempts_ = 0; }
    uint8_t attempts() const { return attempts_; }

private:
    uint32_t base_;
    uint32_t max_;
    uint8_t attempts_ = 0;
};

}  // namespace rumsnod
