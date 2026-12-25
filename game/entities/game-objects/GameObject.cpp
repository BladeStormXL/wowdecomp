#include "game/entities/game-objects/GameObject.h"
#include <array>
#include "game/entities/objects/MirrorCheck.h"
#include "game/entities/objects/Object.h"

static constexpr std::array<uint32_t, GameObjectFields::NUM_SAVED_FIELDS> s_savedFields = {
    CGGameObjectData::FIELD_ID::GAMEOBJECT_FLAGS,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_DYNAMIC,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_BYTES_1,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_END,
};

uint32_t GameObjectFields::GetSavedIndexFromDataIndex(uint32_t index, [[maybe_unused]] uint32_t count) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the gameobjectmirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_gameObjectDescriptors[sizeof(CGObjectData) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_gameObjectDescriptors) - sizeof(CGObjectData) / sizeof(uint32_t);
#endif

    for (uint32_t i = 0; i < s_savedFields.size(); i++) {
        if (s_savedFields[i] == index) {
#if defined(WOWDECOMP_ASSERTIONS)
            MirrorCheckSavedRange(s_savedFields.data(), NUM_SAVED_FIELDS, i, index, count, "gameobjectmirror.h", names, numNames, __FILE__, __LINE__);
#endif
            return i;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("gameobjectmirror.h", names, numNames, index, __FILE__, __LINE__);
#endif
    return CGGameObjectData::NUM_FIELDS;
}

uint32_t GameObjectFields::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base) {
    return (offset & 3) + 4 * (CGObject::TotalFieldsSaved() + GameObjectFields::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2));
}
