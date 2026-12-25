#include "game/entities/items/Item.h"
#include <array>
#include "game/entities/objects/MirrorCheck.h"
#include "game/entities/objects/Object.h"

// A run of words whose old value is kept.
struct SavedRun {
    uint32_t m_first;
    uint32_t m_count;
};

static constexpr auto s_savedFields = [] {
    constexpr SavedRun runs[] = {
        { CGItemData::FIELD_ID::ITEM_FIELD_OWNER, CGItemData::FIELD_SIZE::ITEM_FIELD_OWNER_SIZE },
        { CGItemData::FIELD_ID::ITEM_FIELD_STACK_COUNT, 1 },
        { CGItemData::FIELD_ID::ITEM_FIELD_SPELL_CHARGES, CGItemData::FIELD_SIZE::ITEM_FIELD_SPELL_CHARGES_SIZE },
        { CGItemData::FIELD_ID::ITEM_FIELD_FLAGS, 1 },
        { CGItemData::FIELD_ID::ITEM_FIELD_ENCHANTMENT_1_1, CGItemData::NUM_ENCHANTMENTS * sizeof(ItemEnchantment) / sizeof(uint32_t) },
        { CGItemData::FIELD_ID::ITEM_FIELD_DURABILITY, 1 },
        { CGItemData::FIELD_ID::ITEM_FIELD_MAXDURABILITY, 1 },
    };
    std::array<uint32_t, ItemFields::NUM_SAVED_FIELDS> fields = {};
    uint32_t count = 0;

    for (const SavedRun& run : runs) {
        for (uint32_t i = 0; i < run.m_count; i++) {
            fields[count++] = run.m_first + i;
        }
    }

    return fields;
}();

static_assert(s_savedFields.back() == CGItemData::FIELD_ID::ITEM_FIELD_MAXDURABILITY, "NUM_SAVED_FIELDS is the sum of the runs");

uint32_t ItemFields::GetSavedIndexFromDataIndex(uint32_t index, [[maybe_unused]] uint32_t count) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the itemmirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_itemDescriptors[sizeof(CGObjectData) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_itemDescriptors) - sizeof(CGObjectData) / sizeof(uint32_t);
#endif

    for (uint32_t i = 0; i < s_savedFields.size(); i++) {
        if (s_savedFields[i] == index) {
#if defined(WOWDECOMP_ASSERTIONS)
            MirrorCheckSavedRange(s_savedFields.data(), NUM_SAVED_FIELDS, i, index, count, "itemmirror.h", names, numNames, __FILE__, __LINE__);
#endif
            return i;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("itemmirror.h", names, numNames, index, __FILE__, __LINE__);
#endif
    return CGItemData::NUM_FIELDS;
}

uint32_t ItemFields::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base) {
    return (offset & 3) + 4 * (CGObject::TotalFieldsSaved() + ItemFields::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2));
}
