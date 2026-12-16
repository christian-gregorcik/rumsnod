#pragma once
#include <stdint.h>

namespace rumsnod {

// Decides whether a room is occupied from a door contact and a PIR sensor.
//
//   door closes, then motion        -> someone is inside
//   door closes, no motion for N s  -> the guest left
//   motion with no door event       -> occupied (e.g. woke up from Unknown)
//
// Times are seconds from Uptime, which never wraps in practice.
class OccupancyTracker {
public:
    enum class State { Unknown, Occupied, Vacant };
    enum class Change { None, BecameOccupied, BecameVacant };

    explicit OccupancyTracker(uint32_t vacantAfterS = 600) : vacantAfterS_(vacantAfterS) {}

    void onDoorClosed(uint32_t nowS) {
        waiting_ = true;
        closedAt_ = nowS;
    }

    Change onMotion() {
        waiting_ = false;
        return set(State::Occupied);
    }

    Change tick(uint32_t nowS) {
        if (waiting_ && nowS - closedAt_ >= vacantAfterS_) {
            waiting_ = false;
            return set(State::Vacant);
        }
        return Change::None;
    }

    State state() const { return state_; }

private:
    Change set(State s) {
        if (s == state_) return Change::None;
        state_ = s;
        return s == State::Occupied ? Change::BecameOccupied : Change::BecameVacant;
    }

    uint32_t vacantAfterS_;
    State state_ = State::Unknown;
    bool waiting_ = false;
    uint32_t closedAt_ = 0;
};

}  // namespace rumsnod
