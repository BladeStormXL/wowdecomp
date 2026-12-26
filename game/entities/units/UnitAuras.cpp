#include "game/entities/units/UnitAuras.h"
#include <cstdint>
#include <cstring>
#include <malloc.h>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellDispelTypeRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/Spell.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/character/StableInfo.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/world/camera/Camera.h"
#include "game/world/time/FrameTime.h"

uint32_t Units::GetAuraCount(Unit unit) {
    return unit.State().m_auras ? unit.State().m_auras->m_data.Count() : 0;
}

// A unit that never had a slot has no array to read; what is asked of it is an empty slot.
const AuraData& Units::AuraAt(Unit unit, uint32_t index) {
    static const AuraData s_empty = {};
    return unit.State().m_auras ? unit.State().m_auras->m_data[index] : s_empty;
}

int32_t Units::GetAuraSpellId(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_spellId;
}

AuraData* Units::GetAura(Unit unit, uint32_t index) {
    if (index >= Units::GetAuraCount(unit)) {
        return nullptr;
    }

    return &unit.State().m_auras->m_data[index];
}

uint8_t Units::GetAuraFlags(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_flags;
}

uint64_t Units::GetAuraCaster(Unit unit, uint32_t index) {
    const WOWGUID& creator = Units::AuraAt(unit, index).m_creator;
    return creator.m_guid;
}

bool Units::HasAuraBySpellId(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        if (unit.State().m_auras->m_data[i].m_spellId == spellId) {
            return true;
        }
    }

    return false;
}

bool Units::HasAuraActive(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (aura->m_spellId == spellId) {
            for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                if ((1 << effect) & aura->m_flags) {
                    return true;
                }
            }
        }
    }

    return false;
}

int32_t Units::GetAuraIndex(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        if (unit.State().m_auras->m_data[i].m_spellId == spellId) {
            return i;
        }
    }

    return -1;
}

void Units::UpdateAuraEffectMask(Unit unit) {
    auto& mask = unit.State().m_auraEffectMask;
    mask.reset();

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (!g_spellDB.GetRecord(aura->m_spellId, &spell)) {
            continue;
        }

        for (int32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            const auto kind = static_cast<uint32_t>(spell.m_effectAura[effect]);

            if ((aura->m_flags & (1 << effect)) && kind < mask.size()) {
                mask.set(kind);
            }
        }
    }
}

bool Units::HasAuraEffect(Unit unit, SPELL_AURA auraType) {
    const auto& mask = unit.State().m_auraEffectMask;
    const auto kind = static_cast<uint32_t>(auraType);
    return kind < mask.size() && mask[kind];
}

uint8_t Units::GetAuraLevel(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_level;
}

uint8_t Units::GetAuraStackCount(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_stackCount;
}

BOOL Packet_AuraUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    Units::OnAuraUpdate(unit, msg, msgId == SMSG_AURA_UPDATE_ALL);
    return TRUE;
}

void AuraData::Unpack(Unit unit, uint32_t time, CDataStore* msg) {
    msg->Get(reinterpret_cast<uint32_t&>(this->m_spellId));

    if (!this->m_spellId) {
        return;
    }

    msg->Get(this->m_flags);
    msg->Get(this->m_level);
    msg->Get(this->m_stackCount);
    SmartGUID creator;

    if (this->m_flags & AURA_FLAG_SELF_CAST) {
        creator.m_guid = unit->m_obj->m_guid.m_guid;
    } else {
        *msg >> creator;
    }

    this->m_creator = creator;

    if (!(this->m_flags & AURA_FLAG_HAS_DURATION)) {
        this->m_duration = 0;
        this->m_endTime = 0;
        return;
    }

    msg->Get(reinterpret_cast<uint32_t&>(this->m_duration));
    uint32_t remaining;
    msg->Get(remaining);
    this->m_endTime = remaining + time;

    if (!this->m_endTime) {
        this->m_endTime = 1;
    }
}

