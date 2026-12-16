#pragma once
#include <stdint.h>

namespace rumsnod {

enum class EventType : uint8_t { DoorOpen, DoorClose, Motion, Occupied, Vacant, Temperature };

// seq restarts at 1 on every boot. Together with the boot counter that the
// node keeps in flash, (boot, seq) is unique and lets the server drop resends.
struct Event {
    uint32_t seq;
    uint32_t uptimeS;
    EventType type;
    int16_t value;  // tenths of a degree for Temperature, otherwise 0
};

const char* toString(EventType t);

}  // namespace rumsnod
