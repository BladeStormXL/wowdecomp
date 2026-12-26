#include "game/entities/units/UnitThreats.h"
#include <cstdint>
#include <new>
#include <vector>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/console/ConsoleVar.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"

UnitThreatHeap* Units::s_unitThreatPool;

UnitThreat* UnitThreatHeap::New() {
    uint32_t memHandle;
    void* memory = nullptr;

    if (!ObjectAlloc(this->m_heapId, &memHandle, &memory, false)) {
        return nullptr;
    }

    UnitThreat* threat = memory ? new (memory) UnitThreat : nullptr;
    threat->m_memHandle = memHandle;

    return threat;
}

// The threat list of a unit and whom it attacks are in a box that exists only while one of them holds something.
// A unit without box answers as one with an empty list that attacks nobody. The entity of the unit owns the box when
// there is one; a unit without entity frees it itself.
UnitThreat* Units::FindThreat(Unit unit, const WOWGUID& guid) {
    return unit.State().m_threats ? unit.State().m_threats->m_list.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid)) : nullptr;
}

UnitThreats& Units::MakeThreats(Unit unit) {
    if (!unit.State().m_threats) {
        unit.State().m_threats = new UnitThreats();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_THREAT, unit.State().m_threats);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_threats;
}

void Units::ReleaseThreatsIfEmpty(Unit unit) {
    if (!unit.State().m_threats || unit.State().m_threats->m_highest || unit.State().m_threats->m_list.m_fulllist.Head()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_THREAT);
    } else {
        delete unit.State().m_threats;
    }

    unit.State().m_threats = nullptr;
}

bool Units::CalculateThreat(Unit unit, const WOWGUID& guid, uint8_t* status, uint8_t* rawPercent, float* percent, int32_t* threat) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (!Units::GetHighestThreatGuid(unit) || !entry) {
        if (status) {
            *status = entry ? UnitThreat::THREAT_STATUS_LOW : UnitThreat::THREAT_STATUS_NONE;
        }

        if (rawPercent) {
            *rawPercent = 0;
        }

        if (percent) {
            *percent = 0.0f;
        }

        if (threat) {
            *threat = 0;
        }

        return false;
    }

    if (status) {
        *status = entry->m_status;
    }

    if (rawPercent) {
        *rawPercent = entry->m_percent;
    }

    if (percent) {
        if (guid == Units::GetHighestThreatGuid(unit)) {
            *percent = 100.0f;
        } else {
            Unit other = Unit::Find(guid);
            float range;

            if (other && (range = Units::GetMeleeRange(unit, other), range * range >= Units::GetDistanceToPos(unit, other->GetPosition()))) {
                *percent = entry->m_percent * 0.90909088f;
            } else {
                *percent = entry->m_percent * 0.76923078f;
            }
        }
    }

    if (threat) {
        *threat = entry->m_threat;
    }

    return true;
}

void Units::ClearThreatList(Unit unit) {
    UnitThreats* threats = unit.State().m_threats;

    if (!threats || !threats->m_list.m_fulllist.Head()) {
        return;
    }

    UnitThreat* entry;

    while ((entry = threats->m_list.m_fulllist.Head())) {
        WOWGUID target = entry->m_key.m_guid;
        Script_SendUniqueSignal(target, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
        CGGameUI::ThreatMapRemove(unit->m_obj->m_guid, target);
        threats->m_list.Unlink(entry);
        UnitThreatHeap* heap = Units::s_unitThreatPool;
        entry->~UnitThreat();
        ObjectFree(heap->m_heapId, entry->m_memHandle);
    }

    threats->m_highest = WOWGUID();
    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);
    CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
}

