#include "engine/math/cmath.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/entities/units/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <typeinfo>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "engine/memory/CDataAllocator.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/NTempest.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/LightFloatBandRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/world/lighting/LightFromData.h"
#include "game/world/lighting/LightState.h"
#include "game/world/lighting/SkyDraw.h"
#include "game/world/time/GameTime.h"
#include "game/world/buildings/CPortalView.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "engine/graphics/util/Gxu.h"
#include "game/ui/framework/WorldFrame.h"
#include "engine/graphics/shader-effects/Types.h"
#include "game/app/DebugFeatures.h"
#include <cstdint>
#include "engine/math/Color.h"
#include "engine/math/CImVector.h"
#include "game/data/records/LightIntBandRec.h"

static const float SUNRISE = 0.22916667f;
static const float NOON = 0.5f;
static const float SUNSET = 0.89583331f;
static const float MOONRISE = 0.91666669f;
static const float DAYEND = 1.0f;
static const float MIDNIGHT = 0.0f;
static const float MOONSET = 0.16666667f;
static const float VALUE_SCALE = 1.25f;
static const float SATURATION_SCALE = 0.33f;
static const float DEFAULT_FOG_SCALER = 0.5f;

static C2Vector s_starFadeTable[4] = { C2Vector(0.125f, 1.0f), C2Vector(0.1875f, 0.0f), C2Vector(0.9375f, 0.0f), C2Vector(1.0f, 1.0f) };

static C2Vector s_curveTable0[4] = { C2Vector(0.25f, 1.0f), C2Vector(0.29166666f, 0.0f), C2Vector(0.85416663f, 0.0f), C2Vector(0.89583331f, 1.0f) };

static C2Vector s_curveTable1[2] = { C2Vector(0.083333336f, 0.25f), C2Vector(0.5f, 1.0f) };

int32_t DayNight::GlareBase::m_masterEnable;

int32_t DayNight::s_lightFlags;

float DayNight::s_glowBlend;

static float s_eclipseAmount;

int32_t DayNight::s_mapId;

static CVar* s_cvSkyCloudLOD;

int32_t DayNight::g_forceFullUpdate;

DayNight::DNStars DayNight::g_stars;

static CImVector s_glowColor;

DayNight::DNSky DayNight::g_sky;

DayNight::DNClouds DayNight::g_clouds;

DayNight::DNPlanets DayNight::g_planets;

DayNight::DNSunGlare DayNight::g_sunGlare;

DayNight::DNMoonGlare DayNight::g_moonGlare;

static int32_t s_useZoneLights = 1;

static int32_t s_useAreaLights = 1;

static float s_lightMergeDistance = 1.0f / 3.0f;

static CM2Scene* s_skyScene;

static uint32_t s_skySceneTimeMs;

int32_t DayNight::LightQE::s_localSort;

TSHashTable<DayNight::DNOverrideSky, HASHKEY_STRI> DayNight::g_overrideSky;

static DayNight::LightState s_lightState;
/** What is left of the base light of the frame once the lights of the place are blended over it. */
static float s_baseLeft = 1.0f;

/** A light the frame blended over the base light, and what is left of it once those blended after it are over it. */
struct BlendedLight {
    /// Null for a zone light. For a light a script set it is a copy the script may free: compared, never read.
    const LightRow* light;
    float share;
    /// The light and the set its colours were those of, the set of the storm when the storm is the stronger.
    uint32_t lightId;
    const LightParamsRow* params;
};

/** The lights of the last blend, in its order. */
static std::vector<BlendedLight> s_blendedLights;
/** The liquid the colours of the frame were worked out for, and whether they are the light of that liquid. */
static bool s_frameUnderWater;
static bool s_frameLiquidLight;
/** The set that took the place of the light in the frame and its skybox, null for none. */
static const LightParamsRow* s_frameOverride;
static const LightSkyboxRow* s_frameOverrideSkybox;
static CDataAllocator s_lightAllocator(sizeof(LightRow), 16);

TSGrowableArray<LightRef> DayNight::g_areaLights;

static TSGrowableArray<DayNight::AreaLightOverride> s_areaLightOverrides;

static float s_glowDuration;

static float s_glowEndTime;

static float s_glowStartTime;

static float s_overrideFogRate;

static float s_overrideFogStart;

static float s_overrideFogEnd;

static int32_t s_savedShowSky;

static float s_savedFogRate;

static float s_savedFogStartMul;

static float s_savedFogEnd;

static int32_t s_fogMode;

static int32_t s_fogOverride;

/// FogPartOfPlace.
static float s_fogPartOfPlace;

static CImVector s_savedSkyFog;

static CImVector s_overrideFogColor;

DayNight::DNInfo DayNight::g_dnInfo;

static C2Vector s_highlightCurve[6] = { C2Vector(0.125f, 0.0f), C2Vector(0.27083334f, 1.0f), C2Vector(0.29166669f, 0.0f), C2Vector(0.85416663f, 0.0f), C2Vector(0.89583331f, 1.0f), C2Vector(0.99930555f, 0.0f) };

static C2Vector s_skyFaceCurve[6] = { C2Vector(0.125f, 1.0f), C2Vector(0.375f, 0.0f), C2Vector(0.5f, -0.5f), C2Vector(0.625f, -0.7f), C2Vector(0.75f, -0.5f), C2Vector(0.875f, 0.0f) };

enum SKY_CONSTANTS : int32_t {
    SKY_NUMBANDS = 7,
};

static const float s_skyThetaTable[SKY_NUMBANDS] = { 0.0f, 0.17f, 0.2f, 0.23f, 0.24f, 0.25f, 1.0f };

static const uint16_t s_planetIndices[4] = { 0, 1, 2, 3 };

static const uint16_t s_planetFadeIndices[6] = { 0, 1, 4, 5, 2, 3 };

float s_skyMinZ = 0.9990234375f;

float s_skyMaxZ = 1.0f;

static float s_glarePower = 10.0f;

static float s_cloudFade[256];

static uint8_t s_cloudSharpness[256];

static float s_cloudNoise[256];

static const uint8_t s_cloudPerm[256] = {
    225, 155, 210, 108, 175, 199, 221, 144, 203, 116, 70, 213, 69, 158, 33, 252,
    5, 82, 173, 133, 222, 139, 174, 27, 9, 71, 90, 246, 75, 130, 91, 191,
    169, 138, 2, 151, 194, 235, 81, 7, 25, 113, 228, 159, 205, 253, 134, 142,
    248, 65, 224, 217, 22, 121, 229, 63, 89, 103, 96, 104, 156, 17, 201, 129,
    36, 8, 165, 110, 237, 117, 231, 56, 132, 211, 152, 20, 181, 111, 239, 218,
    170, 163, 51, 172, 157, 47, 80, 212, 176, 250, 87, 49, 99, 242, 136, 189,
    162, 115, 44, 43, 124, 94, 150, 16, 141, 247, 32, 10, 198, 223, 255, 72,
    53, 131, 84, 57, 220, 197, 58, 50, 208, 11, 241, 28, 3, 192, 62, 202,
    18, 215, 153, 24, 76, 41, 15, 179, 39, 46, 55, 6, 128, 167, 23, 188,
    106, 34, 187, 140, 164, 73, 112, 182, 244, 195, 227, 13, 35, 77, 196, 185,
    26, 200, 226, 119, 31, 123, 168, 125, 249, 68, 183, 230, 177, 135, 160, 180,
    12, 1, 243, 148, 102, 166, 38, 238, 251, 37, 240, 126, 64, 74, 161, 40,
    184, 149, 171, 178, 101, 66, 29, 59, 146, 61, 254, 107, 42, 86, 154, 4,
    236, 232, 120, 21, 233, 209, 45, 98, 193, 114, 78, 19, 206, 14, 118, 127,
    48, 79, 147, 85, 30, 207, 219, 54, 88, 234, 190, 122, 95, 67, 143, 109,
    137, 214, 145, 93, 92, 100, 245, 0, 216, 186, 60, 83, 105, 97, 204, 52
};

static const uint16_t s_cloudOctaveFreq[5][5] = { { 16, 32, 64, 128, 256 }, { 8, 16, 32, 64, 128 }, { 4, 8, 16, 32, 64 }, { 2, 4, 8, 16, 32 }, { 1, 2, 4, 8, 16 } };

static const uint32_t s_cloudLodSize[5] = { 128, 256, 512, 1024, 2048 };

static const uint32_t s_cloudLodShift[5] = { 7, 8, 9, 10, 11 };

static const float s_cloudThetaTable[12] = { 0.0f, 0.025f, 0.05f, 0.075f, 0.1f, 0.125f, 0.15f, 0.175f, 0.205f, 0.23f, 0.245f, 0.25f };

static const float s_cloudAlphaTable[12] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 128 / 255.0f, 0.0f, 0.0f };

static C2Vector s_cloudLightCurve[8] = { C2Vector(0.16666667f, 1.0f), C2Vector(0.19444445f, 1.0f), C2Vector(0.2013889f, 1.0f), C2Vector(0.22916667f, 1.0f), C2Vector(0.89583331f, 1.0f), C2Vector(0.9236111f, 1.0f), C2Vector(0.88888890f, 1.0f), C2Vector(0.91666669f, 1.0f) };

static C3Vector GetLightPosition(const LightRef* light) {
    return C3Vector(light->m_rec->position[0], light->m_rec->position[1], light->m_rec->position[2]);
}

const LightParamsRow* DayNight::GetLightParams(const LightRow* light, int32_t param) {
    return DayNight::ParamsOfLight(*light, static_cast<uint32_t>(param));
}

CImVector DayNight::LoadLightIntBand(int32_t time, const LightParamsRow* params, int32_t band) {
    LightIntBandRec rec;
    // A band the table does not have gives no row: the record then says it has no entry.
    rec.m_num = 0;
    g_lightIntBandDB.GetRecord(band + 18 * params->id - 17, &rec);
    return InterpolateIntBand(rec, time);
}

float DayNight::CalcIndividualColorFromDBRec(int32_t time, const LightParamsRow* params, int32_t band) {
    LightFloatBandRec rec;
    rec.m_num = 0;
    g_lightFloatBandDB.GetRecord(band + 6 * params->id - 5, &rec);
    return DayNight::InterpFloatBand(&rec, time, band);
}

void DayNight::GivenFog::BlendTowards(const GivenFog& other, float t) {
    if (t <= 0.0f) {
        return;
    }

    // The other fog itself, not the distance to it added up: a near end would keep the rounding of the far one it hides.
    if (t >= 1.0f) {
        *this = other;
        return;
    }

    this->density += (other.density - this->density) * t;

    // The end and the start are means over the lights that give them, by the part each has in the blend.
    const float coming = other.endPart * t;
    const float whole = this->endPart + (other.endPart - this->endPart) * t;

    if (!(whole > 0.0f)) {
        this->end = 0.0f;
        this->startFraction = 0.0f;
        this->endPart = 0.0f;
        return;
    }

    const float share = coming / whole;
    this->end += (other.end - this->end) * share;
    this->startFraction += (other.startFraction - this->startFraction) * share;
    this->endPart = whole;
}

bool DayNight::LoadLightingBands(int32_t time, CurrentLight* light, const LightParamsRow* params) {
    light->paramsId = params->id;
    light->params = params;

    if (DayNight::LoadLightData(time, light, params)) {
        return true;
    }

    light->diffuse = DayNight::LoadLightIntBand(time, params, 0);
    light->ambient = DayNight::LoadLightIntBand(time, params, 1);
    light->horizonAmbient = light->ambient;
    light->groundAmbient = light->ambient;
    light->skyColors[0] = DayNight::LoadLightIntBand(time, params, 2);
    light->skyColors[1] = DayNight::LoadLightIntBand(time, params, 3);
    light->skyColors[2] = DayNight::LoadLightIntBand(time, params, 4);
    light->skyColors[3] = DayNight::LoadLightIntBand(time, params, 5);
    light->skyColors[4] = DayNight::LoadLightIntBand(time, params, 6);
    light->skyColors[5] = DayNight::LoadLightIntBand(time, params, 7);
    light->ShadowOpacity = DayNight::LoadLightIntBand(time, params, 8);
    light->sunCloudColors[0] = DayNight::LoadLightIntBand(time, params, 9);
    light->givenSun = light->sunCloudColors[0];
    light->sunCloudColors[1] = DayNight::LoadLightIntBand(time, params, 10);
    light->sunCloudColors[2] = DayNight::LoadLightIntBand(time, params, 11);
    light->sunCloudColors[3] = DayNight::LoadLightIntBand(time, params, 12);
    light->sunCloudColors[4] = DayNight::LoadLightIntBand(time, params, 13);
    light->waterColors[0] = DayNight::LoadLightIntBand(time, params, 14);
    light->waterColors[1] = DayNight::LoadLightIntBand(time, params, 15);
    light->waterColors[2] = DayNight::LoadLightIntBand(time, params, 16);
    light->waterColors[3] = DayNight::LoadLightIntBand(time, params, 17);
    light->FogEnd = DayNight::CalcIndividualColorFromDBRec(time, params, 0);
    light->fogStartMul = DayNight::CalcIndividualColorFromDBRec(time, params, 1);

    if (light->fogStartMul < -1.0f) {
        light->fogStartMul = -1.0f;
    } else if (light->fogStartMul > 1.0f) {
        light->fogStartMul = 1.0f;
    }

    light->fogRate = 1.0f;

    if (light->FogEnd > 0.0f) {
        light->givenFog = { light->FogEnd, light->fogStartMul, 0.0f, 1.0f };
    } else {
        light->givenFog = GivenFog();
    }

    light->floatBand2 = DayNight::CalcIndividualColorFromDBRec(time, params, 2);
    light->cloudDensity = DayNight::CalcIndividualColorFromDBRec(time, params, 3);
    light->floatBand4 = DayNight::CalcIndividualColorFromDBRec(time, params, 4);
    light->floatBand5 = DayNight::CalcIndividualColorFromDBRec(time, params, 5);
    light->highlightSky = static_cast<float>(params->highlightSky);
    light->glow = params->glow;
    light->waterShallowAlpha = params->waterShallowAlpha;
    light->waterDeepAlpha = params->waterDeepAlpha;
    light->oceanShallowAlpha = params->oceanShallowAlpha;
    light->oceanDeepAlpha = params->oceanDeepAlpha;
    light->skyboxes[0].m_id = params->lightSkyboxId;
    light->skyboxes[0].m_row = DayNight::SkyboxOfParams(*params);
    light->skyboxes[0].m_weight = 1.0f;
    light->cloudTypeId = params->cloudTypeId;
    light->cloudWeight = 1.0f;
    return false;
}

void DayNight::BlendColors(CurrentLight* dst, const CurrentLight* src, float t) {
    if (t < 0.0f) {
        t = 0.0f;
    } else if (t >= 1.0f) {
        t = 1.0f;
    }

    dst->diffuse = DayNight::InterpColor(dst->diffuse, src->diffuse, t);
    dst->ambient = DayNight::InterpColor(dst->ambient, src->ambient, t);
    dst->horizonAmbient = DayNight::InterpColor(dst->horizonAmbient, src->horizonAmbient, t);
    dst->givenSun = DayNight::InterpColor(dst->givenSun, src->givenSun, t);
    dst->groundAmbient = DayNight::InterpColor(dst->groundAmbient, src->groundAmbient, t);

    if (t >= 0.5f) {
        dst->paramsId = src->paramsId;
        dst->params = src->params;
    }

    for (uint32_t i = 0; i < CurrentLight::NUM_SKY_COLORS; i++) {
        dst->skyColors[i] = DayNight::InterpColor(dst->skyColors[i], src->skyColors[i], t);
    }

    for (uint32_t i = 0; i < CurrentLight::NUM_SUN_CLOUD_COLORS; i++) {
        dst->sunCloudColors[i] = DayNight::InterpColor(dst->sunCloudColors[i], src->sunCloudColors[i], t);
    }

    for (uint32_t i = 0; i < CurrentLight::NUM_WATER_COLORS; i++) {
        dst->waterColors[i] = DayNight::InterpColor(dst->waterColors[i], src->waterColors[i], t);
    }

    dst->FogEnd = (src->FogEnd - dst->FogEnd) * t + dst->FogEnd;
    dst->fogStartMul = (src->fogStartMul - dst->fogStartMul) * t + dst->fogStartMul;
    dst->fogRate = (src->fogRate - dst->fogRate) * t + dst->fogRate;
    dst->givenFog.BlendTowards(src->givenFog, t);
    dst->ShadowOpacity = DayNight::InterpColor(dst->ShadowOpacity, src->ShadowOpacity, t);
    dst->cloudDensity = dst->cloudDensity + (src->cloudDensity - dst->cloudDensity) * t;
    dst->glow = dst->glow + (src->glow - dst->glow) * t;
    dst->waterShallowAlpha = dst->waterShallowAlpha + (src->waterShallowAlpha - dst->waterShallowAlpha) * t;
    dst->waterDeepAlpha = dst->waterDeepAlpha + (src->waterDeepAlpha - dst->waterDeepAlpha) * t;
    dst->oceanShallowAlpha = dst->oceanShallowAlpha + (src->oceanShallowAlpha - dst->oceanShallowAlpha) * t;
    dst->oceanDeepAlpha = t * (src->oceanDeepAlpha - dst->oceanDeepAlpha) + dst->oceanDeepAlpha;
}

