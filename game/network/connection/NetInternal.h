#ifndef WOW_SOURCE_NET_NETINTERNAL_H
#define WOW_SOURCE_NET_NETINTERNAL_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"

class NetClient;

class NetEventQueue {
    public:
    NetClient* m_client;
    uint32_t m_critSect;
    uint32_t unused_0008;
    uint32_t unused_000C;
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint32_t unused_0018;
    uint32_t unused_001C;
    uint32_t unused_0020;
    uint32_t unused_0024;
    uint32_t unused_0028;
    uint32_t unused_002C;
    uint32_t unused_0030;
    TSList<void> unused_0034;
};

#endif
