#ifndef WOW_SOURCE_UI_INSTANCEENCOUNTER_C_H
#define WOW_SOURCE_UI_INSTANCEENCOUNTER_C_H

#include <cstdint>
#include "game/network/Types.h"
#include "game/entities/objects/WGUID.h"
#include "engine/storm/stpl.h"

class CDataStore;

struct ENCOUNTER_UNIT {
    WOWGUID m_guid;
    uint8_t m_priority;
    uint8_t m_index;
    uint8_t unused_000A[6];

    bool operator<(const ENCOUNTER_UNIT& other) const;
    static int32_t Compare(const void* a, const void* b);
};

struct ENCOUNTER_TIMER : public TSLinkedNode<ENCOUNTER_TIMER> {
    uint32_t unused_0008;
    uint32_t m_expireTime;
};

struct ENCOUNTER_OBJECTIVE : public TSLinkedNode<ENCOUNTER_OBJECTIVE> {
    uint32_t unused_0008;
    uint8_t m_id;
    int32_t m_progress;
};

class CGInstanceEncounter_C {
    public:
    enum UPDATE_TYPE : int32_t {
        UPDATE_ENGAGE_UNIT = 0,
        UPDATE_DISENGAGE_UNIT = 1,
        UPDATE_UNIT_PRIORITY = 2,
        UPDATE_ADD_TIMER = 3,
        UPDATE_ENABLE_OBJECTIVE = 4,
        UPDATE_OBJECTIVE_PROGRESS = 5,
        UPDATE_DISABLE_OBJECTIVE = 6,
        UPDATE_REFRESH_UNITS = 7,
    };

    static void EnterWorld();
    static void LeaveWorld();
    static WOWGUID GetBoss(uint32_t index);
    static uint32_t GetNumBossSlots();
    static void EngageUnit(const WOWGUID& guid, uint8_t priority);
    static void DisengageUnit(const WOWGUID& guid);
    static void ClearExpiredTimers();
    static void AddTimer(uint32_t duration);
    static void EnableObjective(int32_t id);
    static void DisableObjective(int32_t id);
    static TSFixedArray<ENCOUNTER_UNIT> m_units;
    static TSList<ENCOUNTER_TIMER> m_timers;
    static TSList<ENCOUNTER_OBJECTIVE> m_objectives;
};

int32_t Packet_SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

#endif
