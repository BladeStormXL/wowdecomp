#ifndef WOW_SOURCE_UI_TOTEMINFO_H
#define WOW_SOURCE_UI_TOTEMINFO_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

// FrameXML MAX_TOTEMS.
constexpr uint32_t MAX_TOTEMS = 4;

// Totem slot index; FrameXML FIRE/EARTH/WATER/AIR_TOTEM_SLOT minus 1.
enum TOTEM_SLOT : int32_t {
    TOTEM_SLOT_FIRE = 0,
    TOTEM_SLOT_EARTH = 1,
    TOTEM_SLOT_WATER = 2,
    TOTEM_SLOT_AIR = 3,
};

class TotemInfo {
    public:
    int32_t m_slot;
    uint32_t unused_0004;
    WOWGUID m_guid;
    const char* m_name;
    int32_t m_duration;
    uint32_t m_startTime;
    const char* m_icon;

    uint32_t GetSpawnTimeLeft();
};

#endif
