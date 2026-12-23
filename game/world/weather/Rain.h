#ifndef WOW_SOURCE_WORLDCLIENT_RAIN_H
#define WOW_SOURCE_WORLDCLIENT_RAIN_H

#include <cstddef>
#include <cstdint>
#include <new>
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/Gx.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "game/world/weather/Mists.h"
#include "engine/services/Types.h"

class C33Matrix;
class CGxShader;
struct CGxPool;
struct CGxBuf;

struct RainDropParticle {
    C3Vector m_position;
    C3Vector m_velocity;
    CImVector m_color;
    float m_startTime;
    float m_impactTime;
};

struct RainParticleBuffer {
    static const char* const s_packetName;
    static const uint32_t s_vertexSize = 36;
    static const uint32_t s_verticesPerParticle = 3;

    uint32_t m_particleCount;
    RainDropParticle m_particles [6144];

    RainParticleBuffer();
};

struct RainPatterParticle {
    C3Vector m_position;
    float unused_000C;
    float m_startTime;
    float m_endTime;
};

struct RainPatterParticleBuffer {
    static const char* const s_packetName;
    static const uint32_t s_vertexSize = 24;
    static const uint32_t s_verticesPerParticle = 3;

    uint32_t m_particleCount;
    RainPatterParticle m_particles [6144];

    RainPatterParticleBuffer();
};

struct RainDropVertex {
    C3Vector p;
    C3Vector n;
    CImVector c;
    C2Vector tc;
};

template <class T>
struct Packet : public TSLinkedNode<Packet<T>> {
    T m_particlesBuffer;
    uint32_t m_currParticle;
    uint32_t m_packetStartTick;
    uint32_t m_packetEndTick;
    float m_packetBuildTime;
    C3Vector m_origin;
    CGxPool* m_gxPool;
    CGxBuf* m_vertexBufHandle;

    Packet();
    ~Packet();
};

template <class T>
struct PacketList {
    TSList<T, TSGetLink<T>> m_freePackets;
    int32_t m_activePacketsCount;
    int32_t m_freePacketsCount;
    TSList<T, TSGetLink<T>> m_activePackets;

    ~PacketList();
    T* Alloc();
};

template <class T>
Packet<T>::Packet() {
    this->m_origin.x = 0.0f;
    this->m_origin.y = 0.0f;
    this->m_origin.z = 0.0f;
    this->m_gxPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Vertex, GxPoolUsage_Dynamic, T::s_vertexSize * 6144 * T::s_verticesPerParticle, GxPoolHintBit_Unk2, "WeatherPacket_vtx");
    this->m_vertexBufHandle = g_theGxDevicePtr->BufCreate(this->m_gxPool, T::s_vertexSize, 6144 * T::s_verticesPerParticle, 0);
}

template <class T>
Packet<T>::~Packet() {
    CGxBuf* buf = this->m_vertexBufHandle;

    if (buf && buf != g_theGxDevicePtr->BufStream(buf->m_pool->m_target, 0, 0)) {
        g_theGxDevicePtr->BufDestroy(buf);
    }

    if (this->m_gxPool) {
        g_theGxDevicePtr->PoolDestroy(this->m_gxPool);
    }
}

template <class T>
PacketList<T>::~PacketList() {
    T* packet = this->m_activePackets.Head();

    while (packet) {
        T* next = this->m_activePackets.Next(packet);
        this->m_activePacketsCount--;
        this->m_freePacketsCount++;
        this->m_freePackets.LinkToTail(packet);
        packet = next;
    }

    packet = this->m_freePackets.Head();

    while (packet) {
        T* next = this->m_freePackets.Next(packet);
        packet->~T();
        SMemFree(packet, decltype(packet->m_particlesBuffer)::s_packetName, SLOG_OBJECT, 0);
        packet = next;
    }
}

template <class T>
T* PacketList<T>::Alloc() {
    T* packet = this->m_freePackets.Head();

    if (!packet) {
        void* mem = SMemAlloc(sizeof(T), decltype(packet->m_particlesBuffer)::s_packetName, SLOG_OBJECT, 8);
        packet = mem ? new (mem) T() : nullptr;
        this->m_freePackets.LinkToTail(packet);
        this->m_freePacketsCount++;
    }

    packet->m_packetBuildTime = 0.0f;
    packet->m_currParticle = 0;
    packet->m_packetStartTick = 0;
    packet->m_origin.x = 0.0f;
    packet->m_packetEndTick = 0;
    packet->m_origin.y = 0.0f;
    packet->m_origin.z = 0.0f;
    this->m_activePackets.LinkToTail(packet);
    this->m_activePacketsCount++;
    this->m_freePacketsCount--;
    return packet;
}

template <class T>
void __stdcall RealizeParticlePacket(Packet<T>* packet) {
    auto* vertices = reinterpret_cast<decltype(&packet->m_particlesBuffer.m_particles[0])>(g_theGxDevicePtr->BufLock(packet->m_vertexBufHandle));

    for (uint32_t i = 0; i < packet->m_currParticle; i++) {
        vertices[i].m_position = packet->m_particlesBuffer.m_particles[i].m_position;
        vertices[i].m_velocity = packet->m_particlesBuffer.m_particles[i].m_velocity;
        vertices[i].m_startTime = packet->m_particlesBuffer.m_particles[i].m_startTime;
        vertices[i].m_endTime = packet->m_particlesBuffer.m_particles[i].m_endTime;
    }

    GxBufUnlock(packet->m_vertexBufHandle, 0);
}

class Rain {
    public:
    static void __stdcall GetMotionBlurMatrix(C33Matrix* matrix);
    static float GetWindTiltFactor();
    static void __stdcall RealizePacket(Packet<RainParticleBuffer>* packet);
    static void __stdcall RealizePacket(Packet<RainPatterParticleBuffer>* packet);

    uint8_t m_useWeatherShaders;
    uint8_t m_fadeOut;
    uint8_t unused_0002[2];
    CAaBox m_bbox;
    Mists m_mists;
    PacketList<Packet<RainParticleBuffer>> m_rainDropPacketList;
    PacketList<Packet<RainPatterParticleBuffer>> m_rainPatterPacketList;
    Packet<RainParticleBuffer>* m_rainDropPacketPtr;
    float m_maxBuildTime;
    Packet<RainPatterParticleBuffer>* m_rainPatterPacketPtr;
    HTEXTURE m_rainDropTex;
    CGxShader* m_shaderRain;
    HTEXTURE m_rainDropSplashTex;
    CGxShader* m_shaderPatter;
    float m_particlesPerFrame;
    float m_intensity;

    Rain(float width, float height);
    ~Rain();
    int32_t CountActivePackets();
    void InitDrop(RainDropParticle* drop, float time);
    void Render();
    void RenderDropPackets();
    void RenderDropPacketsSW();
    void RenderPatterPackets();
    void RenderPatterPacketsSW();
    void SetStormIntensity(float percent);
    void UpdatePacket(Packet<RainParticleBuffer>* packet, Packet<RainPatterParticleBuffer>* patter, float count);
    void UpdatePackets();
};

#endif
