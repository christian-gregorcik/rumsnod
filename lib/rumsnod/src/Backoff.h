#pragma once
#include <stdint.h>

namespace rumsnod {

// Exponentiell väntetid mellan sändförsök, med tak. Hindrar att hundra rum hamrar på
// servern samtidigt efter ett nätverksavbrott. `jitter` (0..1) sprider ut försöken.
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
