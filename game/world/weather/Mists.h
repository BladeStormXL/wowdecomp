#ifndef WOW_SOURCE_WORLDCLIENT_MISTS_H
#define WOW_SOURCE_WORLDCLIENT_MISTS_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/services/Types.h"


class Mists {
    public:
    struct Mist {
        uint32_t m_maxHeights;
        float m_heights[64];
        int32_t m_heightCount;
        C3Vector m_position;
        C3Vector m_velocity;
        uint32_t m_startTick;
        uint32_t m_endTick;
        float m_acceleration;

        Mist();
    };

    C3Vector m_extents;
    C3Vector unused_0010;
    float m_size;
    float m_spawnRate;
    float m_angle;
    float m_angleVariance;
    float m_spawnAccum;
    float m_fadeTime;
    float m_speed;
    float m_speedVariance;
    uint8_t m_fadeOut;
    uint8_t m_padding [3];
    HTEXTURE m_texture;
    TSGrowableArray<Mist> m_mists;

    virtual void InitMist(Mist* mist, uint32_t startTick);

    Mists(float size, const C3Vector& extents, const char* textureName, float angle, float angleVariance, float speed, float speedVariance, uint32_t count);
    ~Mists();
    void CreateMist(Mist* mist, uint32_t startTick);
    void Render();
};

#endif
