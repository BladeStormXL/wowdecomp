#include "game/entities/corpses/Corpse.h"
#include <array>
#include "game/entities/objects/MirrorCheck.h"
#include "game/entities/objects/Object.h"

static constexpr std::array<uint32_t, CorpseFields::NUM_SAVED_FIELDS> s_savedFields = {
    CGCorpseData::FIELD_ID::CORPSE_FIELD_FLAGS,
    CGCorpseData::FIELD_ID::CORPSE_FIELD_DYNAMIC_FLAGS,
    CGCorpseData::FIELD_ID::CORPSE_END,
};

uint32_t CorpseFields::GetSavedIndexFromDataIndex(uint32_t index, [[maybe_unused]] uint32_t count) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the corpsemirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_corpseDescriptors[sizeof(CGObjectData) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_corpseDescriptors) - sizeof(CGObjectData) / sizeof(uint32_t);
#endif

    for (uint32_t i = 0; i < s_savedFields.size(); i++) {
        if (s_savedFields[i] == index) {
#if defined(WOWDECOMP_ASSERTIONS)
            MirrorCheckSavedRange(s_savedFields.data(), NUM_SAVED_FIELDS, i, index, count, "corpsemirror.h", names, numNames, __FILE__, __LINE__);
#endif
            return i;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("corpsemirror.h", names, numNames, index, __FILE__, __LINE__);
#endif
    return CGCorpseData::NUM_FIELDS;
}

uint32_t CorpseFields::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base) {
    return (offset & 3) + 4 * (CGObject::TotalFieldsSaved() + CorpseFields::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2));
}
