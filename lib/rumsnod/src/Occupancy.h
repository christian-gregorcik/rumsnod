#pragma once
#include <stdint.h>

namespace rumsnod {

// Avgör om ett hotellrum är upptaget utifrån dörrkontakt och rörelsesensor.
// Regeln som används i hotellbranschen: dörren stängs och rörelse ses efteråt => någon är
// inne. Dörren stängs och ingen rörelse ses inom `vacantAfterS` => rummet lämnades.
// Rörelse när rummet är tomt utan dörrhändelse (t.ex. städning redan inne) => upptaget.
class OccupancyTracker {
public:
    enum class State { Unknown, Occupied, Vacant };
    enum class Change { None, BecameOccupied, BecameVacant };

    explicit OccupancyTracker(uint32_t vacantAfterS = 600) : vacantAfterS_(vacantAfterS) {}

    Change onDoorClosed(uint32_t nowS) {
        waiting_ = true;
        closedAt_ = nowS;
        return Change::None;
    }

    Change onMotion(uint32_t /*nowS*/) {
        waiting_ = false;
        return set(State::Occupied);
    }

    // Anropas regelbundet från loopen.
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
