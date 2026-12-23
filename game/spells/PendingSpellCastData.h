#ifndef WOW_SOURCE_MAGIC_MAGICCLIENT_PENDINGSPELLCASTDATA_H
#define WOW_SOURCE_MAGIC_MAGICCLIENT_PENDINGSPELLCASTDATA_H

#include <cstddef>
#include <cstdint>
#include "game/spells/SpellEnums.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"

class CDataStore;

class PendingSpellCastData {
    public:
    enum CastFlags : uint32_t {
        // Stored spell-start/go word; distinct from the outgoing cast-request byte.
        CAST_NONE = 0x0,
        CAST_HIDDEN = 0x1,
        CAST_HAS_AMMO = 0x20,
        // Bit 0x40 is observed only in this combined recast guard.
        CAST_SUPPRESS_RECAST_MASK = 0x41,
        CAST_MISSES_FIRST = 0x400,
        CAST_HAS_POWER = 0x800,
        CAST_HAS_TRAJECTORY = 0x20000,
        CAST_SKIP_START_RECOVERY = 0x40000,
        CAST_HAS_VISUAL_OVERRIDES = 0x80000,
        CAST_HAS_RUNES = 0x200000,
        CAST_HAS_IMMUNITIES = 0x4000000,
    };

    WOWGUID m_castItem;
    WOWGUID m_caster;
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint32_t m_spellId;
    uint8_t m_castCount;
    uint8_t unused_001D [3];
    uint32_t m_targetFlags; // SPELL_TARGET_TYPE
    uint32_t unused_0024;
    WOWGUID m_objectTarget;
    WOWGUID m_itemTarget;
    WOWGUID m_castTarget; // Target the delayed trajectory cast is sent with (name inferred).
    WOWGUID m_sourceTarget;
    WOWGUID m_destTarget;
    C3Vector m_sourcePos;
    C3Vector m_destPos;
    float unused_0068;
    uint32_t unused_006C;
    uint32_t unused_0070;
    uint32_t unused_0074;
    uint32_t unused_0078;
    uint32_t unused_007C;
    uint32_t unused_0080;
    uint32_t unused_0084;
    uint32_t unused_0088;
    uint32_t unused_008C;
    char m_targetString [128];
    uint32_t unused_0110;
    uint32_t m_castFlags;
    uint32_t unused_0118;
    float m_elevation;
    float m_missileSpeed;
    uint32_t m_glyphSlot;
    uint32_t unused_0128;
    uint32_t unused_012C;

    PendingSpellCastData();
    C3Vector GetDestLocation() const;
    static void WriteTargetInfo(const PendingSpellCastData* data, CDataStore* msg);
};

class CDataStore;

void SpellGetCastTargets(PendingSpellCastData* data, CDataStore* msg);

#endif
