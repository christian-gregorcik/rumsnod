#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Event.h"

namespace rumsnod {

// Skriver en batch händelser som JSON utan dynamisk minnesallokering:
// {"node":"rum-412","fw":"0.1.0","dropped":0,"events":[{"seq":1,"t":12,"type":"door_open","v":0}]}
// Returnerar antal skrivna tecken, eller 0 om bufferten var för liten (då skickas inget
// halvfärdigt). Nod-id måste bestå av [a-z0-9-] så att det inte behöver escapas.
size_t encodeBatch(const char* nodeId, const char* fw, uint32_t dropped, const Event* ev,
                   size_t n, char* out, size_t outSize);

bool validNodeId(const char* id);

}  // namespace rumsnod
