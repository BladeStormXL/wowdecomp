#include "game/ui/unit-frames/InstanceEncounter_C.h"
#include <cstdlib>
#include <cstring>
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/TimeManager.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"

TSFixedArray<ENCOUNTER_UNIT> CGInstanceEncounter_C::m_units;

TSList<ENCOUNTER_TIMER> CGInstanceEncounter_C::m_timers;

TSList<ENCOUNTER_OBJECTIVE> CGInstanceEncounter_C::m_objectives;

bool ENCOUNTER_UNIT::operator<(const ENCOUNTER_UNIT& other) const {
    if (!this->m_guid.m_guid) {
        return false;
    }

    if (!other.m_guid.m_guid) {
        return true;
    }

    if (this->m_priority == other.m_priority) {
        return this->m_index - other.m_index < 0;
    }

    return this->m_priority - other.m_priority < 0;
}

int32_t ENCOUNTER_UNIT::Compare(const void* a, const void* b) {
    const ENCOUNTER_UNIT* unitA = static_cast<const ENCOUNTER_UNIT*>(a);
    const ENCOUNTER_UNIT* unitB = static_cast<const ENCOUNTER_UNIT*>(b);

    if (unitA->m_guid == unitB->m_guid) {
        return 0;
    }

    return *unitA < *unitB ? -1 : 1;
}

static ENCOUNTER_UNIT* FindUnit(const WOWGUID& guid) {
    for (uint32_t i = 0; i < CGInstanceEncounter_C::m_units.Count(); i++) {
        if (CGInstanceEncounter_C::m_units.m_data[i].m_guid == guid) {
            return &CGInstanceEncounter_C::m_units.m_data[i];
        }
    }

    return nullptr;
}

WOWGUID CGInstanceEncounter_C::GetBoss(uint32_t index) {
    if (static_cast<int32_t>(index) < 0 || static_cast<int32_t>(index) >= static_cast<int32_t>(CGInstanceEncounter_C::m_units.Count())) {
        return WOWGUID{ 0 };
    }

    return CGInstanceEncounter_C::m_units.m_data[index].m_guid;
}

uint32_t CGInstanceEncounter_C::GetNumBossSlots() {
    return CGInstanceEncounter_C::m_units.Count();
}

static void SortUnits() {
    if (!CGInstanceEncounter_C::m_units.Count()) {
        return;
    }

    qsort(CGInstanceEncounter_C::m_units.m_data, CGInstanceEncounter_C::m_units.Count(), sizeof(ENCOUNTER_UNIT), ENCOUNTER_UNIT::Compare);

    for (uint32_t i = 0; i < 16; i++) {
        if (CGInstanceEncounter_C::m_units.m_data[i].m_guid.m_guid) {
            CGInstanceEncounter_C::m_units.m_data[i].m_index = static_cast<uint8_t>(i);
        }
    }
}

void CGInstanceEncounter_C::EngageUnit(const WOWGUID& guid, uint8_t priority) {
    if (FindUnit(guid)) {
        return;
    }

    if (CGInstanceEncounter_C::m_units.Count() < 16) {
        CGInstanceEncounter_C::m_units.SetCount(16);
        memset(CGInstanceEncounter_C::m_units.m_data, 0, sizeof(ENCOUNTER_UNIT) * 16);
    }

    for (uint32_t i = 0; i < CGInstanceEncounter_C::m_units.Count(); i++) {
        if (!CGInstanceEncounter_C::m_units.m_data[i].m_guid.m_guid) {
            CGInstanceEncounter_C::m_units.m_data[i].m_guid = guid;
            CGInstanceEncounter_C::m_units.m_data[i].m_priority = priority;
            CGInstanceEncounter_C::m_units.m_data[i].m_index = static_cast<uint8_t>(i);
            break;
        }
    }

    SortUnits();
    FrameScript_SignalEvent(SCRIPT_EVENT_INSTANCE_ENCOUNTER_ENGAGE_UNIT, nullptr);
}

void CGInstanceEncounter_C::DisengageUnit(const WOWGUID& guid) {
    if (!FindUnit(guid)) {
        return;
    }

    for (uint32_t i = 0; i < CGInstanceEncounter_C::m_units.Count(); i++) {
        if (CGInstanceEncounter_C::m_units.m_data[i].m_guid == guid) {
            CGInstanceEncounter_C::m_units.m_data[i].m_guid = WOWGUID{ 0 };
            CGInstanceEncounter_C::m_units.m_data[i].m_priority = 0;
            CGInstanceEncounter_C::m_units.m_data[i].m_index = 0;
            break;
        }
    }

    SortUnits();
    FrameScript_SignalEvent(SCRIPT_EVENT_INSTANCE_ENCOUNTER_ENGAGE_UNIT, nullptr);

    if (!CGInstanceEncounter_C::m_units.m_data[0].m_guid.m_guid) {
        CGInstanceEncounter_C::m_units.Clear();
    }
}

