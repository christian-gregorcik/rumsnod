#include "Payload.h"

#include <stdio.h>

namespace rumsnod {

const char* toString(EventType t) {
    switch (t) {
        case EventType::DoorOpen: return "door_open";
        case EventType::DoorClose: return "door_close";
        case EventType::Motion: return "motion";
        case EventType::Occupied: return "occupied";
        case EventType::Vacant: return "vacant";
        case EventType::Temperature: return "temperature";
    }
    return "unknown";
}

bool validNodeId(const char* id) {
    if (!id || !*id) return false;
    size_t len = 0;
    for (const char* p = id; *p; ++p, ++len) {
        char c = *p;
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        if (!ok || len >= 32) return false;
    }
    return true;
}

size_t encodeBatch(const char* nodeId, const char* fw, uint32_t dropped, const Event* ev,
                   size_t n, char* out, size_t outSize) {
    if (!out || outSize == 0 || !validNodeId(nodeId)) return 0;
    size_t pos = 0;
    auto put = [&](int w) -> bool {
        if (w < 0 || static_cast<size_t>(w) >= outSize - pos) return false;
        pos += static_cast<size_t>(w);
        return true;
    };
    if (!put(snprintf(out, outSize, "{\"node\":\"%s\",\"fw\":\"%s\",\"dropped\":%lu,\"events\":[",
                      nodeId, fw, static_cast<unsigned long>(dropped))))
        return out[0] = '\0', 0;
    for (size_t i = 0; i < n; ++i) {
        if (!put(snprintf(out + pos, outSize - pos, "%s{\"seq\":%lu,\"t\":%lu,\"type\":\"%s\",\"v\":%d}",
                          i ? "," : "", static_cast<unsigned long>(ev[i].seq),
                          static_cast<unsigned long>(ev[i].uptimeS), toString(ev[i].type), ev[i].value)))
            return out[0] = '\0', 0;
    }
    if (!put(snprintf(out + pos, outSize - pos, "]}"))) return out[0] = '\0', 0;
    return pos;
}

}  // namespace rumsnod
