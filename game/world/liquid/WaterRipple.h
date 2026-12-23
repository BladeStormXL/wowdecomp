#ifndef WOW_SOURCE_WORLDCLIENT_WATERRIPPLE_H
#define WOW_SOURCE_WORLDCLIENT_WATERRIPPLE_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"

class CGxShader;

class Water0Ripple {
    public:
    // Normalized texture/bucket index; InitRipple still accepts any integer input.
    enum TYPE : int32_t {
        SPLASH = 0,
        WAKE = 1,
    };

    C3Vector m_position;
    float m_rotation;
    float m_size;
    float m_growth;
    float m_alpha;
    float m_maxAlpha;
    float m_fadeIn;
    float m_fadeOut;
    float m_endTime;
    TYPE m_type;
    TSLink<Water0Ripple> m_link;
    TSLink<Water0Ripple> m_bucketLink;
    TSGrowableArray<C3Vector> m_verts;

    Water0Ripple();
    ~Water0Ripple();

    void InitRipple(const C3Vector& pos, float rotation, float size, float alpha, float duration, float growth, int32_t type);
};

class WaterRipple {
    public:
    static void Create(const C3Vector& pos, float facing, float size, float alpha, float duration, float growth, int32_t type, int32_t player);
    static void Destroy();
    static void Initialize();
    static CGxShader* s_psWaterRipples;
    static CGxShader* s_vsWaterRipples;

    private:
    static uint32_t s_nextPlayerRipple;
    static uint32_t s_nextUnitRipple;
};

#endif
