#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/Object.h"
#include "game/entities/items/Item.h"
#include "game/entities/objects/WGUID.h"

class CGContainerData {
    public:
    // DWORD indices relative to this data block, not absolute network-field indices.
    enum FIELD_ID : uint32_t {
        CONTAINER_FIELD_NUM_SLOTS = 0,
        CONTAINER_ALIGN_PAD = 1,
        CONTAINER_FIELD_SLOT_1 = 2,
        CONTAINER_END = 74,
    };

    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        CONTAINER_FIELD_SLOT_1_SIZE = 72,
    };


    static const int32_t NUM_FIELDS = 74;
    uint32_t m_numSlots;
    uint8_t m_pad [4];
    WOWGUID m_slots [36];
};

/** The fields of a bag as the server sends them: those of an item first. */
struct ContainerFields : ItemFields {
    CGContainerData m_container;

    // Beside those of an item: the slots.
    static constexpr uint32_t NUM_SAVED_FIELDS = CGContainerData::FIELD_SIZE::CONTAINER_FIELD_SLOT_1_SIZE;

    static uint32_t GetSavedIndexFromDataIndex(uint32_t index, uint32_t count);
    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base);
    static uint32_t TotalFieldsSaved() {
        return ItemFields::TotalFieldsSaved() + NUM_SAVED_FIELDS;
    }

    static constexpr uint32_t GetDataSize();
    static constexpr uint32_t TotalFields();
};

static_assert(sizeof(ContainerFields) == sizeof(ItemFields) + sizeof(CGContainerData), "the fields of a bag follow those of an item");
static_assert(sizeof(CGContainerData) == CGContainerData::NUM_FIELDS * sizeof(uint32_t), "the fields of a bag");

constexpr uint32_t ContainerFields::GetDataSize() {
    return sizeof(ContainerFields);
}

constexpr uint32_t ContainerFields::TotalFields() {
    return sizeof(ContainerFields) / sizeof(uint32_t);
}