// The box of the slots is made with the first slot, and stays to the end of the unit: the number of slots never
// goes down, and an emptied slot keeps what it held but its spell. The entity of the unit owns the box when there is
// one; a unit without entity frees it itself.
void Units::MakeAuras(Unit unit) {
    unit.State().m_auras = new UnitAuras();

    if (unit->m_entity) {
        bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_AURAS, unit.State().m_auras);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }
}

void Units::AddAuraSlot(Unit unit, uint8_t slot) {
    uint32_t count = Units::GetAuraCount(unit);

    if (count > slot) {
        return;
    }

    if (!unit.State().m_auras) {
        Units::MakeAuras(unit);
    }

    unit.State().m_auras->m_data.SetCount(slot + 1);

    // A new slot holds no spell, and nothing of what its memory held before.
    for (uint32_t i = count; i <= slot; i++) {
        unit.State().m_auras->m_data[i] = AuraData{};
    }

    for (uint32_t j = 0; j < sizeof(unit.State().m_auras->m_sorted) / sizeof(unit.State().m_auras->m_sorted[0]); j++) {
        unit.State().m_auras->m_sorted[j].SetCount(slot + 1);

        for (uint32_t i = count; i <= slot; i++) {
            unit.State().m_auras->m_sorted[j][i].m_auraIndex = 256;
            unit.State().m_auras->m_sorted[j][i].m_spellId = 0;
        }
    }

    unit.State().m_auras->m_handItemSpellIds.SetCount(slot + 1);

    for (uint32_t i = count; i <= slot; i++) {
        unit.State().m_auras->m_handItemSpellIds[i] = 0;
    }
}

