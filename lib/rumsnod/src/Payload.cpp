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

bool isSafeToken(const char* s, bool allowDot) {
    if (!s || !*s) return false;
    size_t len = 0;
    for (const char* p = s; *p; ++p) {
        char c = *p;
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || (allowDot && c == '.');
        if (!ok || ++len > 32) return false;
    }
    return true;
}

namespace {

class Writer {
public:
    Writer(char* out, size_t size) : out_(out), size_(size) {}

    template <typename... Args>
    bool put(const char* fmt, Args... args) {
        if (failed_) return false;
        int w = snprintf(out_ + pos_, size_ - pos_, fmt, args...);
        if (w < 0 || static_cast<size_t>(w) >= size_ - pos_) {
            failed_ = true;
            return false;
        }
        pos_ += static_cast<size_t>(w);
        return true;
    }

    size_t finish() {
        if (failed_) {
            out_[0] = '\0';
            return 0;
        }
        return pos_;
    }

private:
    char* out_;
    size_t size_;
    size_t pos_ = 0;
    bool failed_ = false;
};

}  // namespace

size_t encodeBatch(const BatchHeader& h, const Event* ev, size_t n, char* out, size_t outSize) {
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    if (!isSafeToken(h.nodeId) || !isSafeToken(h.fw, true) || (n > 0 && !ev)) return 0;

    Writer w(out, outSize);
    w.put("{\"node\":\"%s\",\"fw\":\"%s\",\"boot\":%lu,\"now\":%lu,\"dropped\":%lu,\"events\":[", h.nodeId, h.fw,
          static_cast<unsigned long>(h.boot), static_cast<unsigned long>(h.nowS),
          static_cast<unsigned long>(h.dropped));
    for (size_t i = 0; i < n; ++i) {
        w.put("%s{\"seq\":%lu,\"t\":%lu,\"type\":\"%s\",\"v\":%d}", i ? "," : "",
              static_cast<unsigned long>(ev[i].seq), static_cast<unsigned long>(ev[i].uptimeS),
              toString(ev[i].type), static_cast<int>(ev[i].value));
    }
    w.put("%s", "]}");
    return w.finish();
}

}  // namespace rumsnod
