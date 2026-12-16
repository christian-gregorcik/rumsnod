#pragma once
#include <stdint.h>

namespace rumsnod {

// Avstudsar en digital ingång (t.ex. en dörrkontakt). Ett nytt läge godtas först när
// råsignalen har varit stabil i `stableMs` millisekunder. Klarar att millis() slår runt.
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
        if (raw != state_ && static_cast<uint32_t>(nowMs - changedAt_) >= stableMs_) {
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
