#pragma once
#include <stddef.h>
#include <stdint.h>

#include "Event.h"

namespace rumsnod {

struct BatchHeader {
    const char* nodeId;  // [a-z0-9-], 1..32 chars, so it never needs escaping
    const char* fw;      // same rule, plus '.'
    uint32_t boot;
    uint32_t nowS;       // uptime when the batch is sent; lets the server date each event
    uint32_t dropped;
};

// Writes {"node":..,"fw":..,"boot":..,"now":..,"dropped":..,"events":[...]} without
// heap allocation. Returns the length, or 0 (and an empty string) if anything is
// invalid or the buffer is too small - better to send nothing than half a batch.
size_t encodeBatch(const BatchHeader& h, const Event* ev, size_t n, char* out, size_t outSize);

bool isSafeToken(const char* s, bool allowDot = false);

}  // namespace rumsnod
