#ifndef WOW_SOURCE_OBJECT_DANCECACHE_H
#define WOW_SOURCE_OBJECT_DANCECACHE_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

class CDataStore;

// Names inferred from the dance request builder: FALLBACK plays the DanceMoves record's
// m_fallback move instead of m_moveId itself.
enum DANCEMOVE_TYPE : uint8_t {
    DANCEMOVE_TYPE_DIRECT = 0,
    DANCEMOVE_TYPE_FALLBACK = 1,
};

struct DANCEMOVE {
    int16_t m_moveId;
    uint8_t m_chance;
    uint8_t m_type; // DANCEMOVE_TYPE
};

class DanceCache {
    public:
    static const uint32_t s_cacheVersion = 1;
    // A response ID with this bit set denies the low-bit ID (name inferred from ReceiveDance).
    static const uint32_t ID_DENIED_FLAG = 0x80000000;

    int32_t m_id;
    uint32_t unknown_0004;
    WOWGUID m_guid;
    char m_name[128];
    DANCEMOVE* m_data;
    uint32_t m_dataCount;
    uint32_t m_version;
    uint32_t unknown_009C;

    DanceCache();
    ~DanceCache();
    DanceCache& operator=(const DanceCache& source);
    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

#endif
