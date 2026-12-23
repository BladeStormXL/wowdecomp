#include <cstddef>
#include <cstdint>
#include "engine/memory/HeapUsage.h"
#include "engine/console/ConsoleCommand.h"

// VERIFY: 28c3bf02 auto
// OFFSET: 0x004D27D0
void HeapUsageDestroy() {
    ConsoleCommandUnregister("HeapUsage");
}

