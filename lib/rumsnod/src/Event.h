#pragma once
#include <stdint.h>

namespace rumsnod {

enum class EventType : uint8_t { DoorOpen, DoorClose, Motion, Occupied, Vacant, Temperature };

struct Event {
    uint32_t seq;      // löpnummer från noden, gör att servern kan avdubbla omsändningar
    uint32_t uptimeS;  // sekunder sedan start; servern sätter riktig tid vid mottagning
    EventType type;
    int16_t value;     // t.ex. temperatur i tiondels grader, annars 0
};

const char* toString(EventType t);

}  // namespace rumsnod
