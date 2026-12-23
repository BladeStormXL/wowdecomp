#ifndef WOW_SOURCE_GAME_GAMETIME_H
#define WOW_SOURCE_GAME_GAMETIME_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/world/time/WowTime.h"

class CGameTime;

struct GAMETIMECBSTRUCT : public TSLinkedNode<GAMETIMECBSTRUCT> {
    void* m_param;
    void (__stdcall* m_callback)(CGameTime* time, void* param);
};

struct TIMESTAMPSTRUCT : public TSHashObject<TIMESTAMPSTRUCT, HASHKEY_NONE> {
    TSList<GAMETIMECBSTRUCT, TSGetLink<GAMETIMECBSTRUCT>> callbacks;
    uint32_t unused_0024[3];

    ~TIMESTAMPSTRUCT();
};

class CGameTime : public WowTime {
    public:
    int32_t unused_0020;
    int32_t m_minuteOffset;
    int32_t m_dayOffset;
    int32_t m_minuteTicks;
    float m_minutesPerSecond;
    float m_gameMinutesThisTick;
    uint32_t m_elapsedMinutes;
    uint32_t m_lastTickMs;
    uint8_t m_running;
    uint8_t unused_0041[3];
    float m_baseMinuteOfDay;
    float unused_0048;
    float unused_004C;
    TSHashTable<TIMESTAMPSTRUCT, HASHKEY_NONE> m_timeStamps;

    static void __stdcall GameTimeUnregisterCallback(GAMETIMECBSTRUCT* callback);

    CGameTime();
    float GameTimeGetDayProgression();
    GAMETIMECBSTRUCT* GameTimeRegisterCallback(const WowTime* time, void (__stdcall* callback)(CGameTime* time, void* param), void* param);
    float GameTimeSetMinutesPerSecond(float minutesPerSecond);
    void GameTimeSetTime(const WowTime& time, bool tick);
    void GameTimeSync(const WowTime& time, bool force);
    void GameTimeUpdate(float elapsedSeconds);
    bool IsDaytime();
    void UpdateTimeStamps(int32_t minutes);

    private:
    void TickMinute();
};

extern CGameTime g_clientGameTime;

void ClientDestroyGameTime();
int32_t ClientGameTimeTickHandler(const void* data, void* param);
void ClientInitializeGameTime();

#endif
