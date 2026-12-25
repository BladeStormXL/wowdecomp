#include "game/entities/objects/DynamicObject.h"
#include "game/entities/objects/MirrorCheck.h"

uint32_t DynamicObjectFields::DescriptorToMirrorOffset(uint32_t offset, [[maybe_unused]] uint32_t size, [[maybe_unused]] uint32_t base) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: nobody can watch a field of a dynamic object, so this always reports it (see MirrorCheck.h).
    const uint32_t first = sizeof(CGObjectData) / sizeof(uint32_t);
    MirrorReportUnmarked("dynamicobjectmirror.h", &s_dynamicObjectDescriptors[first], ARRSIZE(s_dynamicObjectDescriptors) - first, (offset - base) >> 2, __FILE__, __LINE__);
#endif
    return (offset & 3) + 4 * (DynamicObjectFields::TotalFieldsSaved() + CGDynamicObjectData::NUM_FIELDS);
}
