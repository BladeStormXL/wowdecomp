#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"

class CDataStore;

struct UnitThreatHandle {
    uint32_t m_memHandle;
};

struct UnitThreat : public UnitThreatHandle, public TSHashObject<UnitThreat, CHashKeyGUID> {
    // UnitThreatSituation returns this minus one; also selects COMBAT_THREAT_{INCREASE,DECREASE}_<status>.
    enum THREAT_STATUS : uint8_t {
        THREAT_STATUS_NONE = 0, // Not on the threat list.
        THREAT_STATUS_LOW = 1, // Below the top threat.
        THREAT_STATUS_HIGH = 2, // At or above the top threat without being the target.
        THREAT_STATUS_TANKING_INSECURE = 3, // Highest threat, another entry is THREAT_STATUS_HIGH.
        THREAT_STATUS_TANKING_SECURE = 4,
    };

    uint8_t m_status; // THREAT_STATUS
    uint8_t m_percent;
    uint8_t unknown_002A[2];
    int32_t m_threat;
};

class UnitThreatHeap {
    public:
    uint32_t m_heapId;

    UnitThreat* New();
};

/**
 * The threat list of a unit as the server tells it: who is on it, in the order the entries were made, and whom the unit
 * attacks. A unit has no such box while nobody is on its list and it attacks nobody.
 */
struct UnitThreats {
    WOWGUID m_highest; // whom the unit attacks: 0 when the server named nobody
    TSHashTable<UnitThreat, CHashKeyGUID> m_list;
};

BOOL Packet_SMSG_THREAT_CLEAR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_THREAT_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_ThreatUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** Whom a unit attacks first, as the server tells it. */
namespace Units {
    uint8_t GetThreatSituation(const WOWGUID& guid);
    bool CalculateThreat(Unit unit, const WOWGUID& guid, uint8_t* status, uint8_t* rawPercent, float* percent, int32_t* threat);

    /** Whom the unit attacks, as the server told it: 0 when it named nobody. */
    inline WOWGUID GetHighestThreatGuid(Unit unit) {
        return unit.State().m_threats ? unit.State().m_threats->m_highest : WOWGUID();
    }

    /** The entry of somebody on its threat list, null when they are not on it. */
    UnitThreat* FindThreat(Unit unit, const WOWGUID& guid);
    UnitThreats& MakeThreats(Unit unit);
    void ReleaseThreatsIfEmpty(Unit unit);
    UnitThreat* CreateThreatEntry(Unit unit, const WOWGUID& guid);
    void UpdateThreat(Unit unit, CDataStore* msg, bool highest);
    bool UpdateThreatEntry(Unit unit, UnitThreat* entry, int32_t highestThreat, bool activePlayer);
    void UpdateThreatStatus(Unit unit);
    void RemoveThreat(Unit unit, const WOWGUID& guid);
    void AddWorldThreatUpdateText(Unit unit, int32_t oldStatus, int32_t newStatus);
    void ClearThreatList(Unit unit);
    extern UnitThreatHeap* s_unitThreatPool;
}
