#ifndef WOW_SOURCE_OBJECT_OBJECT_H
#define WOW_SOURCE_OBJECT_OBJECT_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/units/Types.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"

class CGObjectData;

class CGObject {
    public:
    static const int32_t NUM_SAVED_FIELDS = 3;
    static const uint32_t s_savedFields[NUM_SAVED_FIELDS];

    static int32_t GetSavedIndexFromDataIndex(uint32_t index, uint32_t count, uint32_t unused_local);
    static int32_t TotalFieldsSaved();
    static uint32_t GetDataSize();
    static uint32_t TotalFields() {
        return GetDataSize() / sizeof(uint32_t);
    }

    // Port: the entity of the object in the world of entities (game/ecs), 0 if it has none. On x64 it takes the place of
    // unknown_0004 and of the padding behind it.
    /* 0004 */ uint64_t m_entity;
    /* 0008 */ CGObjectData* m_obj;
    /* 000C */ void* m_objMirror;
    /* 0010 */ uint32_t m_heapIndex;
    /* 0014 */ OBJECT_TYPE_ID m_typeId;

    virtual ~CGObject();
};

class CGObjectData {
    public:
    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        OBJECT_FIELD_GUID_SIZE = 2,
    };


    /* 0000 */ WOWGUID m_guid;
    /* 0008 */ OBJECT_TYPE m_type;
    /* 000C */ uint32_t m_entryID;
    /* 0010 */ float m_scale;
    /* 0014 */ uint32_t m_pad;
};

// INLINED
inline uint32_t CGObject::GetDataSize() {
    return sizeof(CGObjectData);
}

#endif
