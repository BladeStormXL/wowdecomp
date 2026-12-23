#include "engine/storm/storm.h"

void StormRtlDestroy() {
    SErrSetLogCallback(nullptr);
    SMemDestroy();
    SErrDestroy();
    SLogDestroy();
}

void StormRtlInitialize() {
    SLogInitialize();
    SMemInitialize();
}
