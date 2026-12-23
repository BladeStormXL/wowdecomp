#pragma once

#include <cstdint>
#include <windows.h>

class CCritSect {
    public:
    CRITICAL_SECTION m_critsect;

    CCritSect();
    ~CCritSect();
    void Enter();
    void Enter(int32_t forwriting);
    void Leave();
    void Leave(int32_t fromwriting);
};