void DayNight::LightLoad(TSGrowableArray<LightRef>& lights, int32_t mapId) {
    uint32_t count = 1;

    for (const LightRow& row : g_lightTable.Rows()) {
        const LightRow* light = &row;

        if (light->map == mapId && (light->position[0] != 0.0f || light->position[1] != 0.0f || light->position[2] != 0.0f)) {
            count++;
        }
    }

    BOOL hasDefault = 0;
    lights.SetCount(count);
    uint32_t index = 1;

    for (const LightRow& row : g_lightTable.Rows()) {
        const LightRow* light = &row;

        if (light->map != mapId) {
            continue;
        }

        if (light->position[0] == 0.0f && light->position[1] == 0.0f && light->position[2] == 0.0f) {
            // Of two lights of the whole map the last one of the table counts, and a row of the newer file before
            // one of the 3.3.5 file, whose rows come after it in the table.
            // A row of the newer file whose set has no colours does not take the place of one that has: the light of
            // the map would be none.
            const LightRow* current = hasDefault ? lights.m_data[0].m_rec : nullptr;
            const bool newer = g_lightTable.KindOf(*light) == Formats::SourceKind::Modern;
            const bool currentNewer = current && g_lightTable.KindOf(*current) == Formats::SourceKind::Modern;
            const auto usable = [](const LightRow* row) { return DayNight::ParamsOfLight(*row, 0) != nullptr; };

            if (!current || (newer ? usable(light) || !usable(current) : !currentNewer || !usable(current))) {
                lights.m_data[0].m_rec = light;
            }

            hasDefault = 1;
        } else {
            lights.m_data[index++].m_rec = light;
        }
    }

    if (!hasDefault) {
        lights.m_data[0].m_rec = g_lightTable.Find(LIGHT_ID_DEFAULT);
    }
}

void DayNight::SetFogMode(int32_t mode) {
    if (mode < 2) {
        s_fogMode = mode;
    }
}

int32_t DayNight::GetFogMode() {
    return s_fogMode;
}

void DayNight::DNInfo::ClearZoneLights() {
    for (int32_t i = 0; i < 5; i++) {
        this->nearLightBlend[i] = 0.0f;
        this->nearLight[i] = nullptr;
    }

    this->nearLightCount = 0;
}

float DayNight::CalcFogRate(float fogStart, float fogEnd) {
    static float s_rateRange = 7.0f - 1.5f;

    float farClip = DayNight::g_dnInfo.farClip;

    if (farClip >= 700.0f) {
        farClip = 700.0f;
    }

    float range = farClip - 200.0f;
    float distance = fogEnd - fogStart;

    if (distance <= range) {
        return (1.0f - distance / range) * s_rateRange + 1.5f;
    }

    return 1.5f;
}

void DayNight::CalcColors(int32_t time, CurrentLight* light, const LightParamsRow* params) {
    if (DayNight::LoadLightingBands(time, light, params)) {
        return;
    }

    if (light->FogEnd < 10.0f) {
        light->FogEnd = 10.0f;
    }

    if (s_fogMode == 1) {
        if (light->FogEnd >= 27.777779f) {
            light->fogRate = DayNight::CalcFogRate(light->fogStartMul * light->FogEnd, light->FogEnd);
            light->FogEnd = DayNight::g_dnInfo.farClip;
        }

        if (light->fogStartMul < 0.0f) {
            light->fogStartMul = 0.0f;
        }
    }
}

void DayNight::DNClouds::Callback_GxTex(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    if (command == GxTex_Latch && !level) {
        texelStrideInBytes = 4 * width;
        texels = userArg;
    }
}

static int32_t SkySunGlare(const char* command, const char* arguments) {
    int32_t enable;

    if (sscanf(arguments, "%d", &enable) && enable) {
        ConsoleWrite("SunGlare enabled.  Don't look directly at it.", DEFAULT_COLOR);
        DayNight::g_sunGlare.m_enable = 1;
        DayNight::g_moonGlare.m_enable = 1;
        return 1;
    }

    ConsoleWrite("SunGlare disabled", DEFAULT_COLOR);
    DayNight::g_sunGlare.m_enable = 0;
    DayNight::g_moonGlare.m_enable = 0;
    return 1;
}

void DayNight::SetOverrideLightParamsID(uint32_t id) {
    DayNight::g_dnInfo.overrideLightParamsId = id;

    if (id > 7) {
        DayNight::g_dnInfo.overrideLightParamsId = -1;
    }
}

void DayNight::ClearOverrideLightParamsID() {
    DayNight::g_dnInfo.overrideLightParamsId = -1;
}

DayNight::DNInfo* DayNight::GetInfo() {
    return &DayNight::g_dnInfo;
}

void DayNight::ClearLightFlag(int32_t bit) {
    DayNight::s_lightFlags &= ~(1 << bit);
}

void DayNight::SyncSkyAnimWithTime(DNOverrideSky* sky, int32_t minutes) {
    if (!sky || !sky->m_model || !sky->m_model->IsDrawable(0, 0)) {
        return;
    }

    if (!sky->m_animLengthMs) {
        M2BoneSequenceInfo info;
        sky->m_model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
        sky->m_animLengthMs = info.m_endTime - info.m_startTime;
    }

    uint32_t length = sky->m_animLengthMs;

    if (!length) {
        return;
    }

    if (abs(minutes - static_cast<int32_t>(sky->m_lastTimeOfDay)) >= 2 && (sky->m_flags & LIGHT_SKYBOX_FLAG_FULL_DAY)) {
        float speed = 0.000000011574074f * length;
        uint32_t time = static_cast<uint32_t>(length * (minutes * 0.00069444446f));
        sky->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, time, speed, 1, 1);
    }

    sky->m_lastTimeOfDay = minutes;
}

bool DayNight::LightQE::HasHigherPriority(const LightQE& a, const LightQE& b) {
    if (DayNight::LightQE::s_localSort) {
        return b.dist >= a.dist;
    }

    C3Vector positionB = GetLightPosition(b.subscript);
    C3Vector positionA = GetLightPosition(a.subscript);
    float dx = positionA.x - positionB.x;
    float dy = positionA.y - positionB.y;
    float dz = positionA.z - positionB.z;

    if (CMath::sqrt_(dx * dx + dz * dz + dy * dy) > s_lightMergeDistance) {
        return b.dist <= a.dist;
    }

    return b.subscript->m_rec->falloffStart <= a.subscript->m_rec->falloffStart;
}

void DayNight::DNInfo::AddZoneLight(int32_t lightId, float blend) {
    if (this->nearLightCount >= 5) {
        return;
    }

    const LightRow* light = g_lightTable.Find(lightId);

    if (!light) {
        return;
    }

    this->nearLight[this->nearLightCount] = light;
    this->nearLightBlend[this->nearLightCount++] = blend;
}

void DayNight::ApplyFogSettings(const SMOFog::Fog* fog) {
    float end = DayNight::g_dnInfo.farClip;

    if (end > fog->end) {
        end = fog->end;
    }

    DayNight::g_dnInfo.fogGroup.end = end;
    float start = fog->startScalar * end;
    DayNight::g_dnInfo.fogGroup.start = start;
    DayNight::g_dnInfo.fogGroup.color = fog->color;
    DayNight::g_dnInfo.fogGroup.density = 1.0f;

    if (end < 30.0f) {
        end = 30.0f;
        DayNight::g_dnInfo.fogGroup.end = end;
    }

    if (s_fogMode == 1) {
        DayNight::g_dnInfo.fogGroup.density = DayNight::CalcFogRate(start, end);
        DayNight::g_dnInfo.fogGroup.end = DayNight::g_dnInfo.farClip;

        if (DayNight::g_dnInfo.fogGroup.start < 0.0f) {
            DayNight::g_dnInfo.fogGroup.start = 0.0f;
        }
    }
}

static void InitCloudNoise() {
    for (uint32_t i = 0; i < 256; i++) {
        int32_t value = rand();
        s_cloudNoise[i] = 1.0f - (value * 0.000030518509f + value * 0.000030518509f);
    }

    for (uint32_t i = 0; i < 256; i++) {
        s_cloudFade[i] = (1.0f - cos(i * 0.012271847)) * 0.5f;
    }
}

void DayNight::ColorLerpBytes(CImVector* out, const CImVector* a, const CImVector* b, float t) {
    float blue = b->b < a->b ? a->b - (a->b - b->b) * t : a->b + (b->b - a->b) * t;
    float green = b->g < a->g ? a->g - (a->g - b->g) * t : a->g + (b->g - a->g) * t;
    float red = b->r < a->r ? a->r - (a->r - b->r) * t : a->r + (b->r - a->r) * t;
    out->b = CMath::fint_(blue - 0.5f);
    out->g = CMath::fint_(green - 0.5f);
    out->r = CMath::fint_(red - 0.5f);
    out->a = 0xFF;
}

float DayNight::InterpTable(const C2Vector* table, uint32_t count, float t) {
    float value;

    if (t >= 0.0f) {
        value = t < 1.0f ? t : 1.0f;
    } else {
        value = 0.0f;
    }

    uint32_t index = 0;

    while (index < count && value > table[index].x) {
        index++;
    }

    uint32_t prev;

    if (index == count) {
        index = 0;
        prev = count - 1;
    } else if (index) {
        prev = index - 1;
    } else {
        prev = count - 1;
    }

    float range = table[index].x - table[prev].x;

    if (fabs(range) < 0.001f) {
        return table[prev].y;
    }

    if (range < 0.0f) {
        range += 1.0f;
    }

    float offset = value - table[prev].x;

    if (offset < 0.0f) {
        offset += 1.0f;
    }

    float fraction = offset / range;
    float from = table[prev].y;
    float to = table[index].y;

    if (to < from) {
        return from - fraction * (from - to);
    }

    return fraction * (to - from) + from;
}

void DayNight::BlendOutputs(CurrentLight* dst, const CurrentLight* src, float t) {
    CImVector color;

    DayNight::ColorLerpBytes(&color, &dst->ambient, &src->ambient, t);
    dst->ambient = color;
    DayNight::ColorLerpBytes(&color, &dst->horizonAmbient, &src->horizonAmbient, t);
    dst->horizonAmbient = color;
    DayNight::ColorLerpBytes(&color, &dst->givenSun, &src->givenSun, t);
    dst->givenSun = color;
    DayNight::ColorLerpBytes(&color, &dst->groundAmbient, &src->groundAmbient, t);
    dst->groundAmbient = color;

    if (t >= 0.5f) {
        dst->lightId = src->lightId;
        dst->paramsId = src->paramsId;
        dst->params = src->params;
    }

    DayNight::ColorLerpBytes(&color, &dst->diffuse, &src->diffuse, t);
    dst->diffuse = color;
    DayNight::ColorLerpBytes(&color, &dst->ShadowOpacity, &src->ShadowOpacity, t);
    dst->ShadowOpacity = color;

    for (int32_t i = 0; i < 6; i++) {
        DayNight::ColorLerpBytes(&color, &dst->skyColors[i], &src->skyColors[i], t);
        dst->skyColors[i] = color;
    }

    dst->FogEnd = src->FogEnd < dst->FogEnd ? dst->FogEnd - (dst->FogEnd - src->FogEnd) * t : dst->FogEnd + (src->FogEnd - dst->FogEnd) * t;
    dst->fogStartMul = src->fogStartMul < dst->fogStartMul ? dst->fogStartMul - (dst->fogStartMul - src->fogStartMul) * t : dst->fogStartMul + (src->fogStartMul - dst->fogStartMul) * t;
    dst->fogRate = src->fogRate < dst->fogRate ? dst->fogRate - (dst->fogRate - src->fogRate) * t : dst->fogRate + (src->fogRate - dst->fogRate) * t;
    dst->givenFog.BlendTowards(src->givenFog, t);
    dst->highlightSky = src->highlightSky < dst->highlightSky ? dst->highlightSky - (dst->highlightSky - src->highlightSky) * t : dst->highlightSky + (src->highlightSky - dst->highlightSky) * t;

    for (int32_t i = 0; i < 5; i++) {
        DayNight::ColorLerpBytes(&color, &dst->sunCloudColors[i], &src->sunCloudColors[i], t);
        dst->sunCloudColors[i] = color;
    }

    for (int32_t i = 0; i < 4; i++) {
        DayNight::ColorLerpBytes(&color, &dst->waterColors[i], &src->waterColors[i], t);
        dst->waterColors[i] = color;
    }

    dst->cloudDensity = src->cloudDensity < dst->cloudDensity ? dst->cloudDensity - (dst->cloudDensity - src->cloudDensity) * t : dst->cloudDensity + (src->cloudDensity - dst->cloudDensity) * t;
    dst->glow = src->glow < dst->glow ? dst->glow - (dst->glow - src->glow) * t : dst->glow + (src->glow - dst->glow) * t;
    dst->waterShallowAlpha = src->waterShallowAlpha < dst->waterShallowAlpha ? dst->waterShallowAlpha - (dst->waterShallowAlpha - src->waterShallowAlpha) * t : dst->waterShallowAlpha + (src->waterShallowAlpha - dst->waterShallowAlpha) * t;
    dst->waterDeepAlpha = src->waterDeepAlpha < dst->waterDeepAlpha ? dst->waterDeepAlpha - (dst->waterDeepAlpha - src->waterDeepAlpha) * t : dst->waterDeepAlpha + (src->waterDeepAlpha - dst->waterDeepAlpha) * t;
    dst->oceanShallowAlpha = src->oceanShallowAlpha < dst->oceanShallowAlpha ? dst->oceanShallowAlpha - (dst->oceanShallowAlpha - src->oceanShallowAlpha) * t : dst->oceanShallowAlpha + (src->oceanShallowAlpha - dst->oceanShallowAlpha) * t;
    dst->oceanDeepAlpha = src->oceanDeepAlpha < dst->oceanDeepAlpha ? dst->oceanDeepAlpha - (dst->oceanDeepAlpha - src->oceanDeepAlpha) * t : dst->oceanDeepAlpha + (src->oceanDeepAlpha - dst->oceanDeepAlpha) * t;

    uint32_t skyboxId = src->skyboxes[0].m_id;
    const LightSkyboxRow* skyboxRow = src->skyboxes[0].m_row;

    if (skyboxId && t > 0.0f) {
        for (int32_t i = 0; i < 3; i++) {
            CurrentLight::SkyboxBlend& skybox = dst->skyboxes[i];

            if (skybox.m_id == skyboxId && skybox.m_row == skyboxRow) {
                skybox.m_weight += t;

                if (skybox.m_weight > 1.0f) {
                    skybox.m_weight = 1.0f;
                }

                break;
            }

            if (!skybox.m_id) {
                skybox.m_weight = t;
                skybox.m_id = skyboxId;
                skybox.m_row = skyboxRow;
                break;
            }
        }
    }

    dst->cloudWeight = t;
    dst->cloudTypeId = src->cloudTypeId;
}

CImVector DayNight::DarkenColor(CImVector color, float scale) {
    C3Vector rgb(color.r * (1.0f / 255.0f), color.g * (1.0f / 255.0f), (1.0f / 255.0f) * color.b);
    C3Vector hsv(0.0f, 0.0f, 0.0f);
    RGBtoHSV(rgb, hsv);
    hsv.z = hsv.z * scale;
    HSVtoRGB(hsv, rgb);

    CImVector result;
    result = rgb;
    return result;
}

void DayNight::ClearOverrideFog() {
    if (s_fogOverride) {
        DayNight::g_dnInfo.bands.FogEnd = s_savedFogEnd;
        DayNight::g_dnInfo.bands.skyColors[5] = s_savedSkyFog;
        DayNight::g_dnInfo.bands.fogStartMul = s_savedFogStartMul;
        DayNight::g_dnInfo.showSky = s_savedShowSky;
        s_fogOverride = 0;
        DayNight::g_dnInfo.bands.fogRate = s_savedFogRate;
    }
}

void DayNight::SetOverrideFog(float startScalar, float end, CImVector color, BOOL showSky) {
    if (!s_fogOverride) {
        s_savedFogEnd = DayNight::g_dnInfo.bands.FogEnd;
        s_savedSkyFog = DayNight::g_dnInfo.bands.skyColors[5];
        s_savedFogStartMul = DayNight::g_dnInfo.bands.fogStartMul;
        s_savedShowSky = DayNight::g_dnInfo.showSky;
        s_savedFogRate = DayNight::g_dnInfo.bands.fogRate;
    }

    s_overrideFogEnd = end;
    s_overrideFogStart = startScalar;
    s_overrideFogRate = DayNight::CalcFogRate(startScalar * end, end);
    s_overrideFogColor = color;
    DayNight::g_dnInfo.showSky = showSky;
    s_fogOverride = 1;
}

