#ifndef WOW_SOURCE_GAME_GAMECLIENT_WTOBJECT_H
#define WOW_SOURCE_GAME_GAMECLIENT_WTOBJECT_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

class CM2Model;
struct CGxVertexPC;

struct SWING {
    int32_t m_head;
    int32_t m_tail;
    C3Vector m_points [128];
    CImVector m_color;
    uint32_t m_duration;
    uint32_t m_startTime;
    uint32_t m_lastTime;

    SWING();
    void FillVertices(CImVector color, uint8_t fade, CGxVertexPC* vertices);
    bool BuildVertexBuffer(uint32_t time, const C3Vector& top, const C3Vector& bottom);
};

class WTOBJECT {
    public:
    SWING* m_swing;
    CM2Model* m_model;

    ~WTOBJECT();
    void SetDrawTrail(const uint32_t* color, uint32_t duration);
};

WTOBJECT* WeaponTrailCreate(CM2Model* model);
void WeaponTrailClose(WTOBJECT* trail);
void WeaponTrailsShutdown();
void WeaponTrailSetDrawTrail(WTOBJECT* trail, const uint32_t* color, uint32_t duration);

void WorldTextInitialize();
void WorldTextShutdown();

#endif
