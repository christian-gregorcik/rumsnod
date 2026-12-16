#pragma once
#include <stdint.h>

namespace rumsnod {

// Debounces a digital input. A new level is accepted once the raw signal has
// been stable for `stableMs`. Uses unsigned subtraction, so it survives the
// millis() wrap.
class Debouncer {
public:
    enum class Edge { None, Rising, Falling };

    explicit Debouncer(uint32_t stableMs, bool initial = false)
        : stableMs_(stableMs), state_(initial), lastRaw_(initial) {}

    Edge update(bool raw, uint32_t nowMs) {
        if (raw != lastRaw_) {
            lastRaw_ = raw;
            changedAt_ = nowMs;
            return Edge::None;
        }
        if (raw != state_ && nowMs - changedAt_ >= stableMs_) {
            state_ = raw;
            return raw ? Edge::Rising : Edge::Falling;
        }
        return Edge::None;
    }

    bool state() const { return state_; }

private:
    uint32_t stableMs_;
    bool state_;
    bool lastRaw_;
    uint32_t changedAt_ = 0;
};

}  // namespace rumsnod