DayNight::CurrentLight& DayNight::CurrentLight::operator=(const CurrentLight& source) {
    this->ambient = source.ambient;
    this->diffuse = source.diffuse;
    this->ShadowOpacity = source.ShadowOpacity;
    for (uint32_t i = 0; i < NUM_SKY_COLORS; i++) {
        this->skyColors[i] = source.skyColors[i];
    }

    for (uint32_t i = 0; i < NUM_SUN_CLOUD_COLORS; i++) {
        this->sunCloudColors[i] = source.sunCloudColors[i];
    }

    for (uint32_t i = 0; i < NUM_WATER_COLORS; i++) {
        this->waterColors[i] = source.waterColors[i];
    }

    this->FogEnd = source.FogEnd;
    this->fogStartMul = source.fogStartMul;
    this->fogRate = source.fogRate;
    this->highlightSky = source.highlightSky;
    this->glow = source.glow;
    this->floatBand2 = source.floatBand2;
    this->cloudDensity = source.cloudDensity;
    this->floatBand4 = source.floatBand4;
    this->floatBand5 = source.floatBand5;
    this->waterShallowAlpha = source.waterShallowAlpha;
    this->waterDeepAlpha = source.waterDeepAlpha;
    this->oceanShallowAlpha = source.oceanShallowAlpha;
    this->oceanDeepAlpha = source.oceanDeepAlpha;
    this->skyboxes[0] = source.skyboxes[0];
    this->skyboxes[1] = source.skyboxes[1];
    this->skyboxes[2] = source.skyboxes[2];
    this->cloudTypeId = source.cloudTypeId;
    this->cloudWeight = source.cloudWeight;
    this->horizonAmbient = source.horizonAmbient;
    this->givenSun = source.givenSun;
    this->groundAmbient = source.groundAmbient;
    this->lightId = source.lightId;
    this->paramsId = source.paramsId;
    this->params = source.params;
    this->givenFog = source.givenFog;
    return *this;
}

void __stdcall DayNight::DNClouds::Collide(const C3Vector& origin, const C3Vector* dir, C3Vector* out) {
    STORM_ASSERT(origin.x == 0 && origin.y == 0 && origin.z == 0);

    float offset = -cos(0.7853981852531433);
    float r0;
    float r1;
    CMath::solvequad_(dir->x * dir->x + dir->y * dir->y + dir->z * dir->z, -offset * dir->z + -offset * dir->z, offset * offset - 1.0f, r0, r1);

    float x = dir->x * r1 + origin.x + DayNight::g_dnInfo.cameraPos.x;
    float y = dir->y * r1 + origin.y + DayNight::g_dnInfo.cameraPos.y;
    float z = r1 * dir->z + origin.z + DayNight::g_dnInfo.cameraPos.z;
    out->x = x;
    out->y = y;
    out->z = z;
}

void DayNight::DNClouds::SetSharpness(float sharpness) {
    this->m_sharpness = sharpness;

    float exponent = 0.0f;
    float step = (255 - this->m_density) * 0.00390625f;

    for (uint32_t i = 0; i < 256; i++) {
        s_cloudSharpness[i] = static_cast<uint8_t>(255.0 - pow(static_cast<double>(this->m_sharpness), static_cast<double>(exponent)) * 255.0);
        exponent += step;
    }
}

void DayNight::DNPlanet::GenGeometry(C3Vector* verts, C2Vector* texCoords, CImVector* colors, uint16_t* indices, uint32_t* vertCount, uint32_t* indexCount) {
    static C3Vector s_verts[6] = { C3Vector(0.0f, -0.5f, 0.5f), C3Vector(0.0f, 0.5f, 0.5f), C3Vector(0.0f, -0.5f, -0.5f), C3Vector(0.0f, 0.5f, -0.5f), C3Vector(0.0f, -0.5f, 99.0f), C3Vector(0.0f, 0.5f, 99.0f) };
    static C2Vector s_texCoords[6] = { C2Vector(0.0f, 0.0f), C2Vector(1.0f, 0.0f), C2Vector(0.0f, 1.0f), C2Vector(1.0f, 1.0f), C2Vector(0.0f, 99.0f), C2Vector(1.0f, 99.0f) };

    for (uint32_t i = 0; i < 6; i++) {
        float scale = this->m_scale;
        verts[i] = C3Vector(s_verts[i].x * scale, s_verts[i].y * scale, scale * s_verts[i].z);
        texCoords[i] = s_texCoords[i];
        colors[i] = this->m_color;
    }

    *vertCount = 4;
    memcpy(indices, s_planetIndices, sizeof(s_planetIndices));
    *indexCount = 4;
}

void DayNight::DNPlanet::ClipGeometry(C3Vector* verts, C2Vector* texCoords, CImVector* colors, uint16_t* indices, uint32_t* vertCount, uint32_t* indexCount) {
    *vertCount = 0;

    float dz = this->m_pos.z - DayNight::g_dnInfo.cameraPos.z;
    float top = verts[0].z + dz;
    float bottom = verts[2].z + dz;

    if (top > 0.0f && bottom > 0.0f) {
        *vertCount = 4;
    } else {
        if (top < 0.0f && bottom < 0.0f) {
            return;
        }

        *vertCount = 4;
        float t = top / (top - bottom);
        float z = (verts[2].z - verts[0].z) * t + verts[0].z;
        verts[2].z = z;
        verts[3].z = z;
        texCoords[2].y = t;
        texCoords[3].y = t;
    }

    float fadeTop = verts[0].z + dz - 0.4f;
    float fadeBottom = verts[2].z + dz - 0.4f;

    if (fadeTop > 0.001f && fadeBottom < 0.001f) {
        *vertCount = 6;
        *indexCount = 6;
        memcpy(indices, s_planetFadeIndices, sizeof(s_planetFadeIndices));

        float t = fadeTop / (fadeTop - fadeBottom);
        float z = (verts[2].z - verts[0].z) * t + verts[0].z;
        float v = t * (texCoords[2].y - texCoords[0].y) + texCoords[0].y;
        verts[4].z = z;
        verts[5].z = z;
        texCoords[4].y = v;
        texCoords[5].y = v;
    }

    for (uint32_t i = 0; i < *vertCount; i++) {
        float fade = dz + verts[i].z - 0.4f;

        if (fade < 0.001f) {
            float alpha = (0.4f + fade) * 2.5f;

            if (alpha < 0.0f) {
                alpha = 0.0f;
            } else if (alpha >= 1.0f) {
                alpha = 1.0f;
            }

            colors[i].a = static_cast<uint8_t>(alpha * 255.0f);
        }
    }
}

void DayNight::DNStars::Update() {
    this->m_position = DayNight::g_dnInfo.cameraPos;
    this->m_color.a = static_cast<uint8_t>(DayNight::InterpTable(s_starFadeTable, 4, DayNight::g_dnInfo.dayProgression) * 254.0f + 1.0f);
}

void DayNight::InitSunGlare() {
    DayNight::g_sunGlare.Initialize("Textures\\sunGlare.blp");
    DayNight::g_sunGlare.m_baseScale = 1.0f;
    DayNight::g_sunGlare.m_planet = &DayNight::g_planets.m_sun;
    DayNight::g_sunGlare.m_fadeOutRate = 1.5151515f;
    DayNight::g_sunGlare.m_enable = 1;
    DayNight::g_sunGlare.m_skipOcclusionOnce = 1;
    DayNight::g_sunGlare.m_fadeInRate = 4.0f;
    DayNight::g_sunGlare.m_alphaRange.l = 0.5f;
    DayNight::g_sunGlare.m_alphaRange.h = 1.0f;
    DayNight::g_sunGlare.m_scaleRange.l = 3.0f;
    DayNight::g_sunGlare.m_scaleRange.h = 20.0f;
    DayNight::g_sunGlare.m_minDot = 0.7f;
    DayNight::g_sunGlare.m_screenGlow = 0.0f;
    DayNight::g_sunGlare.m_alphaCurve[0].m_time = 0.27083334f;
    DayNight::g_sunGlare.m_alphaCurve[0].m_value = 0.0f;
    DayNight::g_sunGlare.m_alphaCurve[1].m_time = 0.3125f;
    DayNight::g_sunGlare.m_alphaCurve[1].m_value = 1.0f;
    DayNight::g_sunGlare.m_alphaCurve[2].m_time = 0.8125f;
    DayNight::g_sunGlare.m_alphaCurve[2].m_value = 1.0f;
    DayNight::g_sunGlare.m_alphaCurve[3].m_time = 0.875f;
    DayNight::g_sunGlare.m_alphaCurve[3].m_value = 0.0f;
}

void DayNight::InitMoonGlare() {
    DayNight::g_moonGlare.Initialize("Textures\\moonGlare.blp");
    DayNight::g_moonGlare.m_baseScale = 2.0f;
    DayNight::g_moonGlare.m_planet = &DayNight::g_planets.m_moon;
    DayNight::g_moonGlare.m_fadeOutRate = 1.5151515f;
    DayNight::g_moonGlare.m_enable = 1;
    DayNight::g_moonGlare.m_skipOcclusionOnce = 1;
    DayNight::g_moonGlare.m_fadeInRate = 3.030303f;
    DayNight::g_moonGlare.m_alphaRange.l = 0.1f;
    DayNight::g_moonGlare.m_alphaRange.h = 1.0f;
    DayNight::g_moonGlare.m_scaleRange.l = 1.0f;
    DayNight::g_moonGlare.m_scaleRange.h = 1.0f;
    DayNight::g_moonGlare.m_minDot = 0.7f;
    DayNight::g_moonGlare.m_alphaCurve[0].m_time = 0.083333336f;
    DayNight::g_moonGlare.m_alphaCurve[0].m_value = 1.0f;
    DayNight::g_moonGlare.m_alphaCurve[1].m_time = 0.13541667f;
    DayNight::g_moonGlare.m_alphaCurve[1].m_value = 0.0f;
    DayNight::g_moonGlare.m_alphaCurve[2].m_time = 0.94791669f;
    DayNight::g_moonGlare.m_alphaCurve[2].m_value = 0.0f;
    DayNight::g_moonGlare.m_alphaCurve[3].m_time = 0.99930561f;
    DayNight::g_moonGlare.m_alphaCurve[3].m_value = 1.0f;
    DayNight::g_moonGlare.m_screenGlow = 0.0f;
}

DayNight::CurrentLight::CurrentLight() {
    this->skyboxes[0].m_weight = 0.0f;
    this->skyboxes[1].m_weight = 0.0f;
    this->skyboxes[0].m_id = 0;
    this->skyboxes[2].m_weight = 0.0f;
    this->skyboxes[1].m_id = 0;
    this->skyboxes[2].m_id = 0;
    this->cloudWeight = 0.0f;
    this->cloudTypeId = 0;
    this->FogEnd = 0.0f;
    this->fogStartMul = 0.0f;
    this->fogRate = 0.0f;
    this->highlightSky = 0.0f;
    this->glow = 0.0f;
    this->floatBand2 = 0.0f;
    this->cloudDensity = 0.0f;
    this->floatBand4 = 0.0f;
    this->floatBand5 = 0.0f;
    this->waterShallowAlpha = 0.0f;
    this->waterDeepAlpha = 0.0f;
    this->oceanShallowAlpha = 0.0f;
    this->oceanDeepAlpha = 0.0f;
}

bool DayNight::BlendAreaLightColors(CurrentLight* dst, const LightRow* light, int32_t underwater) {
    const LightSets sets = DayNight::SetsOfLight(*light, underwater != 0);

    if (!sets.clear) {
        return false;
    }

    float progression = DayNight::g_dnInfo.dayProgression * 2880.0f;
    int32_t time = CMath::fint_(progression - 0.5f);
    DayNight::CalcColors(time, dst, sets.clear);

    if (DayNight::g_dnInfo.stormBlend > 0.0f && sets.storm) {
        CurrentLight storm;
        progression = DayNight::g_dnInfo.dayProgression * 2880.0f;
        time = CMath::fint_(progression - 0.5f);
        DayNight::CalcColors(time, &storm, sets.storm);
        DayNight::BlendColors(dst, &storm, DayNight::g_dnInfo.stormBlend);
    }

    dst->lightId = light->id;
    return true;
}

/** Notes that a light went over what was blended so far by a part from 0 to 1: less is left of all the others. */
static void NoteBlend(const LightRow* light, float part, const DayNight::CurrentLight& colors) {
    for (BlendedLight& blended : s_blendedLights) {
        blended.share *= 1.0f - part;
    }

    s_blendedLights.push_back({ light, part, colors.lightId, colors.params });
    s_baseLeft *= 1.0f - part;
}

void DayNight::BlendAreaLight(CurrentLight* dst, const LightRow* light, int32_t underwater, float maxFade) {
    CurrentLight blend;

    if (!DayNight::BlendAreaLightColors(&blend, light, underwater)) {
        return;
    }

    float dx = DayNight::g_dnInfo.lightRefPos.x - light->position[0];
    float dy = DayNight::g_dnInfo.lightRefPos.y - light->position[1];
    float dz = DayNight::g_dnInfo.lightRefPos.z - light->position[2];
    float distance = CMath::sqrt_(dx * dx + dz * dz + dy * dy);
    float weight = 1.0f;

    if (light->falloffStart < distance) {
        float fade = 1.0f - (distance - light->falloffStart) / (light->falloffEnd - light->falloffStart);
        weight = fade >= 0.0f ? fade : 0.0f;
    }

    const float part = maxFade <= weight ? maxFade : weight;
    DayNight::BlendOutputs(dst, &blend, part);
    NoteBlend(light, part, blend);
}

void DayNight::BlendZoneLight(CurrentLight* dst, const LightRow* light, int32_t underwater, float maxFade, float distPct) {
    CurrentLight blend;

    if (!DayNight::BlendAreaLightColors(&blend, light, underwater)) {
        return;
    }

    float fade = (100.0f - distPct) * 0.01f;
    float weight;

    if (fade <= 0.0f) {
        weight = 1.0f;
    } else {
        weight = 1.0f - fade;

        if (weight < 0.0f) {
            weight = 0.0f;
        }
    }

    const float part = maxFade <= weight ? maxFade : weight;
    DayNight::BlendOutputs(dst, &blend, part);
    // The row may be that of a sphere too: what the sphere has left is told apart.
    NoteBlend(nullptr, part, blend);
}

void DayNight::SetLightColors() {
    DNInfo& info = DayNight::g_dnInfo;
    const CurrentLight& bands = info.bands;

    info.light1.diffuse = bands.diffuse;

    CImVector toDiffuse;
    toDiffuse.b = static_cast<uint8_t>(bands.ambient.b + ((static_cast<uint32_t>(bands.diffuse.b - bands.ambient.b) << 7) >> 8));
    toDiffuse.g = static_cast<uint8_t>(bands.ambient.g + ((static_cast<uint32_t>(bands.diffuse.g - bands.ambient.g) << 7) >> 8));
    toDiffuse.r = static_cast<uint8_t>(bands.ambient.r + ((static_cast<uint32_t>(bands.diffuse.r - bands.ambient.r) << 7) >> 8));
    uint32_t mid = *reinterpret_cast<uint32_t*>(&toDiffuse);
    uint32_t sum = mid + 0xFF101010;
    uint32_t carry = (mid ^ 0xFF101010 ^ sum) & 0x01010100;
    uint32_t bright = (sum - carry) | (carry - (carry >> 8));

    CImVector toAmbient;
    toAmbient.b = static_cast<uint8_t>(bands.diffuse.b + ((static_cast<uint32_t>(bands.ambient.b - bands.diffuse.b) << 7) >> 8));
    toAmbient.g = static_cast<uint8_t>(bands.diffuse.g + ((static_cast<uint32_t>(bands.ambient.g - bands.diffuse.g) << 7) >> 8));
    toAmbient.r = static_cast<uint8_t>(bands.diffuse.r + ((static_cast<uint32_t>(bands.ambient.r - bands.diffuse.r) << 7) >> 8));

    info.light0.dir = info.light1.dir;
    info.light1.ambient = bands.ambient;
    *reinterpret_cast<uint32_t*>(&info.light1.mid1) = bright;
    info.light1.mid0 = toAmbient;
    info.light0.mid0 = info.light1.mid0;
    info.light0.desaturatedAmbient.x = info.light1.desaturatedAmbient.x;
    info.light0.desaturatedAmbient.y = info.light1.desaturatedAmbient.y;
    info.light0.desaturatedAmbient.z = info.light1.desaturatedAmbient.z;
    info.light0.desaturatedAmbient.w = info.light1.desaturatedAmbient.w;
    info.light0.diffuse = bands.diffuse;
    info.light0.ambient = bands.ambient;

    CImVector shadow;
    shadow.b = static_cast<uint8_t>((85 * (bands.ambient.b + 3)) >> 8);
    shadow.g = static_cast<uint8_t>((85 * (bands.ambient.g + 3)) >> 8);
    shadow.r = static_cast<uint8_t>((85 * (bands.ambient.r + 3)) >> 8);
    shadow.a = bands.ambient.a;
    info.shadowColor = shadow;
    info.shadowColor.a = bands.ShadowOpacity.r;
    info.light0.mid1 = info.light1.mid1;

    C3Vector rgb(bands.ambient.r * (1.0f / 255.0f), bands.ambient.g * (1.0f / 255.0f), (1.0f / 255.0f) * bands.ambient.b);
    C3Vector hsv(0.0f, 0.0f, 0.0f);
    RGBtoHSV(rgb, hsv);
    hsv.y = hsv.y * SATURATION_SCALE;
    hsv.z = hsv.z * VALUE_SCALE;
    HSVtoRGB(hsv, rgb);
    info.light1.desaturatedAmbient.x = rgb.x;
    info.light1.desaturatedAmbient.y = rgb.y;
    info.light1.desaturatedAmbient.z = rgb.z;
    info.light1.desaturatedAmbient.w = 1.0f;
}

