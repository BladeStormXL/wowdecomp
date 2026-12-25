#include "game/entities/items/Container.h"
#include "game/entities/items/Item.h"
#include "game/entities/objects/MirrorCheck.h"
#include "game/entities/objects/Object.h"

#if defined(WOWDECOMP_ASSERTIONS)
#include <array>

// The saved words in order, for the checks below.
static constexpr auto s_savedFields = [] {
    std::array<uint32_t, ContainerFields::NUM_SAVED_FIELDS> fields = {};

    for (uint32_t i = 0; i < fields.size(); i++) {
        fields[i] = CGContainerData::FIELD_ID::CONTAINER_FIELD_SLOT_1 + i;
    }

    return fields;
}();
#endif

uint32_t ContainerFields::GetSavedIndexFromDataIndex(uint32_t index, [[maybe_unused]] uint32_t count) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the containermirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_containerDescriptors[sizeof(ItemFields) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_containerDescriptors) - sizeof(ItemFields) / sizeof(uint32_t);
#endif
    // The slots follow each other: one before them wraps around and is past the end too.
    uint32_t saved = index - CGContainerData::FIELD_ID::CONTAINER_FIELD_SLOT_1;

    if (saved < NUM_SAVED_FIELDS) {
#if defined(WOWDECOMP_ASSERTIONS)
        MirrorCheckSavedRange(s_savedFields.data(), NUM_SAVED_FIELDS, saved, index, count, "containermirror.h", names, numNames, __FILE__, __LINE__);
#endif
        return saved;
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("containermirror.h", names, numNames, index, __FILE__, __LINE__);
#endif
    return CGContainerData::NUM_FIELDS;
}

uint32_t ContainerFields::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base) {
    return (offset & 3) + 4 * (ItemFields::TotalFieldsSaved() + ContainerFields::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2));
}
