#ifndef ENGINE_SOURCE_OS_OSCALL_H
#define ENGINE_SOURCE_OS_OSCALL_H

#include <cstdint>
#include "engine/storm/stpl.h"

class OsCallContext;

class OsCallThread : public TSLinkedNode<OsCallThread> {
    public:
    uint32_t m_threadId;
    void* m_threadHandle;
    uint32_t unused_0010;
    OsCallContext* m_contextData;
    uint8_t unused_0018[0x1804];
    char m_name[128];
};

struct OsCallContextEntry {
    TSLink<OsCallContextEntry> m_link;
    uint8_t unused_0008[8];
};

class OsCallContext : public TSLinkedNode<OsCallContext> {
    public:
    OsCallThread* m_threadData;
    int32_t unused_000C;
    uint8_t unused_0010[8];
    OsCallContextEntry m_entries[1024];
    uint8_t unused_4018[0x510];
    char m_name[128];

    ~OsCallContext();
};

void OsCallDestroy();
void OsCallDestroyContext(void* context);
void OsCallInitialize(const char* name);
void* OsCallInitializeContext(const char* name);
void OsCallResetContext(void* context);
void OsCallSetContext(void* context);

#endif
