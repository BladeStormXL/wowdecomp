#ifndef ENGINE_SOURCE_STORM_SOURCE_STHREAD_H
#define ENGINE_SOURCE_STORM_SOURCE_STHREAD_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/SCritSect.h"
#include "engine/storm/SLock.h"

class SThread : public SSyncObject {
    public:
    static int32_t Create(uint32_t (STORMAPI* threadProc)(void*), void* param, SThread& thread, char* threadName, uint32_t stackSize);

    int32_t SetPriority(int32_t priority);
};

class CInitCritSect {
    public:
    LONG m_spinLock;
    CCritSect* m_critsect;
    uint8_t m_critsectData[sizeof(CCritSect)];

    int32_t Enter();
    void Leave();
};

namespace S_Thread {
    struct SThreadTrack {
        int32_t suspended;
        int32_t live;
        uint32_t threadId;
        HANDLE threadH;
        char name[16];
    };

    const int32_t s_maxthreads = 128;

    extern SThreadTrack s_threads[s_maxthreads];
    extern int32_t s_numthreads;
    extern CInitCritSect s_threadCrit;

    uint32_t STORMAPI s_SLaunchThread(void* threadParam);
}

#endif