void Units::OnAuraUpdate(Unit unit, CDataStore* msg, bool updateAll) {
    uint32_t time = OsGetAsyncTimeMs();
    uint32_t oldCount = Units::GetAuraCount(unit);
    AuraData* oldAuras = static_cast<AuraData*>(alloca(sizeof(AuraData) * oldCount));
    uint8_t updated[256];

    if (oldCount) {
        memcpy(oldAuras, &unit.State().m_auras->m_data[0], sizeof(AuraData) * oldCount);
    }

    if (updateAll) {
        if (oldCount) {
            memset(&unit.State().m_auras->m_data[0], 0, sizeof(AuraData) * oldCount);
        }

        memset(updated, 1, sizeof(updated));
    } else {
        memset(updated, 0, sizeof(updated));
    }

    while (msg->remaining()) {
        uint8_t slot;
        msg->Get(slot);
        updated[slot] = 1;
        Units::AddAuraSlot(unit, slot);
        unit.State().m_auras->m_data[slot].Unpack(unit, time, msg);
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
    Units::UpdateAuraEffectMask(unit);
    bool changed = false;

    for (uint32_t i = 0; i < oldCount; i++) {
        if (!updated[i]) {
            continue;
        }

        int32_t oldSpellId = oldAuras[i].m_spellId;
        uint32_t oldActive = oldAuras[i].m_flags & AURA_FLAG_EFFECT_MASK;
        int32_t spellId = unit.State().m_auras->m_data[i].m_spellId;
        bool wasActive = oldSpellId && oldActive;
        bool stillActive = oldSpellId == spellId && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_MASK);

        if ((wasActive && !stillActive) || !spellId) {
            if (updateAll) {
                SpellRec spell;

                if (g_spellDB.GetRecord(oldSpellId, &spell)) {
                    Units::RemoveAuraEffect(unit, i, &spell);
                }
            } else {
                Units::OnAuraRemoved(unit, i, oldAuras[i].m_flags >> AURA_HARMFUL_FLAG_SHIFT, &oldAuras[i], oldSpellId);
                changed = true;
            }
        }
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!updated[i]) {
            continue;
        }

        bool hadOld = i < oldCount;
        int32_t oldSpellId = hadOld ? oldAuras[i].m_spellId : 0;
        uint32_t oldActive = hadOld ? oldAuras[i].m_flags & AURA_FLAG_EFFECT_MASK : 0;
        AuraData& aura = unit.State().m_auras->m_data[i];
        int32_t spellId = aura.m_spellId;
        bool same = oldSpellId == spellId && oldActive;

        if (!spellId || !(aura.m_flags & AURA_FLAG_EFFECT_MASK)) {
            continue;
        }

        if (updateAll) {
            SpellRec spell;

            if (g_spellDB.GetRecord(spellId, &spell)) {
                Units::AddAuraEffect(unit, i, &spell);
            }

            if (Units::IsActivePlayer(unit)) {
                CGActionBar::OnAuraChanged(spellId);

                if (CGSpellBook::IsTrackingSpell(spellId)) {
                    CGMinimapFrame::SetTrackingSpell(spellId);
                }
            }
        } else if (!same) {
            Units::OnAuraAdded(unit, i, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT, &aura, spellId);
            changed = true;
        } else if (hadOld) {
            if (oldAuras[i].m_stackCount != aura.m_stackCount) {
                UnitCombatLogAuraDose(unit, &aura, spellId, oldAuras[i].m_stackCount, aura.m_stackCount, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT);
            } else if (oldAuras[i].m_endTime != aura.m_endTime) {
                UnitCombatLogAuraRefreshed(unit, &aura, aura.m_spellId, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT);
            }
        }
    }

    WOWGUID guid = unit->m_obj->m_guid;
    int32_t arenaIndex;
    int32_t arenaOpponent = CGBattlefieldInfo::GetArenaOpponentIndex(guid, &arenaIndex);

    if ((changed && (guid == ClntObjMgrGetActivePlayer() || unit.Fields().unitFieldCharmedby == ClntObjMgrGetActivePlayer() || *Units::GetOwnerGUID(unit) == ClntObjMgrGetActivePlayer() || unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget)) || arenaOpponent) {
        CGSpellBook::UpdateUsable();

        if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || arenaOpponent) {
            SpellRec spell;

            if ((Units::Cast(unit).m_castingSpellId && g_spellDB.GetRecord(Units::Cast(unit).m_castingSpellId, &spell)) || (Units::Cast(unit).m_channelSpellId && g_spellDB.GetRecord(Units::Cast(unit).m_channelSpellId, &spell))) {
                if (spell.m_preventionType == SPELL_PREVENTION_TYPE_SILENCE) {
                    bool notInterruptible = Units::IsCastNotInterruptible(unit);

                    if (notInterruptible != Units::ProcessCastNotInterruptible(unit, &spell)) {
                        Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
                        Script_SendUnitSignal(unit->m_obj->m_guid, Units::IsCastNotInterruptible(unit) ? SCRIPT_EVENT_UNIT_SPELLCAST_NOT_INTERRUPTIBLE : SCRIPT_EVENT_UNIT_SPELLCAST_INTERRUPTIBLE);
                    }
                }
            }
        }
    }

    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_AURA);
}

bool Units::AffectedByAura(Unit unit, int32_t auraType, const SpellRec* spell) {
    SpellRec auraSpell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        const AuraData* aura = &unit.State().m_auras->m_data[i];

        if (!g_spellDB.GetRecord(aura->m_spellId, &auraSpell)) {
            continue;
        }

        for (int32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (auraSpell.m_effectAura[effect] == auraType && ((1 << effect) & aura->m_flags) && SpellRec::IsAffectedBy(spell, &auraSpell, effect)) {
                return true;
            }
        }
    }

    return false;
}

