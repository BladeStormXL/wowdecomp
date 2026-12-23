#ifndef ENGINE_SOURCE_EVENT_CEVENT_H
#define ENGINE_SOURCE_EVENT_CEVENT_H

#include <cstdint>
#include "engine/base/RefCount.h"

enum : uint32_t {
    EVENT_WINDOW_SIZE = 0x40040064,
    EVENT_WINDOW_FOCUS = 0x40040065,
};

class CEvent : public TRefCnt {
    public:
    uint32_t id;
    void* param;

    CEvent();
};

#endif