static void ApplyFogColorBlend(DNFogInfo* fog) {
    fog->start = DayNight::s_glowBlend * fog->start;
    fog->end = fog->end * DayNight::s_glowBlend;
    fog->density = fog->density * DayNight::s_glowBlend;
    fog->color = DayNight::InterpColor(fog->color, s_glowColor, 1.0f - DayNight::s_glowBlend);
}

static void ApplyFogEclipse(DNFogInfo* fog) {
    uint8_t scale = CMath::ftol_round_0_255_((1.0f - s_eclipseAmount) * 255.0f);
    fog->color.r = static_cast<uint8_t>((fog->color.r * scale + 255) >> 8);
    fog->color.g = static_cast<uint8_t>((fog->color.g * scale + 255) >> 8);
    fog->color.b = static_cast<uint8_t>((fog->color.b * scale + 255) >> 8);
}

C3Vector DayNight::SunDirection(float dayProgression) {
    static C2Vector s_elevationTable[4] = { C2Vector(0.0f, 2.2165682f), C2Vector(0.25f, 1.9198623f), C2Vector(0.5f, 2.2165682f), C2Vector(0.75f, 1.9198623f) };
    static C2Vector s_azimuthTable[4] = { C2Vector(0.0f, 3.926991f), C2Vector(0.25f, 3.926991f), C2Vector(0.5f, 3.926991f), C2Vector(0.75f, 3.926991f) };

    float elevation = DayNight::InterpTable(s_elevationTable, 4, dayProgression);
    float azimuth = DayNight::InterpTable(s_azimuthTable, 4, dayProgression);
    float sinElevation = CMath::sin_(elevation);
    float cosElevation = CMath::cos_(elevation);
    float sinAzimuth = CMath::sin_(azimuth);
    float cosAzimuth = CMath::cos_(azimuth);

    C3Vector direction;
    direction.x = cosAzimuth * sinElevation;
    direction.y = sinElevation * sinAzimuth;
    direction.z = cosElevation;
    return direction;
}

void DayNight::SetDirection() {
    DayNight::g_dnInfo.light1.dir = DayNight::SunDirection(DayNight::g_dnInfo.dayProgression);
}

void DayNight::SetPlanets() {
    static C2Vector s_sunTheta[5] = { C2Vector(SUNRISE, 1.7453293f), C2Vector(0.49652779f, 0.087266468f), C2Vector(NOON, 0.087266468f), C2Vector(0.50347221f, 0.087266468f), C2Vector(SUNSET, 1.7453293f) };
    static C2Vector s_sunPhi[3] = { C2Vector(SUNRISE, 0.78539819f), C2Vector(NOON, 0.78539819f), C2Vector(SUNSET, 0.78539819f) };
    static C2Vector s_moonTheta[5] = { C2Vector(MIDNIGHT, 0.61086524f), C2Vector(0.0034722222f, 0.61086524f), C2Vector(MOONSET, 1.7453293f), C2Vector(MOONRISE, 1.7453293f), C2Vector(0.99652779f, 0.61086524f) };
    static C2Vector s_moonPhi[3] = { C2Vector(MIDNIGHT, 0.78539819f), C2Vector(MOONSET, 0.78539819f), C2Vector(MOONRISE, 0.78539819f) };
    static C2Vector s_moon2Theta[5] = { C2Vector(MIDNIGHT, 0.61086524f), C2Vector(0.0034722222f, 0.61086524f), C2Vector(MOONSET, 1.7453293f), C2Vector(MOONRISE, 1.7453293f), C2Vector(0.99652779f, 0.61086524f) };
    static C2Vector s_moon2Phi[3] = { C2Vector(MIDNIGHT, 2.3561945f), C2Vector(MOONSET, 2.6179938f), C2Vector(MOONRISE, 2.8797934f) };
    static C2Vector s_sunScale[4] = { C2Vector(0.25f, 2.0f), C2Vector(0.28125f, 1.0f), C2Vector(0.84375f, 1.0f), C2Vector(0.875f, 2.0f) };
    static C2Vector s_moonScale[4] = { C2Vector(0.041666672f, 1.0f), C2Vector(MOONSET, 1.5f), C2Vector(MOONRISE, 1.5f), C2Vector(0.99930561f, 1.0f) };

    DNInfo& info = DayNight::g_dnInfo;
    DNPlanets& planets = DayNight::g_planets;

    float theta = DayNight::InterpTable(s_sunTheta, 5, info.dayProgression);
    float phi = DayNight::InterpTable(s_sunPhi, 3, info.dayProgression);
    float sinTheta = CMath::sin_(theta);
    float cosTheta = CMath::cos_(theta);
    float sinPhi = CMath::sin_(phi);
    float cosPhi = CMath::cos_(phi);
    float x = cosPhi * sinTheta;
    float y = sinTheta * sinPhi;
    float scale = 12.0f / CMath::sqrt_(x * x + cosTheta * cosTheta + y * y);
    planets.m_sun.m_pos.x = x * scale + info.cameraPos.x;
    planets.m_sun.m_pos.y = y * scale + info.cameraPos.y;
    planets.m_sun.m_pos.z = cosTheta * scale + info.cameraPos.z;
    planets.m_sun.m_scale = DayNight::InterpTable(s_sunScale, 4, info.dayProgression) * planets.m_sun.m_baseScale;
    DayNight::g_sunGlare.m_position = planets.m_sun.m_pos;

    theta = DayNight::InterpTable(s_moonTheta, 5, info.dayProgression);
    phi = DayNight::InterpTable(s_moonPhi, 3, info.dayProgression);
    sinTheta = CMath::sin_(theta);
    cosTheta = CMath::cos_(theta);
    sinPhi = CMath::sin_(phi);
    cosPhi = CMath::cos_(phi);
    x = cosPhi * sinTheta;
    y = sinTheta * sinPhi;
    scale = 12.0f / CMath::sqrt_(cosTheta * cosTheta + y * y + x * x);
    planets.m_moon.m_pos.x = x * scale + info.cameraPos.x;
    planets.m_moon.m_pos.y = y * scale + info.cameraPos.y;
    planets.m_moon.m_pos.z = cosTheta * scale + info.cameraPos.z;
    planets.m_moon.m_scale = DayNight::InterpTable(s_moonScale, 4, info.dayProgression) * planets.m_moon.m_baseScale;
    DayNight::g_moonGlare.m_scaleRange.l = planets.m_moon.m_scale;
    DayNight::g_moonGlare.m_position = planets.m_moon.m_pos;
    DayNight::g_moonGlare.m_scaleRange.h = planets.m_moon.m_scale;

    int32_t day = CMath::fint_(info.day * 65536.0f - 0.5f);
    int32_t progression = CMath::fint_(info.dayProgression * 65536.0f - 0.5f);
    int32_t total = progression + day;
    int32_t cycleStart = CMath::fint_(floorf((info.day + info.dayProgression) / planets.m_moon2.m_period) * planets.m_moon2.m_period * 65536.0f - 0.5f);

    if (cycleStart >= total) {
        cycleStart = total;
    }

    float cycle = (total - cycleStart) * 0.000015258789f / planets.m_moon2.m_period;
    theta = DayNight::InterpTable(s_moon2Theta, 5, cycle);
    phi = DayNight::InterpTable(s_moon2Phi, 3, cycle);
    sinTheta = CMath::sin_(theta);
    cosTheta = CMath::cos_(theta);
    sinPhi = CMath::sin_(phi);
    cosPhi = CMath::cos_(phi);
    x = cosPhi * sinTheta;
    y = sinTheta * sinPhi;
    scale = 12.0f / CMath::sqrt_(y * y + x * x + cosTheta * cosTheta);
    planets.m_moon2.m_pos.x = x * scale + info.cameraPos.x;
    planets.m_moon2.m_pos.y = y * scale + info.cameraPos.y;
    planets.m_moon2.m_pos.z = cosTheta * scale + info.cameraPos.z;
    planets.m_moon2.m_scale = DayNight::InterpTable(s_moonScale, 4, cycle) * planets.m_moon2.m_baseScale;

    float time = info.dayProgression;

    if (time >= SUNRISE && time < NOON) {
        info.sunMoonPath = (time - SUNRISE) * 3.6923077f;
        return;
    }

    if (time >= NOON && time < SUNSET) {
        info.sunMoonPath = 1.0f - (time - NOON) * 2.5263159f;
    } else if (time >= MOONRISE && time < DAYEND) {
        info.sunMoonPath = (time - MOONRISE) * 12.000003f;
    } else if (time >= MIDNIGHT && time < MOONSET) {
        info.sunMoonPath = 1.0f - time * 6.0f;
    } else {
        info.sunMoonPath = 0.0f;
    }
}

void DayNight::DNClouds::WorldToTexture(const C3Vector* world, C2Vector* uv) {
    C3Vector dir;
    dir.x = world->x - DayNight::g_dnInfo.cameraPos.x;
    dir.y = world->y - DayNight::g_dnInfo.cameraPos.y;
    dir.z = static_cast<float>(world->z - DayNight::g_dnInfo.cameraPos.z - -cos(0.7853981852531433));

    C3Vector up(0.0f, 0.0f, 1.0f);
    float angle = static_cast<float>(acos((dir.x * up.x + dir.y * up.y + dir.z * up.z) / (CMath::sqrt_(dir.SquaredMag()) * CMath::sqrt_(up.SquaredMag()))));

    if (angle > 0.78539819f) {
        angle = 0.78539819f;
    }

    float radius = angle * 1.2732395f * 0.5f;
    float length = CMath::sqrt_(dir.x * dir.x + dir.y * dir.y);
    float nx;
    float ny;

    if (length <= 0.000009999999f) {
        ny = 0.0f;
        nx = 0.0f;
    } else {
        float inv = 1.0f / length;
        nx = dir.x * inv;
        ny = dir.y * inv;
    }

    uv->x = (nx * radius + 0.5f) * this->m_size;
    uv->y = (radius * ny + 0.5f) * this->m_size;
}

float DayNight::DNClouds::GetDensity(const C3Vector* position, float scale) {
    if (!this->m_enabled) {
        return 0.0f;
    }

    C2Vector uv;
    uv.x = 0.0f;
    uv.y = 0.0f;
    this->WorldToTexture(position, &uv);
    uint32_t max = this->m_size - 1;
    uint32_t x = static_cast<uint32_t>(static_cast<int64_t>(uv.x));
    uint32_t y = static_cast<uint32_t>(static_cast<int64_t>(uv.y));

    if (x > max) {
        x = static_cast<int32_t>(x) < 0 ? 0 : max;
    }

    if (y > max) {
        y = static_cast<int32_t>(y) < 0 ? 0 : max;
    }

    return this->m_densities.m_data[(y << this->m_shift) + x] * ONE_OVER_255;
}

void DayNight::DNClouds::SetupBumpMap(C3Vector* shadeColor, C3Vector* sunColor, C3Vector* baseColor, C3Vector* sunPos, float* intensity) {
    DNInfo& info = DayNight::g_dnInfo;
    C3Vector light;

    if (info.dayProgression < 0.2013889f || info.dayProgression > 0.9236111f) {
        light = DayNight::g_planets.m_moon.m_pos;
    } else {
        light = DayNight::g_planets.m_sun.m_pos;
    }

    C3Vector dir(light.x - info.cameraPos.x, light.y - info.cameraPos.y, light.z - info.cameraPos.z);
    C3Vector origin(0.0f, 0.0f, 0.0f);
    C3Vector hit(0.0f, 0.0f, 0.0f);
    C2Vector uv(0.0f, 0.0f);

    DayNight::DNClouds::Collide(origin, &dir, &hit);
    this->WorldToTexture(&hit, &uv);

    info.cloudSun = uv;
    float inv = 1.0f / this->m_size;
    info.cloudSun.x = inv * uv.x;
    info.cloudSun.y = inv * info.cloudSun.y;

    sunPos->x = uv.x;
    sunPos->y = uv.y;
    sunPos->z = 64.0f;

    *shadeColor = C3Vector(info.bands.sunCloudColors[2]);
    *sunColor = C3Vector(info.bands.sunCloudColors[1]);
    *baseColor = C3Vector(info.bands.sunCloudColors[3]);

    *intensity = DayNight::InterpTable(s_cloudLightCurve, 8, info.dayProgression) * *intensity;
    sunPos->z = info.stormBlend * 192.0f + sunPos->z;
    *intensity = (1.0f - info.stormBlend * 0.75f) * *intensity;
}