bool Units::HasDispellableAura(Unit unit, int32_t dispelType, int32_t harmful, bool mechanic, bool steal) {
    uint32_t mask = 0;

    if (!mechanic) {
        SpellDispelTypeRec* rec = g_spellDispelTypeDB.GetRecord(dispelType);
        mask = rec && rec->m_mask ? rec->m_mask : 1 << dispelType;
    }

    bool charmed = false;

    if (unit.Fields().unitFieldCharmedby && !unit->m_obj->m_guid.IsVehicle()) {
        if (!harmful) {
            return false;
        }

        if (harmful == 1) {
            harmful = 0;
            charmed = true;
        }
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        uint32_t count = Units::GetAuraCount(unit);
        AuraData* aura = i < count ? &unit.State().m_auras->m_data[i] : nullptr;

        if (harmful == 1 && (aura->m_flags & AURA_FLAG_HARMFUL)) {
            continue;
        }

        SpellRec spell;

        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell) || (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            continue;
        }

        bool area = false;

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if ((aura->m_flags & (1 << j)) && Spell_IsAreaAuraEffect(spell.m_effect[j])) {
                area = true;
                break;
            }
        }

        if (area) {
            continue;
        }

        if (charmed) {
            bool charm = false;

            if ((spell.m_effect[0] == SPELL_AURA_MOD_CHARM || spell.m_effect[0] == SPELL_AURA_AOE_CHARM || spell.m_effect[0] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_0)) {
                charm = true;
            }

            if ((spell.m_effect[1] == SPELL_AURA_MOD_CHARM || spell.m_effect[1] == SPELL_AURA_AOE_CHARM || spell.m_effect[1] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_1)) {
                charm = true;
            }

            if ((spell.m_effect[2] == SPELL_AURA_MOD_CHARM || spell.m_effect[2] == SPELL_AURA_AOE_CHARM || spell.m_effect[2] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_2)) {
                charm = true;
            }

            if (!charm) {
                continue;
            }
        }

        if (steal && ((spell.m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) || (spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_CANNOT_BE_STOLEN))) {
            continue;
        }

        if (mechanic) {
            if (spell.m_mechanic == dispelType) {
                return true;
            }

            int32_t effects = 0;

            if (spell.m_effect[0] && spell.m_effectMechanic[0] == dispelType) {
                effects = 1;
            }

            if (spell.m_effect[1] && spell.m_effectMechanic[1] == dispelType) {
                effects |= 2;
            }

            if (spell.m_effect[2] && spell.m_effectMechanic[2] == dispelType) {
                effects |= 4;
            }

            if (effects) {
                return true;
            }
        } else if ((1 << spell.m_dispelType) & mask) {
            return true;
        }
    }

    return false;
}

void Units::InsertSortedAura(Unit unit, uint32_t sortedAurasIndex, uint32_t auraSlot, int32_t sortedAurasSlot) {
    STORM_ASSERT(auraSlot < Units::GetAuraCount(unit));
    STORM_ASSERT(static_cast<uint32_t>(sortedAurasSlot) < unit.State().m_auras->m_sorted[sortedAurasIndex].Count());

    AuraData* aura = auraSlot < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[auraSlot] : nullptr;
    WOWGUID player = ClntObjMgrGetActivePlayer();
    TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[sortedAurasIndex];

    if (sortedAurasSlot) {
        if (CGSpellBook::IsAuraCaster(player, &aura->m_creator)) {
            int32_t i = sortedAurasSlot - 1;

            for (; i >= 0; i--) {
                uint32_t otherIndex = sorted[i].m_auraIndex;
                AuraData* other = otherIndex < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[otherIndex] : nullptr;

                if (CGSpellBook::IsAuraCaster(player, &other->m_creator)) {
                    break;
                }

                sorted[i + 1] = sorted[i];
            }

            sortedAurasSlot = i + 1;
        } else if (CGSpellBook::CanApplyAura(aura)) {
            int32_t i = sortedAurasSlot - 1;

            for (; i >= 0; i--) {
                AuraData* other = Units::GetAura(unit, sorted[i].m_auraIndex);

                if (CGSpellBook::IsAuraCaster(player, &other->m_creator) || CGSpellBook::CanApplyAura(other)) {
                    break;
                }

                sorted[i + 1] = sorted[i];
            }

            sortedAurasSlot = i + 1;
        }
    }

    sorted[sortedAurasSlot].m_auraIndex = auraSlot;
    sorted[sortedAurasSlot].m_spellId = aura->m_spellId;
}

