#include <cstdint>
#include "engine/platform/Processor.h"

uint32_t OsGetProcessorFeatures() {
    int32_t vendor;
    return OsGetProcessorFeaturesEx(vendor);
}
