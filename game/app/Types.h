#ifndef WOW_SOURCE_TYPES_H
#define WOW_SOURCE_TYPES_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"

struct CGxFormat;
struct CpuHardware;
struct SoundHardware;
class VideoHardwareRec;

struct DefaultSettings {
    float farClip;
    uint32_t terrainShadowLOD;
    uint32_t detailDoodadDensity;
    uint32_t detailDoodadAlpha;
    bool animatingDoodads;
    bool trilinear;
    uint8_t unused_0012[2];
    uint32_t numLights;
    bool specularity;
    bool unk_0019;
    bool specular;
    uint8_t unused_001B[1];
    uint32_t waterLOD;
    float particleDensity;
    float unitDrawDist;
    float smallCull;
    float distCull;
    const CGxFormat* format;
    uint32_t baseMipLevel;
    uint32_t numChannels;
    bool fivePointOne;
    uint8_t unused_003D[3];
};

struct Hardware {
    struct Device {
        uint16_t vendorID;
        uint16_t deviceID;
        uint32_t driverVersionHi;
        uint32_t driverVersionLo;
    };

    Hardware::Device videoDevice;
    Hardware::Device soundDevice;
    uint32_t cpuIdx;
    uint32_t videoIdx;
    uint32_t soundIdx;
    uint32_t memIdx;
    const VideoHardwareRec* videoHw;
    const CpuHardware* cpuHw;
    const SoundHardware* soundHw;
};

#endif