void Units::AddWorldThreatUpdateText(Unit unit, int32_t oldStatus, int32_t newStatus) {
    if (!CGGameUI::m_threatWarningEnabled || !g_threatWorldTextCVar->m_intValue) {
        return;
    }

    if ((oldStatus == UnitThreat::THREAT_STATUS_HIGH && newStatus == UnitThreat::THREAT_STATUS_LOW) || (oldStatus == UnitThreat::THREAT_STATUS_TANKING_INSECURE && newStatus == UnitThreat::THREAT_STATUS_TANKING_SECURE)) {
        return;
    }

    char token[32];
    SStrPrintf(token, sizeof(token), "COMBAT_THREAT_%s_%d", newStatus > oldStatus ? "INCREASE" : "DECREASE", newStatus);
    const char* text = FrameScript_GetText(token, -1, GENDER_NOT_APPLICABLE);

    if (*text) {
        PlayerNameDeleteText(unit->m_nameDesc, WT_THREAT);
        PlayerNameCreateText(unit->m_nameDesc, WT_THREAT, text, nullptr, nullptr);
    }
}

UnitThreat* Units::CreateThreatEntry(Unit unit, const WOWGUID& guid) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (entry) {
        return entry;
    }

    entry = Units::s_unitThreatPool->New();
    entry->m_status = UnitThreat::THREAT_STATUS_LOW;
    entry->m_percent = 0xFF;
    entry->m_threat = 0;
    Units::MakeThreats(unit).m_list.Insert(entry, guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (guid == ClntObjMgrGetActivePlayer()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
    }

    CGGameUI::ThreatMapAdd(unit->m_obj->m_guid, guid);
    return entry;
}

bool Units::UpdateThreatEntry(Unit unit, UnitThreat* entry, int32_t highestThreat, bool activePlayer) {
    bool changed = false;
    uint8_t percent;

    if (!highestThreat) {
        percent = 100;
    } else if (entry->m_threat <= 0) {
        percent = 0;
    } else {
        int64_t scaled = 100ll * entry->m_threat / highestThreat;
        percent = scaled >= 250 ? 250 : static_cast<uint8_t>(scaled);
    }

    if (percent == entry->m_percent) {
        return changed;
    }

    entry->m_percent = percent;
    uint8_t status = percent < 100 ? UnitThreat::THREAT_STATUS_LOW : UnitThreat::THREAT_STATUS_HIGH;

    if (status != entry->m_status) {
        if (activePlayer) {
            if (s_cvThreatPlaySounds->m_intValue && status == UnitThreat::THREAT_STATUS_HIGH && entry->m_status == UnitThreat::THREAT_STATUS_LOW) {
                SI2::PlayUISound(SOUND_ENTRY_ID_AGGRO_ENTER_WARNING_STATE);
            }

            if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY)) {
                Units::AddWorldThreatUpdateText(unit, entry->m_status, status);
            }
        }

        entry->m_status = status;
        Script_SendUniqueSignal(entry->m_key.m_guid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
        changed = true;
    }

    if (activePlayer) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }

    return changed;
}

void Units::UpdateThreatStatus(Unit unit) {
    // An entry was found: the unit has its box, and nothing below takes it away.
    const WOWGUID highestGuid = Units::GetHighestThreatGuid(unit);
    UnitThreat* highest = Units::FindThreat(unit, highestGuid);

    if (!highest) {
        return;
    }

    uint8_t status = UnitThreat::THREAT_STATUS_TANKING_SECURE;

    for (UnitThreat* entry = unit.State().m_threats->m_list.m_fulllist.Head(); entry; entry = unit.State().m_threats->m_list.m_fulllist.Next(entry)) {
        if (entry->m_key.m_guid != highestGuid && entry->m_status == UnitThreat::THREAT_STATUS_HIGH) {
            status = UnitThreat::THREAT_STATUS_TANKING_INSECURE;
        }
    }

    if (status != highest->m_status) {
        if (highestGuid == ClntObjMgrGetActivePlayer() && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY)) {
            Units::AddWorldThreatUpdateText(unit, highest->m_status, status);

            if (s_cvThreatPlaySounds->m_intValue) {
                SI2::PlayUISound(SOUND_ENTRY_ID_AGGRO_PULLED_AGGRO);
            }
        }

        highest->m_status = status;
        Script_SendUniqueSignal(highestGuid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
    }

    if (highestGuid == ClntObjMgrGetActivePlayer()) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }
}