void Units::SortAuras(Unit unit) {
    if (!unit.State().m_auras) {
        // No slot, nothing to sort.
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
        return;
    }

    for (uint32_t list = 0; list < 2; list++) {
        TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[list];
        uint32_t i = 0;

        while (i < Units::GetAuraCount(unit) && sorted[i].m_spellId) {
            AuraData& aura = unit.State().m_auras->m_data[sorted[i].m_auraIndex];

            if (aura.m_spellId == sorted[i].m_spellId && (aura.m_flags & AURA_FLAG_EFFECT_MASK)) {
                i++;
                continue;
            }

            uint32_t last = Units::GetAuraCount(unit) - 1;

            if (i < last) {
                memcpy(&sorted[i], &sorted[i + 1], sizeof(SortedAuraInfo) * (last - i));
            }

            sorted[last].m_auraIndex = 256;
            sorted[last].m_spellId = 0;
        }
    }

    SpellRec spell;

    for (uint32_t index = Units::GetAuraCount(unit); index; ) {
        index--;

        AuraData* aura = index < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[index] : nullptr;

        if (!aura->m_spellId || !(aura->m_flags & AURA_FLAG_EFFECT_MASK) || !g_spellDB.GetRecord(aura->m_spellId, &spell)) {
            continue;
        }

        if (!CGSpellBook::CanShowAura(&spell, &aura->m_creator, (unit.State().m_auras->m_data[index].m_flags & AURA_FLAG_SELF_CAST) != 0)) {
            continue;
        }

        for (uint32_t j = 0; j < Units::GetAuraCount(unit); j++) {
            if (unit.State().m_auras->m_sorted[0][j].m_spellId <= 0) {
                Units::InsertSortedAura(unit, 0, index, j);
                break;
            }

            if (unit.State().m_auras->m_sorted[0][j].m_spellId == aura->m_spellId && unit.State().m_auras->m_sorted[0][j].m_auraIndex == index) {
                break;
            }
        }

        if ((!(aura->m_flags & AURA_FLAG_HARMFUL) && CGSpellBook::FindRaidBuff(aura->m_spellId)) || ((aura->m_flags & AURA_FLAG_HARMFUL) && CGSpellBook::FindRaidDispel(spell.m_dispelType))) {
            for (uint32_t j = 0; j < Units::GetAuraCount(unit); j++) {
                if (unit.State().m_auras->m_sorted[1][j].m_spellId <= 0) {
                    Units::InsertSortedAura(unit, 1, index, j);
                    break;
                }

                if (unit.State().m_auras->m_sorted[1][j].m_spellId == aura->m_spellId && unit.State().m_auras->m_sorted[1][j].m_auraIndex == index) {
                    break;
                }
            }
        }
    }

    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
}

uint32_t Units::GetSortedAuraSlot(Unit unit, int32_t index, const char* name, const char* rank, uint32_t filter) {
    if (index < 0 && !name) {
        return 0xFFFFFFFF;
    }

    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID)) {
        Units::SortAuras(unit);
    }

    WOWGUID player = ClntObjMgrGetActivePlayer();
    bool helpful = filter & BUFF_FILTER_HELPFUL;
    bool playerOnly = (filter & BUFF_FILTER_PLAYER) != 0;
    int32_t found = 0;

    if (!Units::GetAuraCount(unit)) {
        return 0xFFFFFFFF;
    }

    TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[(filter & BUFF_FILTER_RAID) != 0];

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        uint32_t auraIndex = sorted[i].m_auraIndex;
        AuraData* aura = auraIndex < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[auraIndex] : nullptr;

        if (!aura || !aura->m_spellId || helpful != !(aura->m_flags & AURA_FLAG_HARMFUL)) {
            continue;
        }

        if (playerOnly && !CGSpellBook::IsAuraCaster(player, &aura->m_creator)) {
            continue;
        }

        if ((aura->m_flags & AURA_FLAG_CANCELABLE) ? (filter & BUFF_FILTER_NOT_CANCELABLE) : (filter & BUFF_FILTER_CANCELABLE)) {
            continue;
        }

        if (index >= 0) {
            if (index == found) {
                return auraIndex;
            }

            found++;
            continue;
        }

        SpellRec spell;

        if (g_spellDB.GetRecord(Units::GetAuraSpellId(unit, auraIndex), &spell) && !SStrCmpUTF8I(name, spell.m_name_lang, STORM_MAX_STR) && (!rank || !SStrCmpUTF8I(rank, spell.m_nameSubtext_lang, STORM_MAX_STR))) {
            return auraIndex;
        }
    }

    return 0xFFFFFFFF;
}

