#ifndef WOW_SOURCE_WORLDCLIENT_MAPWEATHER_H
#define WOW_SOURCE_WORLDCLIENT_MAPWEATHER_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/world/weather/Mists.h"
#include "game/world/weather/Rain.h"
#include "engine/storm/stpl.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/math/C2iVector.h"
#include "engine/services/Types.h"

struct CVar;
class WeatherRec;

class CGxShader;
struct SnowFlakeParticle {
    C3Vector m_position;
    C3Vector m_velocity;
    float m_startTime;
    float m_endTime;
};

struct SnowFlakeParticleBuffer {
    static const char* const s_packetName;
    static const uint32_t s_vertexSize = 32;
    static const uint32_t s_verticesPerParticle = 1;

    uint32_t m_particleCount;
    SnowFlakeParticle m_particles [6144];

    SnowFlakeParticleBuffer();
};

class Snow {
    public:
    uint8_t m_useWeatherShaders;
    uint8_t m_fadeOut;
    uint8_t unused_0002[2];
    CAaBox m_bbox;
    Mists m_mists;
    PacketList<Packet<SnowFlakeParticleBuffer>> m_snowFlakePacketList;
    Packet<SnowFlakeParticleBuffer>* m_snowFlakePacketPtr;
    float m_maxBuildTime;
    HTEXTURE m_snowFlakeTex;
    CGxShader* m_shaderPtr;
    float m_particlesPerFrame;
    float m_intensity;

    Snow(float width, float height);
    void SetStormIntensity(float intensity);
    ~Snow();
    int32_t CountActivePackets();
    void InitFlake(SnowFlakeParticle* flake, float time, const C3Vector* origin, const C3Vector* wind);
    void Render();
    void RenderPackets();
    void RenderPacketsSW();
    void UpdatePacket(Packet<SnowFlakeParticleBuffer>* packet, float count, const C3Vector* origin, const C3Vector* wind);
    void UpdatePackets();
};

struct WeatherGridCell {
    float m_heights[1024];
    C2iVector m_cellIndex; // Absolute indices of this 32x32-sample weather cell.

    WeatherGridCell();
    float GetHeight(const C3Vector* position);
};

class WeatherGridBase {
    public:
    virtual CiRect* GetCellBounds(CiRect* bounds) = 0;
    virtual void UpdateOriginCell(const C3Vector* position) = 0;
    virtual bool Raycast(const C3Vector* start, const C3Vector* end, C3Vector* hit) = 0;
    virtual float GetHeight(const C3Vector* position) = 0;
    virtual void GetCellSpacing(float* cellSize, float* cellsPerYard) = 0;
    virtual ~WeatherGridBase();
};

class WeatherGrid : public WeatherGridBase {
    public:
    float unused_0004;
    float unused_0008;
    float unused_000C;
    C2iVector m_originCell; // Center coarse cell of the 5x5 cache.
    C2iVector m_minCell; // Lowest coarse-cell indices: origin minus two on each axis.
    C2iVector m_minSample; // Lowest global height-sample indices: 32 times m_minCell.
    WeatherGridCell* m_cells[5][5];

    CiRect* GetCellBounds(CiRect* bounds) override;
    void UpdateOriginCell(const C3Vector* position) override;
    bool Raycast(const C3Vector* start, const C3Vector* end, C3Vector* hit) override;
    float GetHeight(const C3Vector* position) override;
    void GetCellSpacing(float* cellSize, float* cellsPerYard) override;
    ~WeatherGrid() override;

    WeatherGrid();
    float GetSubCellHeight(const C2iVector* cell, float z);
};

struct PosDelta : public TSLinkedNode<PosDelta> {
    C3Vector m_delta;
    uint32_t m_time;
};

class Sand;

class Weather {
    public:
    static int32_t TimeToFixed(float seconds);

    float m_targetIntensity;
    float m_startIntensity;
    float m_intensity;
    float m_targetFogIntensity;
    float m_startFogIntensity;
    float m_fogIntensity;
    uint32_t m_intensityStartTime;
    uint32_t m_fogStartTime;
    int32_t m_pendingType;
    uint8_t m_densityChanged;
    uint8_t m_immediate;
    uint8_t unused_0026[2];
    float m_densityBlend;
    float m_startDensityBlend;
    float m_targetDensityBlend;
    CImVector m_color;
    char m_precipTexture[260];
    Rain* m_rain;
    Snow* m_snow;
    Sand* m_sand;
    WeatherGrid* m_grid;
    TSList<PosDelta, TSGetLink<PosDelta> > m_playerDeltas;
    TSList<PosDelta, TSGetLink<PosDelta> > m_transportDeltas;
    float m_playerVelocityX;
    float m_playerVelocityY;
    float m_playerVelocityZ;
    float m_transportVelocityX;
    float m_transportVelocityY;
    float m_transportVelocityZ;
    float m_positionX;
    float m_positionY;
    float m_positionZ;
    uint8_t m_onTaxi;
    uint8_t unused_0189[3];
    float m_facing;
    float m_speed;
    uint8_t m_hasUpdated;
    uint8_t unused_0195[3];

    Weather();
    bool GetActiveEffectBounds(CAaBox* bounds);
    void Render();
    void Update();
    ~Weather();
    void Clear();
    void Reset();
    void SetType(uint32_t type, float intensity, const WeatherRec* rec, bool immediate, float transitionTime);
    void UpdatePosDeltas();
    uint32_t GetType() const;
    C3Vector* GetPosition(C3Vector* position);
    void FillInDefaultPrecipTexturePath(uint32_t type);
    void SetStormIntensity(float target, float current);
};

extern float s_weatherDensity;
extern uint8_t s_weatherTypeForced;
extern CVar* s_useShaders;

bool CVarHandler_weatherDensity(CVar* var, const char* oldValue, const char* value, void* arg);

class MapWeather {
    public:
    uint32_t unused_0000;
    uint32_t unused_0004;
    uint32_t unused_0008;
    uint32_t unused_000C;
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint32_t unused_0018;
    uint32_t unused_001C;
    uint32_t unused_0020;
    uint8_t unused_0024;
    uint8_t unused_0025;
    uint8_t unused_0026[2];
    uint32_t unused_0028;
    uint32_t unused_002C;
    uint32_t unused_0030;
    uint8_t unused_0034[172];
    uint8_t unused_00E0;
    uint8_t unused_00E1[91];
    uint32_t unused_013C;
    uint32_t unused_0140;
    uint32_t unused_0144;
    uint32_t unused_0148;
    uint8_t unused_014C[24];
    uint32_t unused_0164;
    uint32_t unused_0168;
    uint8_t unused_016C[4];
    uint32_t unused_0170;
    uint32_t unused_0174;
    uint8_t unused_0178[4];
    uint32_t unused_017C;
    uint32_t unused_0180;
    uint32_t unused_0184;
    uint8_t unused_0188;
    uint8_t unused_0189[3];
    uint32_t unused_018C;
    uint32_t unused_0190;
    uint8_t unused_0194;
    uint8_t unused_0195[3];
};

#endif
