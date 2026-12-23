#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_AURADATA_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_AURADATA_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

class CDataStore;
class CGUnit_C;

// Aura packet bits. Names describe the native reader and client consumers;
// 0x10 is the client cancellation/filter gate, distinct from the harmful bit.
enum AURA_FLAGS : uint8_t {
    AURA_FLAG_EFFECT_0 = 0x1,
    AURA_FLAG_EFFECT_1 = 0x2,
    AURA_FLAG_EFFECT_2 = 0x4,
    AURA_FLAG_SELF_CAST = 0x8,
    AURA_FLAG_CANCELABLE = 0x10,
    AURA_FLAG_HAS_DURATION = 0x20,
    AURA_FLAG_UNKNOWN_6 = 0x40,
    AURA_FLAG_HARMFUL = 0x80,
    AURA_FLAG_EFFECT_MASK = AURA_FLAG_EFFECT_0 | AURA_FLAG_EFFECT_1 | AURA_FLAG_EFFECT_2,
};

constexpr int32_t AURA_HARMFUL_FLAG_SHIFT = 7;

#pragma pack(push, 4)
struct AuraData {
    public:
    WOWGUID m_creator;
    int32_t m_spellId;
    uint8_t m_flags;
    uint8_t m_level;
    uint8_t m_stackCount;
    uint8_t unknown_000F;
    int32_t m_duration;
    int32_t m_endTime;

    void Unpack(CGUnit_C* unit, uint32_t time, CDataStore* msg);
};

struct SortedAuraInfo {
    public:
    uint32_t m_auraIndex;
    int32_t m_spellId;
};
#pragma pack(pop)

#endif
