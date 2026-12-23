#include <cstddef>
#include <cstdint>
#include "engine/memory/HeapUsage.h"
#include "engine/console/ConsoleCommand.h"

void HeapUsageDestroy() {
    ConsoleCommandUnregister("HeapUsage");
}

