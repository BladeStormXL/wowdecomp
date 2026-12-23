#ifndef WOW_SOURCE_WORLDCLIENT_DAYNIGHT__DNINFO_H
#define WOW_SOURCE_WORLDCLIENT_DAYNIGHT__DNINFO_H

#include <cstddef>
#include <cstdint>
#include "game/world/lighting/DayNight.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/c4vector.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"

class CMapObjDef;
class LightParamsRec;
class LightRec;

struct DNFogInfo {
    CImVector color;
    float start;
    float end;
    float density;
};

struct DNLightInfo {
    C3Vector dir;
    CImVector diffuse;
    CImVector ambient;
    CImVector mid0; // Alternate diffuse color for the WMO DAY_NIGHT_MID lighting mode.
    CImVector mid1; // Alternate ambient color for the same lighting mode.
    C4Vector desaturatedAmbient; // Ambient R/G/B after HSV adjustment; w is 1 when computed, 0 on construction.

    DNLightInfo();
};

namespace DayNight {
struct DNInfo {
    uint32_t timeOfDay;
    float dayProgression;
    float day;
    C3Vector playerPos;
    C3Vector cameraPos;
    C3Vector lightRefPos;
    C3Vector cameraDir;
    float faceAngle;
    float farClip;
    float timeSec;
    float deltaSec;
    float weatherIntensity;
    uint8_t flashBlend;
    CImVector flashColor;
    uint8_t unused_0055 [3];
    uint32_t overrideLightParamsId;
    DNOverrideSky* skybox;
    float skyboxWeight;
    DNOverrideSky* blendSkybox [3];
    float blendSkyboxWeight [3];
    uint32_t blendSkyboxFlags [3];
    float stormBlend;
    DNFogInfo fog;
    float interiorFogBlend;
    DNFogInfo fogInterior;
    DNFogInfo fogGroup;
    CMapObjDef* interiorMapObjDef;
    TSGrowableArray<uint32_t> interiorGroups;
    CurrentLight bands;
    DNLightInfo light0;
    DNLightInfo light1;
    CImVector shadowColor;
    uint32_t showSky;
    C2Vector cloudSun;
    float sunMoonPath;
    float curve0;
    float curve1;
    uint32_t nearLightCount;
    uint32_t unused_01E8;
    LightRec* nearLight [5];
    float nearLightBlend [5];

    DNInfo();
    void AddZoneLight(int32_t lightId, float blend);
    void ClearZoneLights();
};

extern DNInfo g_dnInfo;

DNInfo* GetInfo();
CImVector LoadLightIntBand(int32_t time, const LightParamsRec* params, int32_t band);
void SetFlashColor(CImVector color, float blend);
}

inline DNLightInfo::DNLightInfo() {
    this->desaturatedAmbient.x = 0.0f;
    this->desaturatedAmbient.y = 0.0f;
    this->desaturatedAmbient.z = 0.0f;
    this->desaturatedAmbient.w = 0.0f;
}

#endif
