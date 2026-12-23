#ifndef WOW_SOURCE_WORLDCLIENT_PARTICULATE_H
#define WOW_SOURCE_WORLDCLIENT_PARTICULATE_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/services/Types.h"


struct LiquidParticle {
    C3Vector m_position;
    float m_size;
};

class Particulate {
    public:
    Particulate(float particleScale, float boxSize, const char* particulateTexture);
    ~Particulate();
    void InitParticles(uint32_t l);
    void Render();
    void Update();
    void SetScale(float s);
    void SetTexture(const char* textureName);

    private:
    friend class CWorldScene; // Access inferred from UpdateViewerLiquid.

    C3Vector ComputeMovement(float elapsed);
    void InitMovement();

    struct Movement {
        C3Vector dir; // Normalized direction of the sinusoidal displacement.
        float freq; // Frequency: phase in cycles is elapsed time multiplied by this value.
        float time; // Elapsed time since InitMovement last reset the motion.
        float amplitude; // Amplitude of the per-update displacement.
    };

    LiquidParticle particles [4000];
    uint32_t maxParticles;
    C3Vector prevCameraPos;
    HTEXTURE texture;
    uint8_t enabled;
    uint8_t padding [3];
    float particleSize;
    float spawnAreaSize;
    float unkFloat1;
    uint32_t liquidType;
    Movement movement;
};

#endif