void DayNight::DNClouds::UpdateTextureAnimation() {
    struct Octave {
        struct Corner {
            float base;
            float delta;
        };

        uint16_t x;
        uint16_t y;
        uint16_t z;
        uint16_t dx;
        uint16_t dy;
        uint16_t unk0A;
        uint16_t zInt0;
        uint16_t yInt0;
        uint16_t zInt1;
        uint16_t xEnd;
        uint16_t yInt1;
        uint16_t zInt2;
        float amplitude;
        uint32_t perm[4];
        Corner corner[4];
        uint32_t xInt;
        uint32_t cachedXInt;
    };

    DNInfo& info = DayNight::g_dnInfo;

    if (!this->m_enabled) {
        this->m_fullUpdate = 0;
        return;
    }

    if (info.skybox && info.skyboxWeight > 0.99f) {
        this->m_fullUpdate = 0;
        return;
    }

    for (int32_t i = 0; i < 3; i++) {
        if (info.blendSkybox[i] && info.blendSkyboxWeight[i] > 0.99f && !info.blendSkyboxFlags[i]) {
            this->m_fullUpdate = 0;
            return;
        }
    }

    uint32_t rowsPerUpdate = this->m_rowsPerUpdate;

    if (this->m_fullUpdate) {
        this->m_row = 0;
        this->m_rowsPerUpdate = this->m_size;
    }

    this->m_animTime += info.deltaSec;

    float density = info.bands.cloudDensity;

    if (this->m_densityOverride != 0.0f) {
        density = this->m_densityOverride;
    }

    this->m_density = static_cast<uint8_t>((1.0f - density) * 255.0f);

    uint16_t zInt = this->m_animFrame >> 8;
    uint32_t permZ0 = s_cloudPerm[zInt];
    uint32_t permZ1 = s_cloudPerm[(zInt + 1) & 0xFF];

    Octave octaves[5];
    const uint16_t* freq = s_cloudOctaveFreq[this->m_lod];

    for (uint32_t i = 0; i < this->m_octaves; i++) {
        Octave& octave = octaves[i];
        uint16_t f = *freq++;
        octave.dy = f;
        octave.dx = f;
        octave.y = static_cast<uint16_t>(f * static_cast<uint16_t>(this->m_row));
        octave.zInt0 = zInt;
        octave.xEnd = static_cast<uint16_t>((static_cast<int32_t>(f << this->m_shift) >> 8) + zInt + 2);
        octave.zInt2 = zInt + 1;
        octave.zInt1 = zInt;
        octave.z = this->m_animFrame;
        octave.amplitude = 1.0f / (1 << i);
    }

    C3Vector shadeColor(0.0f, 0.0f, 0.0f);
    C3Vector sunColor(0.0f, 0.0f, 0.0f);
    C3Vector baseColor(0.0f, 0.0f, 0.0f);
    C3Vector sunPos(0.0f, 0.0f, 0.0f);
    float intensity = 1.0f;
    this->SetupBumpMap(&shadeColor, &sunColor, &baseColor, &sunPos, &intensity);

    float gradX = 0.0f;
    float gradY = 0.0f;

    for (uint32_t r = 0; r < this->m_rowsPerUpdate; r++) {
        uint32_t row = this->m_row + r;
        uint8_t* densities = this->m_densities.m_data + (row << this->m_shift);
        CImVector* texels = this->m_texels.m_data + (row << this->m_shift);

        for (uint32_t i = 0; i < this->m_octaves; i++) {
            Octave& octave = octaves[i];
            uint16_t y0 = octave.y >> 8;
            octave.yInt0 = y0;
            uint16_t y1 = (y0 + 1) & 0xFF;
            octave.yInt1 = y1;
            octave.perm[0] = s_cloudPerm[(permZ0 + y0) & 0xFF];
            octave.perm[1] = s_cloudPerm[(permZ0 + y1) & 0xFF];
            octave.perm[2] = s_cloudPerm[(permZ1 + y0) & 0xFF];
            octave.perm[3] = s_cloudPerm[(permZ1 + y1) & 0xFF];
            octave.cachedXInt = 0xFFFFFFFF;
            octave.x = this->m_animFrame;
        }

        float prev = 0.0f;
        float sum = 0.0f;
        float rowPos = static_cast<float>(row);

        for (uint32_t col = 0; col < this->m_size; col++) {
            for (uint32_t i = 0; i < this->m_octaves; i++) {
                Octave& octave = octaves[i];
                uint32_t xInt = octave.x >> 8;
                uint32_t xFrac = octave.x & 0xFF;
                octave.xInt = xInt;

                if (xInt != octave.cachedXInt) {
                    octave.cachedXInt = xInt;

                    float v0 = s_cloudNoise[s_cloudPerm[(octave.perm[0] + xInt) & 0xFF]];
                    octave.corner[0].base = v0;
                    octave.corner[0].delta = s_cloudNoise[s_cloudPerm[(octave.perm[0] + xInt + 1) & 0xFF]] - v0;

                    float v1 = s_cloudNoise[s_cloudPerm[(octave.perm[1] + xInt) & 0xFF]];
                    octave.corner[1].base = v1;
                    octave.corner[1].delta = s_cloudNoise[s_cloudPerm[(octave.perm[1] + xInt + 1) & 0xFF]] - v1;

                    float v2 = s_cloudNoise[s_cloudPerm[(octave.perm[2] + xInt) & 0xFF]];
                    octave.corner[2].base = v2;
                    octave.corner[2].delta = s_cloudNoise[s_cloudPerm[(octave.perm[2] + xInt + 1) & 0xFF]] - v2;

                    float v3 = s_cloudNoise[s_cloudPerm[(octave.perm[3] + xInt) & 0xFF]];
                    octave.corner[3].base = v3;
                    octave.corner[3].delta = s_cloudNoise[s_cloudPerm[(octave.perm[3] + xInt + 1) & 0xFF]] - v3;
                }

                float fx = s_cloudFade[xFrac];
                float fy = s_cloudFade[octave.y & 0xFF];
                float a = octave.corner[0].delta * fx + octave.corner[0].base;
                float b = octave.corner[2].delta * fx + octave.corner[2].base;
                float c = octave.corner[1].delta * fx + octave.corner[1].base;
                a = a + (c - a) * fy;
                float d = octave.corner[3].delta * fx + octave.corner[3].base;
                b = b + (d - b) * fy;
                octave.x += octave.dx;
                sum += (a + (b - a) * s_cloudFade[octave.z & 0xFF]) * octave.amplitude;

                if (i == 2) {
                    float scale = static_cast<float>(1 << (this->m_shift - 7));
                    float* prevRow = &this->m_prevRow.m_data[col];
                    gradX = (prev - sum) * scale;
                    gradY = (*prevRow - sum) * scale;
                    *prevRow = sum;
                    prev = sum;
                }
            }

            uint8_t level = static_cast<uint8_t>(CMath::fint_(sum * 64.0f + 128.0f));
            int32_t index = level - this->m_density;
            uint8_t alpha = index < 0 ? 0 : s_cloudSharpness[index];
            densities[col] = alpha;

            if (!alpha) {
                if (col >= 1) {
                    texels[col] = texels[col - 1];
                    texels[col].a = alpha;
                }
            } else {
                float sunX = sunPos.x - static_cast<float>(col);
                float sunY = sunPos.y - rowPos;
                float sunZ = sunPos.z;

                uint8_t shadeLevel = ((static_cast<uint8_t>(0xFF - alpha)) >> 1) + 0x40;
                float shade = shadeLevel * ONE_OVER_255;
                float red = shadeColor.x * shade + baseColor.x;
                float green = shadeColor.y * shade + baseColor.y;
                float blue = shadeColor.z * shade + baseColor.z;

                float sunLengthSq = sunZ * sunZ + sunY * sunY + sunX * sunX;
                uint32_t bits;
                memcpy(&bits, &sunLengthSq, sizeof(bits));
                bits = 0x5F3997BB - ((bits >> 1) & 0x3FFFFFFF);
                float sunInvLength;
                memcpy(&sunInvLength, &bits, sizeof(bits));

                float normalLengthSq = gradY * gradY + gradX * gradX + 1.0f;
                memcpy(&bits, &normalLengthSq, sizeof(bits));
                bits = 0x5F3997BB - ((bits >> 1) & 0x3FFFFFFF);
                float normalInvLength;
                memcpy(&normalInvLength, &bits, sizeof(bits));

                float dot = (sunZ + (gradX * sunX + gradY * sunY)) * (normalInvLength * sunInvLength);

                if (dot > 0.0f) {
                    dot *= intensity;
                    red += sunColor.x * dot;
                    green = sunColor.y * dot + green;
                    blue = dot * sunColor.z + blue;
                }

                if (red > 1.0f) {
                    red = 1.0f;
                }

                if (green > 1.0f) {
                    green = 1.0f;
                }

                if (blue > 1.0f) {
                    blue = 1.0f;
                }

                texels[col].r = static_cast<uint8_t>(CMath::ftol_round_0_255_(red * 255.0f));
                texels[col].g = static_cast<uint8_t>(CMath::ftol_round_0_255_(green * 255.0f));
                texels[col].b = static_cast<uint8_t>(CMath::ftol_round_0_255_(blue * 255.0f));
                texels[col].a = densities[col];
            }

            sum = 0.0f;
        }

        for (uint32_t i = 0; i < this->m_octaves; i++) {
            octaves[i].y += octaves[i].dy;
        }
    }

    CGxTex* gxTex = TextureGetGxTex(this->m_textures[(this->m_texIndex - 1) & 1], 1, nullptr);

    if (gxTex) {
        GxTexUpdate(gxTex, 0, this->m_row, this->m_size, this->m_row + this->m_rowsPerUpdate, 1);
    }

    this->m_row += this->m_rowsPerUpdate;

    if (this->m_row >= this->m_size) {
        uint16_t frame = static_cast<uint16_t>(static_cast<int32_t>(this->m_animSpeed * this->m_animTime));

        if (frame != this->m_animFrame) {
            this->m_animFrame = frame;
            this->m_texIndex = (this->m_texIndex - 1) & 1;
        } else if (this->m_fullUpdate) {
            this->m_texIndex = (this->m_texIndex - 1) & 1;
        }

        this->m_row = 0;
    }

    if (this->m_fullUpdate) {
        this->m_rowsPerUpdate = rowsPerUpdate;
        this->m_fullUpdate = 0;
    }
}

DayNight::DNClouds::DNClouds() {
    InitCloudNoise();
    this->m_animTime = 0.0f;
    this->m_texIndex = 0;
    this->m_fullUpdate = 0;
    this->m_animSpeed = 2.0f;
    this->m_octaves = 4;
    this->m_texFormat = GxTex_Argb8888;
    this->m_rowsPerUpdate = 8;
}

void DayNight::DNSky::SetColors() {
    DNInfo& info = DayNight::g_dnInfo;
    CImVector* colors = this->m_clrVerts.m_data;
    CImVector ramp[6] = {};
    float highlight = DayNight::InterpTable(s_highlightCurve, 6, info.dayProgression) * info.bands.highlightSky;

    if (DayNight::s_lightFlags & DayNight::LIGHT_FLAG_GLOW) {
        for (int32_t i = 0; i < 6; i++) {
            uint8_t fraction = CMath::ftol_round_0_255_((1.0f - DayNight::s_glowBlend) * 255.0f);
            CImVector glow = s_glowColor;

            if (fraction) {
                info.bands.skyColors[i].InterpColor(fraction, &glow);
            }
        }
    }

    for (int32_t i = 0; i < 5; i++) {
        CImVector color;
        DayNight::ColorLerpBytes(&color, &info.bands.skyColors[1 + i], &info.bands.skyColors[1], highlight);
        ramp[1 + i] = color;
    }

    *colors++ = DayNight::DarkenColor(info.bands.skyColors[0], 1.0f);

    float step = -1.0f / static_cast<int32_t>(this->m_sphThetaTess);

    for (int32_t row = 1; row <= 4; row++) {
        float angle = info.faceAngle * 0.15915494f + 0.25f;

        if (angle > 1.0f) {
            angle -= 1.0f;
        }

        for (int32_t i = 0; i < static_cast<int32_t>(this->m_sphThetaTess); i++) {
            if (angle < 0.0f) {
                angle += 1.0f;
            }

            float face = DayNight::InterpTable(s_skyFaceCurve, 6, angle);
            CImVector color;

            if (face >= 0.0f) {
                DayNight::ColorLerpBytes(&color, &info.bands.skyColors[row], &ramp[row], (1.0f - face) * highlight);
            } else {
                CImVector dark;
                DayNight::ColorLerpBytes(&dark, &ramp[row], &info.bands.skyColors[0], highlight * 0.7f);
                DayNight::ColorLerpBytes(&color, &ramp[row], &dark, -face * highlight);
            }

            if (info.flashBlend) {
                CImVector flash = info.flashColor;
                color.InterpColor(info.flashBlend, &flash);
            }

            *colors++ = color;
            angle += step;
        }
    }

    CImVector fog = info.bands.skyColors[5];

    if (info.flashBlend) {
        CImVector flash = info.flashColor;
        fog.InterpColor(info.flashBlend, &flash);
    }

    for (int32_t i = 0; i < static_cast<int32_t>(this->m_sphThetaTess); i++) {
        *colors++ = fog;
    }

    fog = info.bands.skyColors[5];

    if (info.flashBlend) {
        CImVector flash = info.flashColor;
        fog.InterpColor(info.flashBlend, &flash);
    }

    *colors = fog;
}

bool DayNight::CanDrawSky(const DNOverrideSky* sky) {
    return sky && sky->m_model && sky->m_model->IsDrawable(0, 0) && ModelFilePrograms::CanDraw(*sky->m_model->m_scene, *sky->m_model);
}