void Units::ReleaseAurasBySpell(Unit unit, int32_t spellId) {
    CEffect* effect = Units::Effects(unit).m_auraEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == static_cast<uint32_t>(spellId)) {
            unit->m_fade->m_skipMountAlpha = effect->m_kitRec && (effect->m_kitRec->m_flags & SpellVisualKitRec::KIT_FLAGS::SKIP_MOUNT_ALPHA);
            effect->Release();
        }

        effect = next;
    }
}

void Units::OnAuraRemoved(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId) {
    SpellRec spell;
    memset(&spell, 0, sizeof(spell));
    g_spellDB.GetRecord(spellId, &spell);
    Units::RemoveAuraEffect(unit, index, &spell);

    if (Units::IsActivePlayer(unit)) {
        CGActionBar::OnAuraChanged(spellId);

        if (CGSpellBook::IsTrackingSpell(spellId)) {
            CGMinimapFrame::SetTrackingSpell(0);
        }

        if (CGSpellBook::IsShapeshiftSpell(spellId) && !SpellRec::HasAura(&spell, SPELL_AURA_MOD_SHAPESHIFT)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
        }
    }

    UnitCombatLogAuraAddedOrRemoved(unit, aura, &spell, harmful, 0);
}

void Units::OnAuraAdded(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId) {
    SpellRec spell;
    memset(&spell, 0, sizeof(spell));
    g_spellDB.GetRecord(spellId, &spell);
    Units::AddAuraEffect(unit, index, &spell);
    UnitCombatLogAuraAddedOrRemoved(unit, aura, &spell, harmful, 1);

    if (Units::IsActivePlayer(unit)) {
        CGActionBar::OnAuraChanged(spellId);

        if (spellId != CGMinimapFrame::s_trackingSpell && CGSpellBook::IsTrackingSpell(spellId)) {
            CGMinimapFrame::SetTrackingSpell(spellId);
        }

        if (CGSpellBook::IsShapeshiftSpell(spellId) && !SpellRec::HasAura(&spell, SPELL_AURA_MOD_SHAPESHIFT)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
        }
    }
}

void Units::AuraVisionUpdated(Unit unit, uint8_t vision) {
    bool changed = false;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        int32_t requiredAuraVisionBitmask = static_cast<int32_t>(GetRequiredAuraVisionBitmask(&spell));
        STORM_ASSERT((requiredAuraVisionBitmask >= 0) && (requiredAuraVisionBitmask <= 0xFF));

        if (!(static_cast<uint8_t>(requiredAuraVisionBitmask) & vision)) {
            continue;
        }

        Player player = ClntObjMgrGetActivePlayerObj();

        STORM_ASSERT(player);

        if (static_cast<uint8_t>(requiredAuraVisionBitmask) & player.PlayerData().m_auraVision) {
            Units::AddAuraEffect(unit, i, &spell);
        } else {
            Units::RemoveAuraEffect(unit, i, &spell);
        }

        changed = true;
    }

    if (changed) {
        Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_AURA);
    }
}

void Units::ScanAuraSpellsOnDisplayUpdate(Unit unit) {
    SpellRec spell;

    for (uint32_t i = Units::GetAuraCount(unit); i; ) {
        i--;

        int32_t spellId = unit.State().m_auras->m_data[i].m_spellId;

        if (spellId && g_spellDB.GetRecord(spellId, &spell)) {
            Units::AddAuraEffect(unit, i, &spell);
        }
    }
}

