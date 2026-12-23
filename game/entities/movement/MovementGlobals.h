#ifndef WOW_SOURCE_OBJECT_MOVEMENTGLOBALS_H
#define WOW_SOURCE_OBJECT_MOVEMENTGLOBALS_H

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"

class CMovement_C;

class CMovementGlobals {
    public:
    enum FLAGS : uint32_t {
        FLAG_INITIALIZED = 0x1, // Set by MovementInitialize; lastUpdateTime is valid.
    };

    char logFileName [260];
    FILE* movementLog;
    FILE* fallingLog;
    uint32_t unknown_010C;
    uint32_t unknown_0110;
    uint32_t unknown_0114;
    TSList<CMovement_C, TSGetExplicitLink<CMovement_C> > movers;
    uint32_t m_flags; // FLAGS
    private:
    uint32_t lastUpdateTime;

    public:
    uint32_t currUpdateTime; // 3.0.2 assert "int(currUpdateTime - time) >= 0"; 4.1 CMovement_C::GetCurrUpdateTime
    uint32_t m_transportTime;
    uint32_t m_hasTransportTime2;
    uint32_t m_transportTime2;
    private:
    uint32_t m_nextHeartBeatTime; // (inferred)
#if defined(WOWDECOMP_ASSERTIONS)
    public:
    // Assertion builds only (12213 keeps them right after the heartbeat time and zeroes them in MovementInitialize).
    const char* m_nextHeartBeatFile; // (inferred)
    int32_t m_nextHeartBeatLine; // (inferred)
#endif

    public:
    uint32_t GetLastUpdateTime() const {
        return this->lastUpdateTime;
    }

    void SetLastUpdateTime(uint32_t time) { // (inferred)
        this->lastUpdateTime = time;
    }

    // INLINED: asserted at MovementGlobals.h:37 in 12213, where it writes currUpdateTime against lastUpdateTime
    // (MovementInitialize, MoveUnits and ExecuteMovement).
    void SetCurrUpdateTime(uint32_t time) { // (inferred)
        STORM_ASSERT(!(this->m_flags & FLAG_INITIALIZED) || static_cast<int32_t>(time - this->lastUpdateTime) >= 0);
        this->currUpdateTime = time;
    }

    uint32_t GetNextHeartBeatTime() const {
        return this->m_nextHeartBeatTime;
    }

#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds also record who set the time, for ExecuteMovement's "Heart beat time fell behind" report
    // (12213 stores __FILE__/__LINE__ next to it; the default arguments stand in for its macro).
    void SetNextHeartBeatTime(uint32_t time, const char* fileName = __builtin_FILE(), int32_t lineNumber = __builtin_LINE()) { // (inferred)
        this->m_nextHeartBeatTime = time;
        this->m_nextHeartBeatFile = fileName;
        this->m_nextHeartBeatLine = lineNumber;
    }
#else
    void SetNextHeartBeatTime(uint32_t time) { // (inferred)
        this->m_nextHeartBeatTime = time;
    }
#endif

    CMovementGlobals();
    ~CMovementGlobals();
};

#endif
