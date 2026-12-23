#include <cstdint>
#include "engine/memory/HeapUsage.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"

CVar* s_cvHeapAllocTracking;

bool ChangeHeapAllocTracking(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        SMemSetDebugFlags(SMEM_DEBUG_HEAPTRACKING, SMEM_DEBUG_HEAPTRACKING);
        ConsoleWrite("Heap tracking switched ON", DEFAULT_COLOR);
    } else {
        SMemSetDebugFlags(0, SMEM_DEBUG_HEAPTRACKING);
        ConsoleWrite("Heap tracking switched OFF", DEFAULT_COLOR);
    }

    return true;
}