void Units::UpdateThreat(Unit unit, CDataStore* msg, bool highest) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();
    bool highestInList = highest;

    if (highest) {
        SmartGUID highestGuid;
        *msg >> highestGuid;

        // Nobody named for a unit that has no list: nothing to write, and no box to make for it.
        if (highestGuid || unit.State().m_threats) {
            Units::MakeThreats(unit).m_highest = highestGuid;
        }

        if (highestGuid) {
            Units::CreateThreatEntry(unit, Units::GetHighestThreatGuid(unit));
        }
    }

    // An entry takes at least 5 bytes of the packet: a count the packet cannot hold stops at what it holds.
    uint32_t count = msg->clampCount(msg->read<uint32_t>(), 5);
    std::vector<UnitThreat*> entries(count);

    for (uint32_t i = 0; i < count; i++) {
        SmartGUID guid;
        *msg >> guid;
        uint32_t threat;
        msg->Get(threat);
        WOWGUID target = guid;
        UnitThreat* entry = Units::CreateThreatEntry(unit, target);
        STORM_ASSERT(entry);
        entry->m_threat = threat;

        if (guid == Units::GetHighestThreatGuid(unit)) {
            highestInList = true;
        }

        entries[i] = entry;
    }

    bool changed = false;
    const WOWGUID highestGuid = Units::GetHighestThreatGuid(unit);
    UnitThreat* top = Units::FindThreat(unit, highestGuid);

    if (highestGuid && top) {
        int32_t highestThreat = top->m_threat;

        if (highestInList) {
            for (UnitThreat* entry = unit.State().m_threats->m_list.m_fulllist.Head(); entry; entry = unit.State().m_threats->m_list.m_fulllist.Next(entry)) {
                if (entry->m_key.m_guid != highestGuid && Units::UpdateThreatEntry(unit, entry, highestThreat, entry->m_key.m_guid == activePlayer)) {
                    changed = true;
                }
            }
        } else {
            for (uint32_t i = 0; i < count; i++) {
                UnitThreat* entry = entries[i];

                if (entry->m_key.m_guid != highestGuid && Units::UpdateThreatEntry(unit, entry, highestThreat, entry->m_key.m_guid == activePlayer)) {
                    changed = true;
                }
            }
        }
    }

    if (highest || changed) {
        Units::UpdateThreatStatus(unit);
    }

    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);
}

void Units::RemoveThreat(Unit unit, const WOWGUID& guid) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (!entry) {
        return;
    }

    bool update = false;

    if (guid == unit.State().m_threats->m_highest) {
        unit.State().m_threats->m_highest = WOWGUID();
    } else if (entry->m_status > UnitThreat::THREAT_STATUS_LOW) {
        update = true;
    }

    CGGameUI::ThreatMapRemove(unit->m_obj->m_guid, guid);
    unit.State().m_threats->m_list.Unlink(entry);
    UnitThreatHeap* heap = Units::s_unitThreatPool;
    entry->~UnitThreat();
    ObjectFree(heap->m_heapId, entry->m_memHandle);
    Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);

    if (update) {
        Units::UpdateThreatStatus(unit);
    }

    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);

    if (guid == ClntObjMgrGetActivePlayer()) {
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }
}

BOOL Packet_ThreatUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateThreat(unit, msg, msgId == SMSG_HIGHEST_THREAT_UPDATE);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

BOOL Packet_SMSG_THREAT_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        *msg >> guid;
        WOWGUID target = guid;
        Units::RemoveThreat(unit, target);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

BOOL Packet_SMSG_THREAT_CLEAR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ClearThreatList(unit);
    }

    return TRUE;
}