void DayNight::DrawSky(DNOverrideSky* sky, float weight) {
    if (!sky || !sky->m_model || !sky->m_model->IsDrawable(0, 0) || weight <= 0.0f) {
        return;
    }

    sky->m_model->SetAnimating(1);

    CM2Model* model = sky->m_model;
    CM2Model* parent = model->m_attachParent;

    if (parent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (parent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_PARTICLES_ENABLED;
    }

    sky->m_model->SetFadeAlpha(weight);
    s_skyScene->Animate(C3Vector(0.0f, 0.0f, 0.0f));
    s_skyScene->Draw(M2PASS_0);
    s_skyScene->Draw(M2PASS_1);
    sky->m_model->SetAnimating(0);

    model = sky->m_model;
    parent = model->m_attachParent;

    if (parent) {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (parent) {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_PARTICLES_ENABLED;
    }
}

DayNight::SkyParts DayNight::ShownInSky() {
    const LightParamsRow* params = DayNight::g_dnInfo.bands.params;
    const uint32_t hidden = params ? params->flags : 0;
    SkyParts shown;
    shown.stars = !(hidden & LightParamsFlag::HIDE_STARS);
    shown.sun = !(hidden & LightParamsFlag::HIDE_SUN);
    shown.moons = !(hidden & LightParamsFlag::HIDE_MOON);
    return shown;
}

/// The dome was made with the approximations CMath::cos_ and CMath::sin_, up to 1.6 degrees from the true ones: the heights are those at
/// which true ones put the rings in the same directions from the eye.
static std::array<float, SKY_NUMBANDS> FindDomeHeights() {
    const float eye = cosf(0.78539819f);
    std::array<float, SKY_NUMBANDS> heights = {};
    heights.back() = 1.0f;

    for (uint32_t row = 1; row + 1 < heights.size(); row++) {
        const float theta = s_skyThetaTable[row] * PI;
        const float elevation = atan2f(CMath::cos_(theta) - eye, CMath::sin_(theta));
        heights[row] = (acosf(eye * cosf(elevation)) - elevation) / PI;
    }

    return heights;
}

std::span<const float> DayNight::DomeHeights() {
    static const std::array<float, SKY_NUMBANDS> s_heights = FindDomeHeights();
    return s_heights;
}

std::span<const CImVector> DayNight::DomeColours() {
    // The top is a vertex of its own.
    return { DayNight::g_sky.m_clrVerts.m_data + 1, DOME_LIT_RINGS * DayNight::g_sky.m_sphThetaTess };
}

std::span<const float> DayNight::CloudHeights() {
    return s_cloudThetaTable;
}

std::span<const float> DayNight::CloudAlphas() {
    return s_cloudAlphaTable;
}

/** Moves the models of the sky on to the time of now. False when there is none. */
static bool AdvanceSkyModels() {
    if (!s_skyScene) {
        return false;
    }

    const uint32_t elapsed = OsGetAsyncTimeMs() - s_skySceneTimeMs;
    s_skyScene->AdvanceTime(elapsed);
    s_skySceneTimeMs += elapsed;
    const int32_t minutes = g_clientGameTime.GetHourAndMinutes();

    for (DayNight::DNOverrideSky* const sky : DayNight::g_dnInfo.blendSkybox) {
        DayNight::SyncSkyAnimWithTime(sky, minutes);
    }

    DayNight::SyncSkyAnimWithTime(DayNight::g_dnInfo.skybox, minutes);
    return true;
}

/** The sky of the 3.3.5 client, with its own programs. */
static void RenderGameSky() {
    using namespace DayNight;
    DNInfo& info = DayNight::g_dnInfo;
    bool drawObjects = true;

    if (info.skyboxWeight > 0.99f && CanDrawSky(info.skybox)) {
        drawObjects = false;
    }

    for (int32_t i = 0; i < 3; i++) {
        if (info.blendSkyboxWeight[i] > 0.99f && !info.blendSkyboxFlags[i] && CanDrawSky(info.blendSkybox[i])) {
            drawObjects = false;
        }
    }

    if (drawObjects) {
        const SkyParts shown = DayNight::ShownInSky();

        if (shown.stars) {
            DayNight::g_stars.Render();
        }

        if (shown.sun) {
            DayNight::g_planets.m_sun.Render();
        }

        if (shown.moons) {
            DayNight::g_planets.m_moon.Render();
            DayNight::g_planets.m_moon2.Render();
        }

        DayNight::g_sky.Render();
        DayNight::g_clouds.Render();
    }

    if (AdvanceSkyModels()) {
        if (!info.skybox || info.skyboxWeight < 1.0f) {
            for (int32_t i = 0; i < 3; i++) {
                DayNight::DrawSky(info.blendSkybox[i], info.blendSkyboxWeight[i]);
            }
        }

        if (info.skybox && info.skyboxWeight > 0.0f) {
            DayNight::DrawSky(info.skybox, info.skyboxWeight);
        }
    }
}

void DayNight::RenderSky(CPortalView* view) {
    DNInfo& info = DayNight::g_dnInfo;

    if (!info.showSky) {
        return;
    }

    float minX = g_theGxDevicePtr->m_viewport.x.l;
    float maxX = g_theGxDevicePtr->m_viewport.x.h;
    float minY = g_theGxDevicePtr->m_viewport.y.l;
    float maxY = g_theGxDevicePtr->m_viewport.y.h;
    float minZ = g_theGxDevicePtr->m_viewport.z.l;
    float maxZ = g_theGxDevicePtr->m_viewport.z.h;

    CRect screen;
    screen.minY = minY;
    screen.minX = minX;
    screen.maxY = maxY;
    screen.maxX = maxX;

    CRect rect = view->m_rect & screen;

    if (rect.maxY <= rect.minY || rect.maxX <= rect.minX) {
        return;
    }

    GxXformSetViewport(minX, maxX, minY, maxY, s_skyMinZ, s_skyMaxZ);
    GxRsSet(GxRs_ScissorTest, 1);
    g_theGxDevicePtr->SetScissor(rect);

    if (SkyDraw::Open()) {
        AdvanceSkyModels();
        SkyDraw::Draw();
    } else {
        RenderGameSky();
    }

    GxRsSet(GxRs_ScissorTest, 0);
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
}

DayNight::LightQueue::LightQueue(const uint32_t* params) : CPriorityQ<LightQE, LightQE>(params) {
}

void DayNight::LightQueue::Push(LightQE entry) {
    this->Grow();

    uint32_t index = this->Used() - 1;

    while (index > 1) {
        uint32_t parent = index >> 1;

        if (!LightQE::HasHigherPriority(entry, (*this)[parent])) {
            break;
        }

        (*this)[index] = (*this)[parent];
        index = parent;
    }

    (*this)[index] = entry;
}

DayNight::DNInfo::DNInfo() {
    this->timeOfDay = 0;
    this->dayProgression = 0.0f;
    this->day = 0.0f;
    this->faceAngle = 0.0f;
    this->farClip = 0.0f;
    this->timeSec = 0.0f;
    this->deltaSec = 0.0f;
    this->weatherIntensity = 0.0f;
    this->flashBlend = 0;
    this->overrideLightParamsId = 0;
    this->skybox = nullptr;
    this->skyboxWeight = 0.0f;

    for (int32_t i = 0; i < 3; i++) {
        this->blendSkybox[i] = nullptr;
        this->blendSkyboxWeight[i] = 0.0f;
        this->blendSkyboxFlags[i] = 0;
    }

    this->stormBlend = 0.0f;
    this->interiorFogBlend = 0.0f;
    this->interiorMapObjDef = nullptr;
    this->showSky = 0;
    this->sunMoonPath = 0.0f;
    this->curve0 = 0.0f;
    this->curve1 = 0.0f;
    this->nearLightCount = 0;

    for (int32_t i = 0; i < 5; i++) {
        this->nearLightBlend[i] = 0.0f;
    }
}

void DayNight::DNClouds::Update() {
    DayNight::g_clouds.UpdateTextureAnimation();
}

void DayNight::ResetFogAccumulators(bool updateClouds) {
    DayNight::g_dnInfo.interiorFogBlend = 0.0f;
    DayNight::g_dnInfo.interiorMapObjDef = nullptr;
    DayNight::g_dnInfo.interiorGroups.m_count = 0;

    if (updateClouds) {
        DayNight::g_clouds.m_fullUpdate = 1;
    }
}

DayNight::LightQE DayNight::LightQueue::Pop() {
    LightQE top = (*this)[1];
    LightQE last = (*this)[this->Used() - 1];

    if (this->Used()) {
        this->Erase(this->Used() - 1, 1);
    }

    if (this->Used() < 2) {
        return top;
    }

    uint32_t limit = this->Used() - 1;
    uint32_t half = limit >> 1;
    uint32_t index = 1;

    while (index <= half) {
        uint32_t child = 2 * index;

        if (child < limit && LightQE::HasHigherPriority((*this)[child + 1], (*this)[child])) {
            child++;
        }

        if (LightQE::HasHigherPriority(last, (*this)[child])) {
            break;
        }

        (*this)[index] = (*this)[child];
        index = child;
    }

    (*this)[index] = last;

    return top;
}

void DayNight::DoAreaLights(CurrentLight* light, int32_t underwater) {
    uint32_t params[2] = { 32, 32 };
    LightQueue queue(params);
    s_blendedLights.clear();
    // What the light is before anything is blended over it: the base light.
    const uint32_t baseLightId = light->lightId;
    const LightParamsRow* baseParams = light->params;

    if (DayNight::g_dnInfo.nearLightCount) {
        if (s_useZoneLights) {
            for (int32_t i = 0; i < static_cast<int32_t>(DayNight::g_dnInfo.nearLightCount); i++) {
                DayNight::BlendZoneLight(light, DayNight::g_dnInfo.nearLight[i], underwater, 1.0f, DayNight::g_dnInfo.nearLightBlend[i]);
            }
        }

        for (int32_t i = 0; i < 5; i++) {
            DayNight::g_dnInfo.nearLight[i] = nullptr;
            DayNight::g_dnInfo.nearLightBlend[i] = 0.0f;
        }

        DayNight::g_dnInfo.nearLightCount = 0;
    }

    if (s_useAreaLights) {
        for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
            LightRef* areaLight = &DayNight::g_areaLights.m_data[i];

            if (s_useZoneLights && areaLight->m_rec->falloffEnd < 3.0f) {
                continue;
            }

            C3Vector position = GetLightPosition(areaLight);
            float dx = DayNight::g_dnInfo.lightRefPos.x - position.x;
            float dy = DayNight::g_dnInfo.lightRefPos.y - position.y;
            float dz = DayNight::g_dnInfo.lightRefPos.z - position.z;
            float distanceSq = dx * dx + dz * dz + dy * dy;

            if (areaLight->m_rec->falloffEnd * areaLight->m_rec->falloffEnd > distanceSq) {
                LightQE entry;
                entry.dist = distanceSq;
                entry.subscript = areaLight;
                queue.Push(entry);
            }
        }
    }

    while (!queue.Empty()) {
        LightQE entry = queue.Pop();
        DayNight::BlendAreaLight(light, entry.subscript->m_rec, underwater, 1.0f);
    }

    uint32_t count = s_areaLightOverrides.m_count;

    for (uint32_t i = 0; i < count; i++) {
        AreaLightOverride* override = &s_areaLightOverrides.m_data[i];
        uint32_t now = OsGetAsyncTimeMs();
        uint32_t elapsed = now - override->m_lastTime;
        override->m_lastTime = now;

        if (override->m_state == AreaLightOverride::FADE_IN) {
            float fade = static_cast<float>(elapsed) / static_cast<float>(override->m_duration) + override->m_fade;
            override->m_fade = fade > 1.0f ? 1.0f : fade;
        } else if (override->m_state == AreaLightOverride::FADE_OUT) {
            float fade = override->m_fade - static_cast<float>(elapsed) / static_cast<float>(override->m_duration);
            override->m_fade = fade < 0.0f ? 0.0f : fade;
        }

        const LightRow* overrideLight = override->m_light;

        if (override->m_fade > 0.0f) {
            float dx = DayNight::g_dnInfo.lightRefPos.x - overrideLight->position[0];
            float dy = DayNight::g_dnInfo.lightRefPos.y - overrideLight->position[1];
            float dz = DayNight::g_dnInfo.lightRefPos.z - overrideLight->position[2];

            if (overrideLight->falloffEnd * overrideLight->falloffEnd > dx * dx + dy * dy + dz * dz) {
                DayNight::BlendAreaLight(light, overrideLight, underwater, override->m_fade);
            }
        }

        if (override->m_state == AreaLightOverride::FADE_OUT && override->m_fade == 0.0f) {
            LightRow* rec = override->m_light;
            count--;
            rec->~LightRow();
            s_lightAllocator.PutData(rec, nullptr, 0);
            s_areaLightOverrides.m_data[i] = s_areaLightOverrides.m_data[count];
            s_areaLightOverrides.SetCount(count);
            i--;
        }
    }

    // The rows of the light are those of the light with the most left in the colours, of two with as much the one
    // blended last. A step of the blend alone cannot tell: a light blended by less than a half may still be the one
    // with the most left once three are mixed.
    float most = 1.0f;

    for (const BlendedLight& blended : s_blendedLights) {
        most -= blended.share;
    }

    uint32_t lightId = baseLightId;
    const LightParamsRow* set = baseParams;

    for (const BlendedLight& blended : s_blendedLights) {
        if (blended.share > 0.0f && blended.share >= most) {
            most = blended.share;
            lightId = blended.lightId;
            set = blended.params;
        }
    }

    light->lightId = lightId;
    light->params = set;
    light->paramsId = set ? set->id : 0;
}

float DayNight::FogPartOfPlace() {
    return s_fogPartOfPlace;
}

void DayNight::UpdateFog() {
    DNInfo& info = DayNight::g_dnInfo;
    float end = info.farClip;
    s_fogPartOfPlace = s_fogOverride ? 0.0f : 1.0f;

    if (s_fogOverride) {
        if (s_overrideFogEnd < end) {
            end = s_overrideFogEnd;
        }

        info.fog.end = end;
        info.fog.color = s_overrideFogColor;
        info.fog.start = end * s_overrideFogStart;
        info.fog.density = s_overrideFogRate;
    } else {
        if (info.bands.FogEnd < end) {
            end = info.bands.FogEnd;
        }

        info.fog.end = end;
        info.fog.color = info.bands.skyColors[5];
        info.fog.start = end * info.bands.fogStartMul;
        info.fog.density = info.bands.fogRate;
    }

    SMOFog fog;
    CMapObjDef* mapObjDef;
    uint8_t found;
    TSGrowableArray<uint32_t>* ids;
    float distance;
    bool inside = World::QueryCameraFog(&fog, &mapObjDef, &found, &ids, &distance) == 1;

    if (!inside) {
        distance = 0.0f;
    }

    int32_t liquidStatus = World::SceneCamLiquidStatus(nullptr);
    float density;

    if (inside) {
        const LiquidTypeRec* liquid = liquidStatus ? g_liquidTypeDB.GetRecord(liquidStatus) : nullptr;
        int32_t underwater = 0;
        bool apply = true;

        if (liquidStatus) {
            // A liquid the table has no row for has no flag.
            int32_t flags = liquid ? liquid->m_flags : 0;
            underwater = 1;

            if ((flags & LIQUID_TYPE_FLAG_WMO_FOG_CONTROL) && !(fog.flags & SMOFog::F_ALLOW_UNDERWATER_FOG)) {
                underwater = 0;
            }

            if (((flags & LIQUID_TYPE_FLAG_WMO_FOG_CONTROL_SLIME) && !(fog.flags & SMOFog::F_ALLOW_SLIME_FOG)) || !underwater) {
                apply = false;
            }
        }

        if (apply) {
            DayNight::ApplyFogSettings(underwater ? &fog.fogs.fog[SMOFog::UWFOG] : &fog.fogs.fog[SMOFog::FOG]);

            if (underwater && liquid && (liquid->m_flags & LIQUID_TYPE_FLAG_NO_INTERIOR_FOG_BLEND)) {
                info.fog.end = info.fogGroup.end;
                info.fog.color = info.fogGroup.color;
                info.fog.start = info.fogGroup.start;
                info.fog.density = info.fogGroup.density;
                s_fogPartOfPlace = 0.0f;
            }
        } else {
            info.fogGroup.start = info.fog.start;
            info.fogGroup.color = info.fog.color;
            info.fogGroup.end = info.fog.end;
            info.fogGroup.density = info.fog.density;
        }

        density = info.fog.density;

        if (found) {
            info.interiorMapObjDef = mapObjDef;

            if (ids != &info.interiorGroups) {
                info.interiorGroups.Set(ids->m_count, ids->m_data);
            }

            info.interiorGroups.m_chunk = ids->m_chunk;
        }
    } else {
        density = info.fog.density;
    }

    float blend = distance * 0.04f;

    if (blend < 0.0f) {
        blend = 0.0f;
    } else if (blend >= 1.0f) {
        blend = 1.0f;
    }

    info.interiorFogBlend = blend;
    info.interiorMapObjDef = nullptr;
    info.interiorGroups.m_count = 0;

    float interiorDensity;

    if (inside && found) {
        info.fogInterior.end = info.fog.end + (info.fogGroup.end - info.fog.end) * blend;
        info.fogInterior.start = info.fog.start + (info.fogGroup.start - info.fog.start) * blend;
        info.fogInterior.density = density + (info.fogGroup.density - density) * blend;
        info.fogInterior.color = DayNight::InterpColor(info.fog.color, info.fogGroup.color, blend);
        info.fog.end = info.fogInterior.end;
        info.fog.start = info.fogInterior.start;
        density = info.fogInterior.density;
        info.fog.density = density;
        interiorDensity = density;
        s_fogPartOfPlace *= 1.0f - blend;
    } else {
        info.fogInterior.color = info.fog.color;
        info.fogInterior.start = info.fog.start;
        info.fogInterior.end = info.fog.end;
        info.fogInterior.density = density;
        interiorDensity = density;
    }

    // The rule of the 3.3.5 client, held for a newer row too: its density is then drawn as twice what the row gives.
    if (s_fogMode == 1 && liquidStatus) {
        info.fog.density = density * 2.0f;
        info.fogInterior.density = 2.0f * interiorDensity;
        s_fogPartOfPlace = 0.0f;
    }

    if (DayNight::s_lightFlags & DayNight::LIGHT_FLAG_ECLIPSE) {
        ApplyFogEclipse(&info.fog);
        ApplyFogEclipse(&info.fogInterior);
        s_fogPartOfPlace = 0.0f;
    }

    if (DayNight::s_lightFlags & DayNight::LIGHT_FLAG_GLOW) {
        if (info.timeSec <= s_glowEndTime) {
            float fade = 1.0f / static_cast<float>(CMath::exp2_((info.timeSec - s_glowStartTime) / s_glowDuration * 7.2134752f));

            if (fade < 0.0f) {
                fade = 0.0f;
            } else if (fade >= 1.0f) {
                fade = 1.0f;
            }

            DayNight::s_glowBlend = 1.0f - fade;
            ApplyFogColorBlend(&info.fog);
            ApplyFogColorBlend(&info.fogInterior);
            s_fogPartOfPlace = 0.0f;
        } else {
            DayNight::s_lightFlags &= ~DayNight::LIGHT_FLAG_GLOW;
        }
    }
}

void DayNight::DNClouds::SetLOD(uint32_t lod, uint32_t rowsPerUpdate) {
    if (this->m_textures[0] || this->m_textures[1]) {
        if (this->m_textures[0]) {
            HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[0]));
        }

        if (this->m_textures[1]) {
            HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[1]));
        }

        this->m_textures[0] = nullptr;
        this->m_textures[1] = nullptr;
        this->m_densities.Clear();
        this->m_texels.Clear();
        this->m_prevRow.Clear();
    }

    this->m_lod = static_cast<uint8_t>(lod);
    this->m_size = s_cloudLodSize[static_cast<uint8_t>(lod)];
    this->m_rowsPerUpdate = rowsPerUpdate ? rowsPerUpdate : 8;
    this->m_mask = this->m_size - 1;
    this->m_shift = s_cloudLodShift[static_cast<uint8_t>(lod)];

    this->m_texels.SetCount(this->m_size * this->m_size);
    memset(this->m_texels.m_data, 0xFF, sizeof(CImVector) * this->m_texels.m_count);
    this->m_densities.SetCount(this->m_size * this->m_size);
    this->m_prevRow.SetCount(this->m_size);
    memset(this->m_prevRow.m_data, 0, sizeof(float) * this->m_prevRow.m_count);

    CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 0, 1);
    this->m_textures[0] = TextureCreate(this->m_size, this->m_size, this->m_texFormat, GxTex_Argb8888, flags, this->m_texels.m_data, DayNight::DNClouds::Callback_GxTex, "DNClouds0", 0);
    this->m_textures[1] = TextureCreate(this->m_size, this->m_size, this->m_texFormat, GxTex_Argb8888, flags, this->m_texels.m_data, DayNight::DNClouds::Callback_GxTex, "DNClouds1", 0);
    this->m_row = 0;
    this->m_fullUpdate = 1;
}

bool CWorldParam::CloudLODCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t lod = SStrToInt(value);

    if (lod < 0) {
        lod = 0;
    } else if (lod > 3) {
        lod = 3;
    }

    DayNight::g_clouds.SetLOD(lod, 0);

    if (oldValue) {
        char buffer[64];
        SStrPrintf(buffer, sizeof(buffer), "SkyCloudLOD set to %i", lod);
        ConsoleWrite(buffer, DEFAULT_COLOR);
    }

    return true;
}

void DayNight::UnloadMap() {
    DNOverrideSky* sky = DayNight::g_overrideSky.m_fulllist.Head();

    while (sky) {
        DNOverrideSky* next = DayNight::g_overrideSky.m_fulllist.Next(sky);

        if (sky->m_model) {
            sky->m_model->Release();
        }

        DayNight::g_overrideSky.Delete(sky);
        sky = next;
    }

    if (s_skyScene) {
        s_skyScene->Release();
    }

    s_skyScene = nullptr;
    DayNight::g_dnInfo.skybox = nullptr;
    DayNight::g_dnInfo.blendSkybox[0] = nullptr;
    DayNight::g_dnInfo.blendSkybox[1] = nullptr;
    DayNight::g_dnInfo.blendSkybox[2] = nullptr;

    for (uint32_t i = 0; i < s_areaLightOverrides.m_count; i++) {
        LightRow* light = s_areaLightOverrides.m_data[i].m_light;
        light->~LightRow();
        s_lightAllocator.PutData(light, nullptr, 0);
    }

    s_areaLightOverrides.m_count = 0;
    s_lightAllocator.Clear(typeid(LightRow).name(), SLOG_OBJECT, 1);

    if (DayNight::g_forceFullUpdate) {
        if (DayNight::g_clouds.m_textures[0]) {
            HandleClose(reinterpret_cast<HOBJECT>(DayNight::g_clouds.m_textures[0]));
        }

        if (DayNight::g_clouds.m_textures[1]) {
            HandleClose(reinterpret_cast<HOBJECT>(DayNight::g_clouds.m_textures[1]));
        }

        DayNight::g_clouds.m_textures[0] = nullptr;
        DayNight::g_clouds.m_textures[1] = nullptr;
        DayNight::g_planets.m_sun.Destroy();
        DayNight::g_planets.m_moon.Destroy();
        DayNight::g_planets.m_moon2.Destroy();
        DayNight::g_sunGlare.Destroy();
        DayNight::g_moonGlare.Destroy();
        DayNight::g_stars.Destroy();
        DayNight::g_forceFullUpdate = 0;
    }
}