void Units::AddAuraEffect(Unit unit, uint32_t index, const SpellRec* spell) {
    uint32_t count = Units::GetAuraCount(unit);

    if (index >= count) {
        return;
    }

    int32_t spellId = unit.State().m_auras->m_data[index].m_spellId;
    bool hasSpell = spell != nullptr;

    if (unit.State().m_auras->m_handItemSpellIds[index]) {
        if (!hasSpell) {
            goto store;
        }

        if (unit.State().m_auras->m_handItemSpellIds[index] == static_cast<uint32_t>(spell->m_ID)) {
            return;
        }

        SpellRec current;

        if (g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[index], &current) && current.m_spellPriority > spell->m_spellPriority) {
            return;
        }
    }

    if (hasSpell) {
        uint32_t mask = GetRequiredAuraVisionBitmask(spell);

        if (mask) {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (!player || !(static_cast<uint8_t>(mask) & player.PlayerData().m_auraVision)) {
                return;
            }
        }
    }

store:
    unit.State().m_auras->m_handItemSpellIds[index] = spellId;

    if (!hasSpell) {
        return;
    }

    const int32_t* visualIds = spell->m_spellVisualID;

    if (!visualIds) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            switch (spell->m_effectAura[i]) {
                case SPELL_AURA_FAR_SIGHT:
                    CGWorldFrame::GetActiveCamera()->SetTelescope(spell->m_effectMiscValue[i]);
                    break;

                case SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS:
                    EnumVisibleForAuraEffect(spell, spell->m_effectMiscValue[i], spell->m_effectMiscValueB[i]);
                    break;

                case SPELL_AURA_SCREEN_EFFECT:
                    CGWorldFrame::UpdateScreenEffect();
                    break;

                case SPELL_AURA_ABILITY_IGNORE_AURASTATE:
                case SPELL_AURA_MOD_IGNORE_SHAPESHIFT:
                    CGSpellBook::UpdateUsable();
                    break;

                case SPELL_AURA_X_RAY:
                    Players::UpdateXRayVision(spell);
                    break;

                default:
                    break;
            }
        }
    }

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell->m_effectAura[i] == SPELL_AURA_MOUNTED) {
            CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_MOUNT);

            if (visualIds[0]) {
                SpellVisualRec* visual = g_spellVisualDB.GetRecord(visualIds[0]);
                SpellVisualKitRec* kit = visual ? g_spellVisualKitDB.GetRecord(visual->m_stateKit) : nullptr;

                if (kit && kit->m_animID >= 0) {
                    Units::SetMountAnimBehaviorId(unit, kit->m_animID);
                }
            }
        } else if (spell->m_effectAura[i] == SPELL_AURA_INITIALIZE_IMAGES) {
            WOWGUID guid = unit->m_obj->m_guid;
            CGGameUI::UnitNameUpdate(guid);
        }
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (Units::GetControllingPlayer(unit) == player || Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell->m_effectAura[i] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                int32_t period = spell->m_effectAuraPeriod[i];
                Spell_C_ModifySpellValue(spell, period, SPELLMOD_ACTIVATION_TIME);
                Spell_C_AddPeriodicClientTrigger(unit->m_obj->m_guid, spell->m_ID, spell->m_effectTriggerSpell[i], period);
            }
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (!visual) {
        NewerVisuals::AuraStart(unit, spell, unit.State().m_auras->m_data[index].m_creator);
        return;
    }

    if (visual->m_hasMissile) {
        for (CMissile* missile = Units::Effects(unit).m_missileList; missile; missile = missile->m_next) {
            if (missile->m_spellID == static_cast<uint32_t>(spellId)) {
                return;
            }
        }
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

    if (!kit) {
        return;
    }

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        if (kit->m_charProc[i] == SPELL_VISUAL_CHAR_PROC_FREEZE_ANIMATION && !unit->m_worldModel->IsLoaded(0, 0)) {
            unit.State().m_spells.m_pendingModelAuraSpellId = spell->m_ID;
            goto handItems;
        }
    }

    {
        PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_STATE);
        data.m_someGUID = unit.State().m_auras->m_data[index].m_creator;
        unit->PlaySpellVisualKit(data);
    }

