#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/Object.h"
#include "game/entities/objects/WGUID.h"

// Replicated corpse flags, separate from runtime and dynamic flag words.
enum CORPSE_FIELD_FLAGS : uint32_t {
    CORPSE_FIELD_FLAG_NONE               = 0x00000000u,
    CORPSE_FIELD_FLAG_BONES              = 0x00000001u,
    // Reference only: TC 3.3.5 CORPSE_FLAG_UNK1 = 0x00000002; no client reader found.
    CORPSE_FIELD_FLAG_PVP                = 0x00000004u, // TC 3.3.5 calls this UNK2; UnitIsPVP establishes its role.
    CORPSE_FIELD_FLAG_HIDE_HELM          = 0x00000008u,
    CORPSE_FIELD_FLAG_HIDE_CLOAK         = 0x00000010u,
    CORPSE_FIELD_FLAG_SKINNABLE          = 0x00000020u, // Player-corpse skin/insignia action; TC calls this LOOTABLE.
};

// Replicated corpse dynamic flags, separate from static and runtime flags.
enum CORPSE_DYNAMIC_FLAGS : uint32_t {
    CORPSE_DFLAG_LOOTABLE = 0x1,
};

class CGCorpseData {
    public:
    // DWORD indices relative to this data block, not absolute network-field indices.
    enum FIELD_ID : uint32_t {
        CORPSE_FIELD_OWNER = 0,
        CORPSE_FIELD_PARTY = 2,
        CORPSE_FIELD_DISPLAY_ID = 4,
        CORPSE_FIELD_ITEM = 5,
        CORPSE_FIELD_BYTES_1 = 24,
        CORPSE_FIELD_BYTES_2 = 25,
        CORPSE_FIELD_GUILD = 26,
        CORPSE_FIELD_FLAGS = 27,
        CORPSE_FIELD_DYNAMIC_FLAGS = 28,
        CORPSE_FIELD_PAD = 29,
        CORPSE_END = 30,
    };

    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        CORPSE_FIELD_OWNER_SIZE = 2,
        CORPSE_FIELD_PARTY_SIZE = 2,
        CORPSE_FIELD_ITEM_SIZE = 19,
    };

    static const int32_t NUM_FIELDS = 30;
    WOWGUID m_corpseFieldOwner;
    WOWGUID m_corpseFieldParty;
    uint32_t m_corpseFieldDisplayId;
    uint32_t m_corpseFieldItem [19];
    uint8_t m_corpseFieldBytes1 [4];
    uint8_t m_corpseFieldBytes2 [4];
    uint32_t m_corpseFieldGuild;
    uint32_t m_corpseFieldFlags;
    uint32_t m_corpseFieldDynamicFlags;
    uint32_t m_corpseFieldPad;

    /** Of bones: nobody comes back to it. */
    bool IsBones() const {
        return (this->m_corpseFieldFlags & CORPSE_FIELD_FLAG_BONES) != 0;
    }

    bool IsSkinnable() const {
        return (this->m_corpseFieldFlags & CORPSE_FIELD_FLAG_SKINNABLE) != 0;
    }

    bool IsLootable() const {
        return (this->m_corpseFieldDynamicFlags & CORPSE_DFLAG_LOOTABLE) != 0;
    }

    uint32_t Race() const {
        return this->m_corpseFieldBytes1[1];
    }

    uint32_t Sex() const {
        return this->m_corpseFieldBytes1[2];
    }
};

/** The fields of a corpse as the server sends them, those of every object first. */
struct CorpseFields : CGObjectData {
    CGCorpseData m_corpse;

    // The words whose old value is kept beside the fields, for who watches them: those of every object, then these.
    static constexpr uint32_t NUM_SAVED_FIELDS = 3;

    static uint32_t GetSavedIndexFromDataIndex(uint32_t index, uint32_t count);
    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base);
    static uint32_t TotalFieldsSaved() {
        return CGObject::TotalFieldsSaved() + NUM_SAVED_FIELDS;
    }

    static constexpr uint32_t GetDataSize();
    static constexpr uint32_t TotalFields();
};

static_assert(sizeof(CorpseFields) == sizeof(CGObjectData) + sizeof(CGCorpseData), "the fields of a corpse follow those of the object");
static_assert(sizeof(CGCorpseData) == CGCorpseData::NUM_FIELDS * sizeof(uint32_t), "the fields of a corpse");

constexpr uint32_t CorpseFields::GetDataSize() {
    return sizeof(CorpseFields);
}

constexpr uint32_t CorpseFields::TotalFields() {
    return sizeof(CorpseFields) / sizeof(uint32_t);
}
