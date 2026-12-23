#ifndef WOW_SOURCE_WORLDCLIENT_SAND_H
#define WOW_SOURCE_WORLDCLIENT_SAND_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/world/weather/Mists.h"
#include "game/world/weather/Rain.h"

class CGxShader;
struct SandGrainParticleBuffer;

struct SandGrainParticle {
    C3Vector m_position;
    C3Vector m_velocity;
    float m_startTime;
    float m_endTime;
};

struct SandGrainParticleBuffer {
    static const char* const s_packetName;
    static const uint32_t s_vertexSize = 32;
    static const uint32_t s_verticesPerParticle = 1;

    uint32_t m_particleCount;
    SandGrainParticle m_particles [6144];

    SandGrainParticleBuffer();
};

class Sand {
    public:
    uint8_t m_useWeatherShaders;
    uint8_t m_fadeOut;
    uint8_t unused_0002[2];
    CAaBox m_bbox;
    Mists m_mists;
    PacketList<Packet<SandGrainParticleBuffer>> m_sandGrainPacketList;
    Packet<SandGrainParticleBuffer>* m_sandGrainPacketPtr;
    float m_maxBuildTime;
    CGxShader* m_shader;
    float m_particlesPerFrame;

    Sand(float width, float height);
    ~Sand();
    int32_t CountActivePackets();
    CAaBox GetBoundingBox() const;
    void Render();
    void SetStormIntensity(float intensity);
    void RenderPackets();
    void RenderPacketsShader();
    void UpdatePackets();
    void InitGrain(SandGrainParticle* grain, float time);
    void UpdatePacket(Packet<SandGrainParticleBuffer>* packet, float count);
};

#endif