static void OnUnitMessage(int32_t type, WOWGUID guid, uint8_t priority) {
    if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ENGAGE_UNIT) {
        CGInstanceEncounter_C::EngageUnit(guid, priority);
    } else if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_DISENGAGE_UNIT) {
        CGInstanceEncounter_C::DisengageUnit(guid);
    } else if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_UNIT_PRIORITY) {
        ENCOUNTER_UNIT* unit = FindUnit(guid);

        if (unit) {
            unit->m_priority = priority;
            SortUnits();
            FrameScript_SignalEvent(SCRIPT_EVENT_INSTANCE_ENCOUNTER_ENGAGE_UNIT, nullptr);
        }
    }
}

void CGInstanceEncounter_C::LeaveWorld() {
    if (CGGameUI::m_currentlyReloadingUI) {
        return;
    }

    ClientServices::ClearMessageHandler(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT);
    CGInstanceEncounter_C::m_units.Clear();
    CGInstanceEncounter_C::m_timers.Clear();
}

void CGInstanceEncounter_C::ClearExpiredTimers() {
    if (!CGInstanceEncounter_C::m_timers.Head()) {
        return;
    }

    uint32_t now = OsGetAsyncTimeMs();
    ENCOUNTER_TIMER* timer = CGInstanceEncounter_C::m_timers.Head();

    while (timer) {
        if (static_cast<int32_t>(now - timer->m_expireTime) < 0) {
            timer = CGInstanceEncounter_C::m_timers.Next(timer);
        } else {
            timer = CGInstanceEncounter_C::m_timers.DeleteNode(timer);
        }
    }
}

void CGInstanceEncounter_C::AddTimer(uint32_t duration) {
    CGInstanceEncounter_C::ClearExpiredTimers();
    ENCOUNTER_TIMER* timer = CGInstanceEncounter_C::m_timers.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    timer->m_expireTime = duration + OsGetAsyncTimeMs();
}

void CGInstanceEncounter_C::EnableObjective(int32_t id) {
    for (ENCOUNTER_OBJECTIVE* objective = CGInstanceEncounter_C::m_objectives.Head(); objective; objective = CGInstanceEncounter_C::m_objectives.Next(objective)) {
        if (objective->m_id == id) {
            return;
        }
    }

    ENCOUNTER_OBJECTIVE* objective = CGInstanceEncounter_C::m_objectives.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    objective->m_id = static_cast<uint8_t>(id);
    objective->m_progress = 0;
}

static void UpdateObjective(int32_t id, int32_t delta) {
    for (ENCOUNTER_OBJECTIVE* objective = CGInstanceEncounter_C::m_objectives.Head(); objective; objective = CGInstanceEncounter_C::m_objectives.Next(objective)) {
        if (objective->m_id == id) {
            objective->m_progress += delta;
            return;
        }
    }
}

void CGInstanceEncounter_C::DisableObjective(int32_t id) {
    for (ENCOUNTER_OBJECTIVE* objective = CGInstanceEncounter_C::m_objectives.Head(); objective; objective = CGInstanceEncounter_C::m_objectives.Next(objective)) {
        if (objective->m_id == id) {
            CGInstanceEncounter_C::m_objectives.DeleteNode(objective);
            return;
        }
    }
}

static void OnObjectiveMessage(int32_t type, uint8_t value) {
    if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ADD_TIMER) {
        CGInstanceEncounter_C::AddTimer(value);
    } else if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ENABLE_OBJECTIVE) {
        CGInstanceEncounter_C::EnableObjective(value);
    } else if (type == CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_DISABLE_OBJECTIVE) {
        CGInstanceEncounter_C::DisableObjective(value);
    }
}

int32_t Packet_SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t type;
    SmartGUID guid;
    uint8_t value;
    uint8_t delta;
    msg->Get(type);

    switch (type) {
        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ENGAGE_UNIT:
        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_DISENGAGE_UNIT:
        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_UNIT_PRIORITY:
            *msg >> guid;
            msg->Get(value);
            OnUnitMessage(type, guid, value);
            break;

        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ADD_TIMER:
        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_ENABLE_OBJECTIVE:
        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_DISABLE_OBJECTIVE:
            msg->Get(value);
            OnObjectiveMessage(type, value);
            break;

        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_OBJECTIVE_PROGRESS:
            msg->Get(value);
            msg->Get(delta);
            UpdateObjective(value, delta);
            break;

        case CGInstanceEncounter_C::UPDATE_TYPE::UPDATE_REFRESH_UNITS:
            SortUnits();
            FrameScript_SignalEvent(SCRIPT_EVENT_INSTANCE_ENCOUNTER_ENGAGE_UNIT, nullptr);
            break;
    }

    return 1;
}

void CGInstanceEncounter_C::EnterWorld() {
    if (!CGGameUI::m_currentlyReloadingUI) {
        ClientServices::SetMessageHandler(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT, Packet_SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT, nullptr);
    }
}