void DayNight::DNClouds::GenSphere(float radius) {
    float zOffset = -cos(0.7853981852531433);

    this->m_verts.SetCount(192);
    this->m_texCoords.SetCount(192);
    this->m_colors.SetCount(192);
    this->m_indices.SetCount(374);

    CImVector* colors = this->m_colors.m_data;
    C3Vector* verts = this->m_verts.m_data;
    C2Vector* texCoords = this->m_texCoords.m_data;
    uint16_t* indices = this->m_indices.m_data;
    uint16_t prevRowStart = 0;
    float prevTheta = 0.0f;

    CImVector color;
    color.b = 0xFF;
    color.g = 0xFF;
    color.r = 0xFF;

    for (uint32_t row = 0; row < 12; row++) {
        float theta = s_cloudThetaTable[row] * PI;
        float sinTheta = sin(theta);
        float texRadius = 0.5f * (row * 0.090909094f);
        float z = radius * cos(theta) + zOffset;
        uint16_t rowStart = static_cast<uint16_t>(verts - this->m_verts.m_data);
        bool top = CMath::fequal(theta, 0.0f);
        float phi = 0.0f;

        for (uint32_t i = 0; ; ) {
            float cosPhi = cos(phi);
            float sinPhi = sin(phi);
            verts->x = sinPhi * sinTheta * radius;
            verts->y = sinTheta * cosPhi * radius;
            verts->z = z;
            verts++;

            color.a = static_cast<uint8_t>(s_cloudAlphaTable[row] * 255.0f + 0.5f);
            *colors++ = color;

            texCoords->x = sinPhi * texRadius + 0.5f;
            texCoords->y = cosPhi * texRadius + 0.5f;
            texCoords++;

            if (top || CMath::fequal(theta, TWO_PI) || ++i >= 16) {
                break;
            }

            phi += 0.39269909f;
        }

        if (row) {
            bool prevPole = CMath::fequal(prevTheta, 0.0f);
            bool pole = CMath::fequal(theta, TWO_PI);

            for (uint32_t i = 0; i < 17; i++) {
                *indices++ = (prevPole ? 0 : i & 0xF) + prevRowStart;
                *indices++ = (pole ? 0 : i & 0xF) + rowStart;
            }
        }

        prevTheta = theta;
        prevRowStart = rowStart;
    }

    this->m_nVerts = static_cast<uint16_t>(verts - this->m_verts.m_data);
    this->m_nIndices = 374;
}

void DayNight::DNSky::GenSphere(float sphRadius) {
    this->m_sphThetaTess = 24;
    this->m_geoVerts.SetCount(168);
    this->m_clrVerts.SetCount(168);
    this->m_indices.SetCount(300);

    float zOffset = -cosf(0.78539819f);
    uint16_t* indices = this->m_indices.m_data;
    C3Vector* verts = this->m_geoVerts.m_data;
    uint16_t prevRowStart = 0;
    float prevTheta = 0.0f;

    for (int32_t row = 0; row < SKY_NUMBANDS; row++) {
        float theta = s_skyThetaTable[row] * PI;
        float cosTheta = CMath::cos_(theta);
        float sinTheta = CMath::sin_(theta);
        float z = sphRadius * cosTheta + zOffset;
        uint16_t rowStart = static_cast<uint16_t>(verts - this->m_geoVerts.m_data);
        bool top = CMath::fequal(theta, 0.0f);

        for (int32_t i = 0; ; ) {
            float angle = i * 0.041666668f * TWO_PI;
            verts->x = sinf(angle) * sinTheta * sphRadius;
            verts->y = sinTheta * cosf(angle) * sphRadius;
            verts->z = z;
            verts++;

            if (top || CMath::fequal(theta, PI) || ++i >= 24) {
                break;
            }
        }

        if (row > 0) {
            bool prevPole = CMath::fequal(prevTheta, 0.0f);
            bool pole = CMath::fequal(theta, PI);

            for (uint32_t i = 0; i < 25; i++) {
                *indices++ = (prevPole ? 0 : i % 24) + prevRowStart;
                *indices++ = rowStart + (pole ? 0 : i % 24);
            }
        }

        prevTheta = theta;
        prevRowStart = rowStart;
    }

    this->m_nVerts = static_cast<uint16_t>(verts - this->m_geoVerts.m_data);
    this->m_nIndices = 300;
}

void DayNight::LoadMap(int32_t mapId) {
    DayNight::s_mapId = mapId;
    DayNight::LightLoad(DayNight::g_areaLights, mapId);
    STORM_ASSERT(s_areaLightOverrides.Count() == 0);

    DNInfo& info = DayNight::g_dnInfo;
    info.dayProgression = 0.0f;
    info.day = 0.0f;
    info.timeOfDay = 0;
    info.playerPos = C3Vector();
    info.cameraPos = C3Vector();
    info.faceAngle = 0.0f;
    info.lightRefPos = C3Vector();
    info.farClip = 0.0f;
    info.timeSec = 0.0f;
    info.deltaSec = 0.0f;
    info.weatherIntensity = 0.0f;
    info.skyboxWeight = 0.0f;
    info.cameraDir = C3Vector();
    info.flashBlend = 0;
    info.flashColor = CImVector();
    info.overrideLightParamsId = -1;
    info.skybox = nullptr;

    for (int32_t i = 0; i < 3; i++) {
        info.blendSkybox[i] = nullptr;
        info.blendSkyboxWeight[i] = 0.0f;
        info.blendSkyboxFlags[i] = 0;
    }

    info.interiorFogBlend = 0.0f;
    info.interiorMapObjDef = nullptr;
    info.interiorGroups.m_count = 0;

    DayNight::g_sky.GenSphere(1.0f);
    DayNight::g_clouds.SetLOD(0, 0);
    DayNight::g_clouds.GenSphere(1.0f);

    float density = 0.6f;

    if (DayNight::g_clouds.m_densityOverride != 0.0f) {
        density = DayNight::g_clouds.m_densityOverride;
    }

    DayNight::g_clouds.m_density = static_cast<uint8_t>((1.0f - density) * 255.0f);
    DayNight::g_clouds.SetSharpness(0.96f);
    DayNight::g_clouds.m_enabled = 1;
    DayNight::GlareBase::m_masterEnable = 1;
    DayNight::InitSunGlare();
    DayNight::InitMoonGlare();
    DayNight::g_planets.m_sun.Initialize("Textures\\sunCenter.blp");
    DayNight::g_planets.m_sun.m_baseScale = 1.0f;
    DayNight::g_planets.m_sun.m_period = 1.0f;
    DayNight::g_planets.m_moon.Initialize("Textures\\moon.blp");
    DayNight::g_planets.m_moon.m_baseScale = 1.75f;
    DayNight::g_planets.m_moon.m_period = 1.0f;
    DayNight::g_planets.m_moon2.Initialize("Textures\\moon02.blp");
    DayNight::g_planets.m_moon2.m_baseScale = 1.0f;
    DayNight::g_planets.m_moon2.m_period = 1.7f;
    DayNight::g_stars.Initialize();
    info.showSky = 1;
    info.flashBlend = 0;
    DayNight::s_lightFlags = 0;
    s_cvSkyCloudLOD = CVar::Register("SkyCloudLOD", nullptr, CVAR_FLAGS::CVAR_NONE, "0", CWorldParam::CloudLODCallback, 1, false, nullptr, false);
    ConsoleCommandRegister("SkySunGlare", SkySunGlare, CATEGORY_GRAPHICS, "0, 1");
#ifdef WOWDECOMP_DEBUG_FEATURES
    DayNightDebugRegisterConsoleCommands();
#endif
    DayNight::g_forceFullUpdate = 1;
}

DayNight::DNOverrideSky::DNOverrideSky() : m_model(nullptr), m_animLengthMs(0), m_lastTimeOfDay(static_cast<uint32_t>(-2)), m_flags(0) {
}

/** The sky of a skybox row; none when the row names no model. */
static DayNight::DNOverrideSky* SkyOfRow(const LightSkyboxRow& skybox) {
    char path[MAX_PATH];
    DayNight::SkyboxModel(skybox, path, sizeof(path));
    return DayNight::GetOverrideSky(path, skybox.flags);
}

static C3Vector StateColor(CImVector color) {
    return C3Vector(color.r * (1.0f / 255.0f), color.g * (1.0f / 255.0f), color.b * (1.0f / 255.0f));
}

/** The light of a map that has no light, and of a place whose base light has no set the tables have. */
static void NoLight(DayNight::CurrentLight& bands) {
    memset(&bands, 0xFF, sizeof(bands));
    bands.FogEnd = 1.0e10f;
    bands.ambient = CImVector(0x40, 0x40, 0x40, 0xFF);
    bands.fogStartMul = DEFAULT_FOG_SCALER;
    bands.cloudTypeId = 0;
    bands.skyboxes[0].m_id = 0;
    bands.fogRate = 4.0f;
    bands.givenFog = DayNight::GivenFog();
    bands.skyboxes[1].m_id = 0;
    bands.skyboxes[2].m_id = 0;
    bands.skyboxes[0].m_row = nullptr;
    bands.skyboxes[1].m_row = nullptr;
    bands.skyboxes[2].m_row = nullptr;
    bands.horizonAmbient = bands.ambient;
    bands.groundAmbient = bands.ambient;
    bands.lightId = 0;
    bands.paramsId = 0;
    bands.params = nullptr;
    bands.highlightSky = 0.0f;
    bands.floatBand2 = 0.0f;
    bands.cloudDensity = 0.0f;
    bands.floatBand4 = 0.0f;
    bands.floatBand5 = 0.0f;
    bands.glow = 0.5f;
    bands.oceanShallowAlpha = 0.75f;
    bands.oceanDeepAlpha = 1.0f;
    bands.waterDeepAlpha = 1.0f;
    bands.waterShallowAlpha = 0.5f;
}

/** The light of the frame, as the numbers the rest of the world reads. */
static void PublishState(const DayNight::CurrentLight& bands) {
    DayNight::LightState& state = s_lightState;
    state.direct = StateColor(bands.diffuse);
    state.ambient = StateColor(bands.ambient);
    state.horizonAmbient = StateColor(bands.horizonAmbient);
    state.groundAmbient = StateColor(bands.groundAmbient);

    for (uint32_t i = 0; i < DayNight::CurrentLight::NUM_SKY_COLORS; i++) {
        state.sky[i] = StateColor(bands.skyColors[i]);
    }

    state.sun = StateColor(bands.sunCloudColors[0]);

    for (uint32_t i = 0; i < 4; i++) {
        state.clouds[i] = StateColor(bands.sunCloudColors[1 + i]);
    }

    state.oceanShallow = StateColor(bands.waterColors[0]);
    state.oceanDeep = StateColor(bands.waterColors[1]);
    state.riverShallow = StateColor(bands.waterColors[2]);
    state.riverDeep = StateColor(bands.waterColors[3]);
    state.waterAlpha[0] = bands.waterShallowAlpha;
    state.waterAlpha[1] = bands.waterDeepAlpha;
    state.waterAlpha[2] = bands.oceanShallowAlpha;
    state.waterAlpha[3] = bands.oceanDeepAlpha;
    state.fog.color = StateColor(bands.skyColors[5]);
    state.fog.end = bands.FogEnd;
    state.fog.startFraction = bands.fogStartMul;
    state.fog.rate = bands.fogRate;
    state.fog.given = bands.givenFog;
    state.shadowOpacity = bands.ShadowOpacity.r * (1.0f / 255.0f);
    state.glow = bands.glow;
    state.skybox = 0;
    state.skyboxRow = nullptr;
    float most = 0.0f;

    for (const DayNight::CurrentLight::SkyboxBlend& blend : bands.skyboxes) {
        if (blend.m_id && blend.m_row && blend.m_weight > most) {
            most = blend.m_weight;
            state.skybox = blend.m_id;
            state.skyboxRow = blend.m_row;
        }
    }

    if (s_frameOverrideSkybox) {
        state.skybox = s_frameOverrideSkybox->id;
        state.skyboxRow = s_frameOverrideSkybox;
    }

    state.skyboxFlags = state.skyboxRow ? state.skyboxRow->flags : 0;
    // The light is asked of the table by its id: a light a script puts over another is a copy, freed when it ends.
    state.lightId = bands.lightId;
    state.light = bands.lightId ? g_lightTable.Find(bands.lightId) : nullptr;
    state.paramsId = bands.paramsId;
    state.params = bands.params;
    state.paramsFlags = bands.params ? bands.params->flags : 0;
    // A set of the 3.3.5 file has none of these columns: its row has 0 in each.
    static const LightParamsRow noSet;
    const LightParamsRow& set = bands.params ? *bands.params : noSet;
    state.overrideCelestialSphere = C3Vector(set.overrideCelestialSphere[0], set.overrideCelestialSphere[1], set.overrideCelestialSphere[2]);
    state.overrideSunPosition = C3Vector(set.overrideSunPosition[0], set.overrideSunPosition[1], set.overrideSunPosition[2]);
    state.sunPolar = set.sunPolar;
    state.sunAzimuth = set.sunAzimuth;
    state.sunAttenuationStart = set.sunAttenuationStart;
    state.sunAttenuationEnd = set.sunAttenuationEnd;
}

void DayNight::PublishLightState() {
    const DNInfo& info = DayNight::g_dnInfo;
    DayNight::LightState& state = s_lightState;
    PublishState(info.bands);
    // The sine and cosine the lights of the world are worked out with are quick ones: their vector is near 1 long.
    // The state gives the same way at length 1.
    const C3Vector& way = info.light1.dir;
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    state.sunDirection = length > 0.0f ? C3Vector(way.x / length, way.y / length, way.z / length) : C3Vector(0.0f, 0.0f, -1.0f);
    state.newerMap = DayNight::MapHasNewerLights(DayNight::s_mapId);
    state.liquidLight = s_frameLiquidLight;
    state.overrideLight = s_frameOverride != nullptr;
    state.baseLight = DayNight::g_areaLights.m_count ? DayNight::g_areaLights.m_data[0].m_rec : nullptr;
    state.baseParams = state.baseLight ? DayNight::SetsOfLight(*state.baseLight, s_frameUnderWater).clear : nullptr;
    state.baseWeight = s_frameLiquidLight || !DayNight::g_areaLights.m_count ? 0.0f : s_baseLeft;
    state.coverCount = DayNight::LightCoversAt(info.lightRefPos, CMath::fint_(info.dayProgression * 2880.0f - 0.5f), s_frameUnderWater, state.covers, LightState::COVERS);

    for (uint32_t i = 0; i < state.coverCount; i++) {
        DayNight::LightCover& cover = state.covers[i];

        if (cover.light == state.baseLight) {
            cover.share = state.baseWeight;
            continue;
        }

        // A light the blend did not take has nothing in the colours. A light of a script is a copy with an address of
        // its own, so it is never taken for the row it was made from.
        const auto blended = std::find_if(s_blendedLights.begin(), s_blendedLights.end(), [&](const BlendedLight& entry) { return entry.light == cover.light; });
        cover.share = blended != s_blendedLights.end() ? blended->share : 0.0f;
    }
}

const DayNight::LightState& DayNight::State() {
    return s_lightState;
}

DayNight::DNOverrideSky* DayNight::GetOverrideSky(const char* path, uint32_t flags) {
    if (!path || !*path) {
        return nullptr;
    }

    DNOverrideSky* sky = DayNight::g_overrideSky.Ptr(path);

    if (sky) {
        return sky;
    }

    sky = DayNight::g_overrideSky.New(path, 0, 0);

    if (!s_skyScene) {
        s_skyScene = M2CreateScene();
        s_skySceneTimeMs = OsGetAsyncTimeMs();
    }

    sky->m_model = s_skyScene->CreateModel(path, 0);
    sky->m_flags = flags;

    return sky;
}