handItems:
    if (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS) {
        Units::ShowHandItemSpellEffects(unit, TRUE, TRUE);
    }
}

void Units::RemoveAuraEffect(Unit unit, uint32_t index, const SpellRec* spell) {
    uint32_t count = Units::GetAuraCount(unit);

    if (index >= count) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            switch (spell->m_effectAura[i]) {
                case SPELL_AURA_FAR_SIGHT:
                    CGWorldFrame::GetActiveCamera()->SetTelescope(0);
                    break;

                case SPELL_AURA_MOUNTED: {
                    CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_MOUNT);

                    if (spell->m_spellVisualID[0]) {
                        SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell->m_spellVisualID[0]);

                        if (visual) {
                            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

                            if (kit && kit->m_animID >= 0 && Units::Mount(unit).m_animBehaviorId == kit->m_animID) {
                                Units::SetMountAnimBehaviorId(unit, ANIM_MOUNT);
                            }
                        }
                    }

                    break;
                }

                case SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS:
                    EnumVisibleForAuraEffect(spell, 0, 0);
                    break;

                case SPELL_AURA_SCREEN_EFFECT:
                    CGWorldFrame::UpdateScreenEffect();
                    break;

                case SPELL_AURA_ABILITY_IGNORE_AURASTATE:
                case SPELL_AURA_MOD_IGNORE_SHAPESHIFT:
                    CGSpellBook::UpdateUsable();
                    break;

                case SPELL_AURA_X_RAY:
                    Players::UpdateXRayVision(spell);
                    break;

                case SPELL_AURA_OPEN_STABLE:
                    CGStableInfo::CloseStables(true);
                    break;

                default:
                    break;
            }
        }
    }

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell->m_effectAura[i] == SPELL_AURA_INITIALIZE_IMAGES) {
            WOWGUID guid = unit->m_obj->m_guid;
            CGGameUI::UnitNameUpdate(guid);
        }
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (Units::GetControllingPlayer(unit) == player || Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell->m_effectAura[i] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                Spell_C_RemovePeriodicClientTrigger(unit->m_obj->m_guid, spell->m_ID);
            }
        }
    }

    if (!unit.State().m_auras->m_handItemSpellIds[index]) {
        return;
    }

    Units::ReleaseAurasBySpell(unit, unit.State().m_auras->m_handItemSpellIds[index]);

    float alpha = unit->GetBaseAlpha();
    uint32_t time = 1000;

    if (Units::Effects(unit).m_auraEffects) {
        alpha *= Units::Effects(unit).m_auraEffects->m_alpha;

        if (Units::Effects(unit).m_auraEffects->m_fadeTime) {
            time = Units::Effects(unit).m_auraEffects->m_fadeTime;
        }
    }

    unit->DoFade(alpha, time);

    uint32_t auraSpellId = unit.State().m_auras->m_handItemSpellIds[index];

    for (CEffect* effect = Units::Effects(unit).m_procEffects; effect; ) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == auraSpellId) {
            effect->Release();
        }

        effect = next;
    }

    // What a newer visual shows ends below, by its own rule: on this unit, the spell may also show what another one
    // still channels on it.
    if (!NewerVisuals::Of(spell)) {
        unit->ClearSpellEffect(unit.State().m_auras->m_handItemSpellIds[index], 1);
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (visual) {
        SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateDoneKit);

        if (kit) {
            PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_STATE_DONE);
            unit->PlaySpellVisualKit(data);
        }
    } else {
        bool last = true;

        for (uint32_t i = 0; i < count; i++) {
            last = last && (i == index || unit.State().m_auras->m_handItemSpellIds[i] != auraSpellId);
        }

        NewerVisuals::AuraEnd(unit, spell, unit.State().m_auras->m_data[index].m_creator, last);
    }

    unit.State().m_auras->m_handItemSpellIds[index] = 0;
}
