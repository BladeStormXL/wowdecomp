#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/Object.h"
#include "game/entities/objects/WGUID.h"

class CGDynamicObjectData {
    public:
    // DWORD indices relative to this data block, not absolute network-field indices.
    enum FIELD_ID : uint32_t {
        DYNAMICOBJECT_CASTER = 0,
        DYNAMICOBJECT_BYTES = 2,
        DYNAMICOBJECT_SPELLID = 3,
        DYNAMICOBJECT_RADIUS = 4,
        DYNAMICOBJECT_CASTTIME = 5,
        DYNAMICOBJECT_END = 6,
    };

    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        DYNAMICOBJECT_CASTER_SIZE = 2,
    };

    static const int32_t NUM_FIELDS = 6;
    WOWGUID m_caster;
    uint8_t m_bytes[4];
    uint32_t m_spellID;
    float m_radius;
    uint32_t m_castTime;
};

/** The fields of a dynamic object as the server sends them, those of every object first. */
struct DynamicObjectFields : CGObjectData {
    CGDynamicObjectData m_dynamicObject;

    // No old value of its own fields is kept beside them: only those of every object.
    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base);
    static uint32_t TotalFieldsSaved() {
        return CGObject::TotalFieldsSaved();
    }

    static constexpr uint32_t GetDataSize();
    static constexpr uint32_t TotalFields();
};

static_assert(sizeof(DynamicObjectFields) == sizeof(CGObjectData) + sizeof(CGDynamicObjectData), "the fields of a dynamic object follow those of the object");
static_assert(sizeof(CGDynamicObjectData) == CGDynamicObjectData::NUM_FIELDS * sizeof(uint32_t), "the fields of a dynamic object");

constexpr uint32_t DynamicObjectFields::GetDataSize() {
    return sizeof(DynamicObjectFields);
}

constexpr uint32_t DynamicObjectFields::TotalFields() {
    return sizeof(DynamicObjectFields) / sizeof(uint32_t);
}