void DayNight::SetColors(int32_t liquidStatus, float liquidDepth) {
    DNInfo& info = DayNight::g_dnInfo;
    const LiquidTypeRec* rec = liquidStatus ? g_liquidTypeDB.GetRecord(liquidStatus) : nullptr;
    // A liquid may name a set of light of its own. One that names a set the tables do not have, or one without
    // colours, is lit as the place is.
    const LightParamsRow* liquidParams = rec && rec->m_lightID != 0 ? DayNight::ParamsOfId(rec->m_lightID) : nullptr;
    bool liquidLight = liquidParams != nullptr;
    s_frameUnderWater = liquidStatus != 0;
    s_frameLiquidLight = liquidStatus && liquidLight;
    s_baseLeft = 1.0f;
    s_blendedLights.clear();
    s_frameOverride = nullptr;
    s_frameOverrideSkybox = nullptr;

    for (int32_t i = 0; i < 3; i++) {
        info.blendSkyboxWeight[i] = 0.0f;
        info.blendSkybox[i] = nullptr;
        info.blendSkyboxFlags[i] = 0;
    }

    info.skyboxWeight = 0.0f;
    info.skybox = nullptr;

    if (DayNight::g_areaLights.m_count) {
        if (liquidStatus && liquidLight) {
            float progression = info.dayProgression * 2880.0f;
            DayNight::CalcColors(CMath::fint_(progression - 0.5f), &info.bands, liquidParams);
            // The colours are those of the liquid: no light of the map is in them.
            info.bands.lightId = 0;
        } else {
            CurrentLight light;
            float progression = info.dayProgression * 2880.0f;
            // The base light: that of the whole map, in clear weather then in the storm. One without a set the tables
            // have gives what a map without a light has, and the lights of the place are blended over that.
            const LightRow* base = DayNight::g_areaLights.m_data[0].m_rec;

            if (!base || !DayNight::BlendAreaLightColors(&light, base, liquidStatus)) {
                NoLight(light);
                // The same fog to the eye, past any far plane, but near enough for the lights of the place to be
                // blended over it: taking a few hundred yards off the distance above is lost in the rounding.
                light.FogEnd = 10000.0f;
            }

            DayNight::DoAreaLights(&light, liquidStatus);

            const LightParamsRow* override;

            if (info.overrideLightParamsId == -1 || !base || !(override = DayNight::GetLightParams(base, info.overrideLightParamsId))) {
                info.bands = light;
            } else {
                progression = info.dayProgression * 2880.0f;
                DayNight::CalcColors(CMath::fint_(progression - 0.5f), &info.bands, override);
                info.bands.glow = light.glow;
                info.bands.waterShallowAlpha = light.waterShallowAlpha;
                info.bands.cloudTypeId = light.cloudTypeId;
                info.bands.waterDeepAlpha = light.waterDeepAlpha;
                info.bands.cloudWeight = light.cloudWeight;
                info.bands.oceanShallowAlpha = light.oceanShallowAlpha;
                info.bands.oceanDeepAlpha = light.oceanDeepAlpha;
                info.bands.skyboxes[0] = light.skyboxes[0];
                info.bands.skyboxes[1] = light.skyboxes[1];
                info.bands.skyboxes[2] = light.skyboxes[2];
                info.bands.lightId = light.lightId;

                const LightSkyboxRow* skybox = DayNight::SkyboxOfParams(*override);
                s_frameOverride = override;
                s_frameOverrideSkybox = skybox;

                if (skybox) {
                    info.skybox = SkyOfRow(*skybox);
                    info.skyboxWeight = 1.0f;
                }
            }
        }
    } else {
        NoLight(info.bands);
    }

    DayNight::SetLightColors();

    if (liquidStatus && rec && rec->m_maxDarkenDepth > 0.0f) {
        float maxDepth = -rec->m_maxDarkenDepth;
        float depth = liquidDepth <= 0.0f ? liquidDepth : 0.0f;

        if (depth <= maxDepth) {
            depth = maxDepth;
        }

        float fogScale = rec->m_fogDarkenIntensity;
        float ambientScale = rec->m_ambDarkenIntensity;
        float directScale = rec->m_dirDarkenIntensity;
        float darken = 1.0f - depth / maxDepth - 1.0f;
        info.fog.color = DayNight::DarkenColor(info.fog.color, fogScale * darken + 1.0f);
        info.light1.ambient = DayNight::DarkenColor(info.light1.ambient, darken * ambientScale + 1.0f);
        info.light1.diffuse = DayNight::DarkenColor(info.light1.diffuse, darken * directScale + 1.0f);
    }

    DayNight::g_sky.SetColors();

    CImVector sunColor = info.bands.sunCloudColors[0];
    DayNight::g_planets.m_sun.m_color = sunColor;
    DayNight::g_sunGlare.m_color = sunColor;
    DayNight::g_planets.m_moon.m_color = sunColor;
    DayNight::g_moonGlare.m_color = sunColor;

    if (info.flashBlend != 0.0f) {
        CImVector flash = info.flashColor;

        if (info.flashBlend) {
            info.fog.color.InterpColor(info.flashBlend, &flash);
        }

        flash = info.flashColor;

        if (info.flashBlend) {
            info.light1.ambient.InterpColor(info.flashBlend, &flash);
        }

        flash = info.flashColor;

        if (info.flashBlend) {
            info.light1.diffuse.InterpColor(info.flashBlend, &flash);
        }

        flash = info.flashColor;
        uint8_t blend = info.flashBlend;

        if (blend) {
            DayNight::g_planets.m_sun.m_color.InterpColor(blend, &flash);
        }

        if (blend) {
            DayNight::g_planets.m_moon.m_color.InterpColor(blend, &flash);
        }
    }

    if (info.stormBlend != 0.0f) {
        uint8_t alpha = CMath::ftol_round_0_255_((1.0f - info.stormBlend) * 255.0f);
        DayNight::g_planets.m_sun.m_color.a = alpha;
        DayNight::g_sunGlare.m_color.a = alpha;
        DayNight::g_planets.m_moon.m_color.a = alpha;
        DayNight::g_moonGlare.m_color.a = alpha;
        DayNight::g_planets.m_moon2.m_color.a = alpha;
    }

    uint32_t count = 0;

    for (CurrentLight::SkyboxBlend* blend = info.bands.skyboxes; blend < info.bands.skyboxes + 3; blend++) {
        if (count >= 3) {
            break;
        }

        if (!blend->m_id || blend->m_weight <= 0.0f) {
            continue;
        }

        const LightSkyboxRow* skybox = blend->m_row;

        if (!skybox) {
            continue;
        }

        DNOverrideSky* sky = SkyOfRow(*skybox);
        float weight = blend->m_weight;
        uint32_t flags = skybox->flags & LIGHT_SKYBOX_FLAG_COMBINE_PROCEDURAL_AND_SKYBOX;

        if (weight > 0.99f && count && !flags) {
            count = 0;
        }

        info.blendSkybox[count] = sky;
        info.blendSkyboxWeight[count] = weight;
        info.blendSkyboxFlags[count] = flags;
        count++;
    }

    if (count < 3) {
        info.blendSkyboxWeight[count] = 0.0f;
    }

    info.curve0 = DayNight::InterpTable(s_curveTable0, 4, info.dayProgression);
    info.curve1 = DayNight::InterpTable(s_curveTable1, 2, info.dayProgression);
}

void DayNight::UpdateLighting() {
    float liquidDepth = 0.0f;
    const int32_t liquidStatus = World::SceneCamLiquidStatus(&liquidDepth);
    DayNight::UpdateLightingIn(liquidStatus, liquidDepth);
}

void DayNight::UpdateLightingIn(int32_t liquidStatus, float liquidDepth) {
    DNInfo& info = DayNight::g_dnInfo;
    float x = info.cameraDir.x;
    float y = info.cameraDir.y;
    float angle;

    if (x * x + y * y <= 0.0001) {
        angle = atan2(info.cameraDir.z, x);
    } else {
        angle = atan2(y, x);
    }

    info.faceAngle = angle;

    if (angle < 0.0f) {
        info.faceAngle = angle + TWO_PI;
    }

    float storm = info.weatherIntensity * 4.0f;

    if (storm > 1.0f) {
        storm = 1.0f;
    }

    info.stormBlend = storm;
    DayNight::SetColors(liquidStatus, liquidDepth);
    DayNight::SetDirection();
    DayNight::SetPlanets();
    // Last: the state has the colours and the direction of the same frame.
    DayNight::PublishLightState();
}

int32_t DayNight::GetFogOverride() {
    return s_fogOverride;
}


void DayNight::SetFlashColor(CImVector color, float blend) {
    DayNight::g_dnInfo.flashColor = color;
    DayNight::g_dnInfo.flashBlend = static_cast<uint8_t>(blend * 255.0f);
}

void DayNight::RenderGlares() {
    if (!DayNight::g_dnInfo.showSky) {
        return;
    }

    DayNight::g_sunGlare.Update(DayNight::g_dnInfo.deltaSec);
    DayNight::g_sunGlare.Render();
    DayNight::g_moonGlare.Update(DayNight::g_dnInfo.deltaSec);
    DayNight::g_moonGlare.Render();
}

DayNight::DNGlare::DNGlare() {
    this->m_position.x = 0.0f;
    this->m_position.y = 0.0f;
    this->m_occlusionQuery = nullptr;
    this->m_position.z = 0.0f;
    this->m_color = CImVector();
    this->unused_003C[0] = 0.0f;
    this->unused_003C[1] = 0.0f;
    this->unused_003C[2] = 0.0f;
    this->unused_003C[3] = 0.0f;
    this->unused_003C[4] = 0.0f;
    this->unused_003C[5] = 0.0f;
    this->unused_003C[6] = 0.0f;
    this->unused_003C[7] = 0.0f;
    this->unused_005C[0] = 0;
    this->unused_005C[1] = 0;
    this->unused_005C[2] = 0;
    this->unused_005C[3] = 0;
    this->m_alphaCurve[0].m_time = 0.0f;
    this->m_alphaCurve[0].m_value = 0.0f;
    this->m_planet = nullptr;
    this->m_alphaCurve[1].m_time = 0.0f;
    this->m_alphaCurve[1].m_value = 0.0f;
    this->m_alphaCurve[2].m_time = 0.0f;
    this->m_alphaCurve[2].m_value = 0.0f;
    this->m_alphaCurve[3].m_time = 0.0f;
    this->m_alphaCurve[3].m_value = 0.0f;
}

void DayNight::DNGlare::Update(float deltaSec) {
    this->m_fadeTarget = 1.0f;
    float dx = this->m_position.x - DayNight::g_dnInfo.cameraPos.x;
    float dy = this->m_position.y - DayNight::g_dnInfo.cameraPos.y;
    float dz = this->m_position.z - DayNight::g_dnInfo.cameraPos.z;
    float length = CMath::sqrt_(dy * dy + dz * dz + dx * dx);
    float dirX = dx * (1.0f / length);
    float dirY = dy * (1.0f / length);
    float dirZ = (1.0f / length) * dz;
    this->m_fadeTarget = this->GetCloudDensityFade() * this->m_fadeTarget;
    this->m_fadeTarget = this->GetLiquidDepthFade() * this->m_fadeTarget;
    float skyboxWeight;

    if (DayNight::g_dnInfo.skybox && DayNight::g_dnInfo.skyboxWeight > 0.0f) {
        skyboxWeight = DayNight::g_dnInfo.skyboxWeight;
    } else {
        skyboxWeight = 0.0f;

        if (DayNight::g_dnInfo.blendSkybox[0] && DayNight::g_dnInfo.blendSkyboxWeight[0] > 0.0f) {
            skyboxWeight = DayNight::g_dnInfo.blendSkyboxWeight[0];
        }

        if (DayNight::g_dnInfo.blendSkybox[1] && DayNight::g_dnInfo.blendSkyboxWeight[1] > skyboxWeight) {
            skyboxWeight = DayNight::g_dnInfo.blendSkyboxWeight[1];
        }

        if (DayNight::g_dnInfo.blendSkybox[2] && DayNight::g_dnInfo.blendSkyboxWeight[2] > skyboxWeight) {
            skyboxWeight = DayNight::g_dnInfo.blendSkyboxWeight[2];
        }
    }

    float target = (1.0f - skyboxWeight) * this->m_fadeTarget;

    // The glare of a sun or of a moon that is not drawn fades out as it does behind a cloud.
    if (const SkyParts shown = DayNight::ShownInSky(); !SkyDraw::HasPlanets() || !(this->m_planet == &DayNight::g_planets.m_sun ? shown.sun : shown.moons)) {
        target = 0.0f;
    }

    this->m_fadeTarget = target;
    this->m_fadeTarget = DayNight::InterpTable(reinterpret_cast<const C2Vector*>(this->m_alphaCurve), 4, DayNight::g_dnInfo.dayProgression) * target;

    if (this->m_fadeTarget != 0.0f) {
        this->m_fadeTarget = this->GetOcclusionFade() * this->m_fadeTarget;
    }

    if (this->m_fade < this->m_fadeTarget) {
        float fade = this->m_fadeInRate * deltaSec + this->m_fade;
        this->m_fade = fade >= this->m_fadeTarget ? this->m_fadeTarget : fade;
    } else if (this->m_fade > this->m_fadeTarget) {
        float fade = this->m_fade - this->m_fadeOutRate * deltaSec;
        this->m_fade = fade <= this->m_fadeTarget ? this->m_fadeTarget : fade;
    }

    float dot = DayNight::g_dnInfo.cameraDir.y * dirY + DayNight::g_dnInfo.cameraDir.z * dirZ + DayNight::g_dnInfo.cameraDir.x * dirX;

    if (dot < this->m_minDot) {
        dot = this->m_minDot;
    }

    float t = (dot - this->m_minDot) / (1.0f - this->m_minDot);
    this->m_scale = ((this->m_scaleRange.h - this->m_scaleRange.l) * t + this->m_scaleRange.l) * this->m_baseScale;
    this->m_color.a = static_cast<uint8_t>((t * (this->m_alphaRange.h - this->m_alphaRange.l) + this->m_alphaRange.l) * this->m_fade * (this->m_color.a * ONE_OVER_255) * 255.0f);
    this->m_screenGlow = pow(dot, s_glarePower) * this->m_fade;
}

float DayNight::DNGlare::GetLiquidDepthFade() {
    float fade = 1.0f;
    float depth;

    if (!World::SceneCamLiquidStatus(&depth)) {
        return fade;
    }

    float scaled = depth * 0.1f;

    if (scaled < 0.0f) {
        return 1.0f - 0.0f;
    }

    if (scaled >= 1.0f) {
        scaled = 1.0f;
    }

    return 1.0f - scaled;
}

float DayNight::DNSunGlare::GetCloudDensityFade() {
    return 1.0f - DayNight::g_clouds.GetDensity(&this->m_position, 1.0f);
}

float DayNight::DNMoonGlare::GetCloudDensityFade() {
    float density = DayNight::g_clouds.GetDensity(&this->m_position, 1.0f) - 0.5f;
    return 1.0f - fabs(density + density);
}

void DayNight::UpdateStars() {
    DayNight::g_stars.Update();
}

void DayNight::AddLightOverride(int32_t lightId, int32_t overrideId, uint32_t duration) {
    const LightRow* light = g_lightTable.Find(lightId);
    const LightRow* overrideLight = g_lightTable.Find(overrideId);

    if (!light || !overrideLight) {
        return;
    }

    void* data = s_lightAllocator.GetData(0, typeid(LightRow).name(), SLOG_OBJECT);

    if (!data) {
        return;
    }

    LightRow* rec = new (data) LightRow();
    *rec = *overrideLight;
    rec->position[0] = light->position[0];
    rec->position[1] = light->position[1];
    rec->position[2] = light->position[2];
    rec->falloffStart = light->falloffStart;
    rec->falloffEnd = light->falloffEnd;

    AreaLightOverride* entry = s_areaLightOverrides.New();

    if (!entry) {
        return;
    }

    entry->m_light = rec;
    entry->m_fade = 0.0f;
    entry->m_id = lightId;
    entry->m_state = AreaLightOverride::FADE_IN;
    entry->m_lastTime = OsGetAsyncTimeMs();
    entry->m_duration = duration;
    DayNight::ResetFogAccumulators(true);
}

void DayNight::RemoveLightOverride(int32_t lightId, uint32_t duration) {
    for (uint32_t i = 0; i < s_areaLightOverrides.m_count; i++) {
        if (s_areaLightOverrides.m_data[i].m_id != static_cast<uint32_t>(lightId)) {
            continue;
        }

        AreaLightOverride* entry = &s_areaLightOverrides.m_data[i];
        entry->m_state = AreaLightOverride::FADE_OUT;
        entry->m_lastTime = OsGetAsyncTimeMs();
        entry->m_duration = duration;
        DayNight::ResetFogAccumulators(true);
        return;
    }
}

void DayNight::SetBlendSky(uint32_t index, const char* sky, int32_t flags, float alpha) {
    STORM_ASSERT(alpha >= 0.0f && alpha <= 1.0f);

    if (index > 3) {
        return;
    }

    if (sky) {
        DayNight::g_dnInfo.blendSkybox[index] = DayNight::GetOverrideSky(sky, flags);
        DayNight::g_dnInfo.blendSkyboxWeight[index] = alpha;
        DayNight::g_dnInfo.blendSkyboxFlags[index] = 0;
    } else {
        DayNight::g_dnInfo.blendSkybox[index] = nullptr;
        DayNight::g_dnInfo.blendSkyboxWeight[index] = 0.0f;
        DayNight::g_dnInfo.blendSkyboxFlags[index] = 0;
    }
}
