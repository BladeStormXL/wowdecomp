#ifndef WOW_SOURCE_OBJECT_DYNAMICOBJECT_H
#define WOW_SOURCE_OBJECT_DYNAMICOBJECT_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/Object.h"
#include "game/entities/objects/WGUID.h"

class CGDynamicObjectData;

class CGDynamicObject {
    public:
    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, int32_t local, uint32_t base);
    static uint32_t GetSavedIndexFromDataIndex(uint32_t index, uint32_t unused_count, int32_t unused_local);
    static int32_t TotalFieldsSaved();
    static uint32_t GetDataSize();
    static uint32_t TotalFields() {
        return GetDataSize() / sizeof(uint32_t);
    }

    CGDynamicObjectData* m_dynamicObject;
    void* m_dynamicObjectMirror;
};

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

inline uint32_t CGDynamicObject::GetDataSize() {
    return sizeof(CGObjectData) + sizeof(CGDynamicObjectData);
}

#endif
