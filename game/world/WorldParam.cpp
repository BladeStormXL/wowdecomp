#include "game/world/WorldParam.h"
#include "engine/models/DetailLevels.h"
#include "engine/models/ModelFileParticles.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/storm/storm.h"
#include "game/app/Types.h"
#include <algorithm>
#include <cstdio>
#include <new>
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "game/world/doodads/PlacedObjects.h"
#include "game/world/queries/AaBsp.h"
#include "game/ui/unit-frames/PortraitButton.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "game/world/post-effects/SmoothEdges.h"
#include "game/world/lighting/SkyDraw.h"
#include "game/world/visibility/PlaceFogDraw.h"
#include "game/world/visibility/ScreenFogDraw.h"
#include "game/world/terrain/GrassDraw.h"
#include "game/world/liquid/WaterDraw.h"
#include "game/world/visibility/ScreenPassDraw.h"
#include "engine/console/IConsole.h"
#include "game/app/console/ConsoleDevice.h"

void CWorldParam::SetDefaultParticleDensity() {
    switch (g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel]) {
        case GxShPS_none:
        case GxShPS_ps_1_1: {
            CWorldParam::cvar_particleDensity->Set("0.1", true, false, false, true);
            break;
        }

        case GxShPS_ps_1_4: {
            CWorldParam::cvar_particleDensity->Set("0.4", true, false, false, true);
            break;
        }

        case GxShPS_ps_2_0: {
            CWorldParam::cvar_particleDensity->Set("0.7", true, false, false, true);
            break;
        }

        default: {
            CWorldParam::cvar_particleDensity->Set("1.0", true, false, false, true);
            break;
        }
    }
}

void CWorldParam::SetDefaultProjectedTextures() {
    switch (g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel]) {
        case GxShPS_none:
        case GxShPS_ps_1_1:
        case GxShPS_ps_1_4: {
            CWorldParam::cvar_projectedTextures->Set("0", true, false, false, true);
            break;
        }

        default: {
            CWorldParam::cvar_projectedTextures->Set("1", true, false, false, true);
            break;
        }
    }
}

void CWorldParam::Destroy() {
    RemoveConsoleDeviceDefaultCallback(CWorldParam::SetDefaults);
}

void CWorldParam::SetDefaults(OPTION_PAGE page) {
    DefaultSettings* defaults = ConsoleDeviceGetDefaultSettings();

    if (page != OPTION_PAGE_1) {
        return;
    }

    char value[32];

    if (CWorldParam::cvar_farClip) {
        SStrPrintf(value, sizeof(value), "%f", defaults->farClip);
        CWorldParam::cvar_farClip->Set(value, true, false, false, true);
    }

    if (CWorldParam::cvar_shadowLevel) {
        SStrPrintf(value, sizeof(value), "%d", defaults->terrainShadowLOD);
        CWorldParam::cvar_shadowLevel->Set(value, true, false, false, true);
    }

    // The table of video cards gives cards of its time a single light, which leaves the ground without its lamps. Every card that draws here
    // has room for all of them: only the player takes them away.
    if (CWorldParam::cvar_maxLights) {
        CWorldParam::cvar_maxLights->Default();
    }

    if (CWorldParam::cvar_specular) {
        SStrPrintf(value, sizeof(value), defaults->specular ? "1" : "0");
        CWorldParam::cvar_specular->Set(value, true, false, false, true);
    }

    if (CWorldParam::cvar_waterLOD) {
        SStrPrintf(value, sizeof(value), "%d", defaults->waterLOD);
        CWorldParam::cvar_waterLOD->Set(value, true, false, false, true);
    }

    if (CWorldParam::cvar_particleDensity) {
        SStrPrintf(value, sizeof(value), "%f", defaults->particleDensity);
        CWorldParam::cvar_particleDensity->Set(value, true, false, false, true);
    }

    if (CWorldParam::cvar_baseMip) {
        SStrPrintf(value, sizeof(value), "%d", defaults->baseMipLevel);
        CWorldParam::cvar_baseMip->Set(value, true, false, false, true);
    }

    if (CWorldParam::cvar_groundEffectDensity) {
        SStrPrintf(value, sizeof(value), "%d", defaults->detailDoodadDensity);
        CWorldParam::cvar_groundEffectDensity->Set(value, true, false, false, true);
    }

    CWorldParam::cvar_environmentDetail->Default();
    CWorldParam::cvar_groundEffectDist->Set("70.0", true, false, false, true);

    CVar* var = CVar::Lookup("weatherDensity");

    if (var) {
        var->Default();
    }

    var = CVar::Lookup("extShadowQuality");

    if (var) {
        var->Default();
    }

    var = CVar::Lookup("ffxDeath");

    if (var) {
        var->Default();
    }

    var = CVar::Lookup("ffxGlow");

    if (var) {
        var->Default();
    }

    CWorldParam::SetDefaultParticleDensity();
    CWorldParam::SetDefaultProjectedTextures();
}

static uint32_t s_mapObjLightLOD;

CVar* CWorldParam::cvar_maxLights;

CVar* CWorldParam::cvar_lod;

CVar* CWorldParam::cvar_mapShadows;

CVar* CWorldParam::cvar_shadowLevel;

CVar* CWorldParam::cvar_texLodBias;

CVar* CWorldParam::cvar_farClip;

CVar* CWorldParam::cvar_nearClip;

CVar* CWorldParam::cvar_specular;

CVar* CWorldParam::cvar_mapObjLightLOD;

CVar* CWorldParam::cvar_particleDensity;

CVar* CWorldParam::cvar_waterLOD;

CVar* CWorldParam::cvar_baseMip;

CVar* CWorldParam::cvar_horizonFarClip;

CVar* CWorldParam::cvar_horizonNearClip;

CVar* CWorldParam::cvar_showFootprints;

CVar* CWorldParam::cvar_bspCache;

CVar* CWorldParam::cvar_footstepBias;

CVar* CWorldParam::cvar_occlusion;

CVar* CWorldParam::cvar_worldPoolUsage;

CVar* CWorldParam::cvar_groundEffectDensity;

CVar* CWorldParam::cvar_groundEffectDist;

CVar* CWorldParam::cvar_terrainAlphaBitDepth;

CVar* CWorldParam::cvar_farClipOverride;

CVar* CWorldParam::cvar_objectFade;

CVar* CWorldParam::cvar_objectFadeZFill;

CVar* CWorldParam::cvar_environmentDetail;

CVar* CWorldParam::cvar_modernGround;
CVar* CWorldParam::cvar_modernFarGround;
CVar* CWorldParam::cvar_modernModels;
CVar* CWorldParam::cvar_modernStockModels;
CVar* CWorldParam::cvar_modernStockMaps;
CVar* CWorldParam::cvar_modernModelsEverywhere;
CVar* CWorldParam::cvar_modernParticles;

CVar* CWorldParam::cvar_modernGroundLightScale;

CVar* CWorldParam::cvar_modernBuildingReflections;

CVar* CWorldParam::cvar_modernBuildingLayers;
CVar* CWorldParam::cvar_modernPlayerLamp;

CVar* CWorldParam::cvar_hwPCF;

CVar* CWorldParam::cvar_extShadowQuality;

CVar* CWorldParam::cvar_projectedTextures;

CVar* CWorldParam::cvar_gxTextureCacheSize;

bool CWorldParam::TextureFilteringCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t mode = SStrToInt(value);

    if (mode >= 0 && mode < 6) {
        return true;
    }

    char buffer[256];
    SStrPrintf(buffer, sizeof(buffer), "Texture filtering mode must be in range 0 to %d.", 6);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    return false;
}

bool CWorldParam::LodCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    if (SStrToInt(newValue)) {
        ConsoleWrite("Terrain LOD enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Lod;
    } else {
        ConsoleWrite("Terrain LOD disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Lod;
    }

    return true;
}

bool CWorldParam::MapShadowsCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    if (SStrToInt(newValue)) {
        ConsoleWrite("Terrain shadows enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Shadow;
    } else {
        ConsoleWrite("Terrain shadows disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Shadow;
    }

    return true;
}

bool CWorldParam::MaxLightsCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    uint32_t lights = SStrToInt(newValue);

    if (lights < 1 || lights > 4) {
        ConsoleWriteA("MaxLights must be in range 1 - %i.", DEFAULT_COLOR, 4);

        return false;
    }

    CWorld::maxLights = lights;

    return true;
}

bool CWorldParam::ShadowLevelCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    if (SStrToInt(newValue) > 1) {
        ConsoleWrite("Shadow mip level must be in range 0 - 1.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("Shadow mip level changed upon restart.", DEFAULT_COLOR);

    return true;
}

bool CWorldParam::TexLodBiasCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float bias = SStrToFloat(value);

    if (bias < -1.0f || bias > 1.0f) {
        ConsoleWrite("TexLodBias must be in range -1.0 - 1.0.", DEFAULT_COLOR);

        return false;
    }

    World::SetTexLodBias(bias);

    return true;
}

bool CWorldParam::FarClipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    World::SetFarClip(SStrToFloat(value));

    return true;
}

bool CWorldParam::NearClipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    World::SetNearClip(SStrToFloat(value));

    return true;
}

bool CWorldParam::HorizonFarClipScaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float scale = SStrToFloat(value);

    if (scale < 3.0f) {
        scale = 3.0f;
    } else if (scale > 6.0f) {
        scale = 6.0f;
    }

    World::SetHorizonFarClipScale(scale);

    return true;
}

bool CWorldParam::HorizonNearClipScaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float scale = SStrToFloat(value);

    if (scale < 0.01f) {
        scale = 0.01f;
    } else if (scale > 1.0f) {
        scale = 1.0f;
    }

    World::SetHorizonNearClipScale(scale);

    return true;
}

bool CWorldParam::ParticleDensityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float density = SStrToFloat(value);

    if (density < 0.1f || density > 1.0f) {
        ConsoleWrite("Value must be between 0.1 and 1.0.", DEFAULT_COLOR);

        return false;
    }

    ParticleSystemManager::SetScaler(density);

    return true;
}

bool CWorldParam::WaterLodCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    World::s_waterLOD = 0;

    if (SStrToInt(newValue)) {
        ConsoleWrite("waterLOD fixed to 0", DEFAULT_COLOR);

        return false;
    }

    return true;
}

bool CWorldParam::ShowFootprintsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Showing foot prints.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Footprints;
    } else {
        ConsoleWrite("Hiding foot prints.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Footprints;
    }

    return true;
}

bool CWorldParam::FootstepBiasCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float bias;
    sscanf(value, "%f", &bias);

    if (bias < 0.0f || bias > 1.0f) {
        ConsoleWrite("Footstep bias must be in the range (0, 1)", DEFAULT_COLOR);

        return false;
    }

    char buffer[256];
    sprintf(buffer, "Footstep bias set to %f", bias);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    return true;
}

bool CWorldParam::HardwareOcclusionCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Using hardware occlusion test.", DEFAULT_COLOR);
    } else {
        ConsoleWrite("Disabled hardware occlusion test.", DEFAULT_COLOR);
    }

    return true;
}

bool CWorldParam::WorldPoolUsageCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrCmpI(value, "Dynamic", STORM_MAX_STR)) {
        ConsoleWrite("WorldPoolUsage must be Stream, Dynamic or Static.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("WorldPoolUsage set on restart.", DEFAULT_COLOR);

    return true;
}

bool CWorldParam::TerrainAlphaBitDepthCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t depth = SStrToInt(value);

    if (depth == 4 || depth == 8) {
        char buffer[256];
        sprintf(buffer, "Alpha map bit depth set to %dbit on restart.", depth);
        ConsoleWrite(buffer, DEFAULT_COLOR);

        return true;
    }

    ConsoleWrite("Alpha map bit depth must be 4 or 8.", DEFAULT_COLOR);

    return false;
}

bool CWorldParam::GroundEffectDensityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t density = SStrToInt(value);

    if (density < 16 || density > 256) {
        char buffer[256];
        sprintf(buffer, "Ground effect density must be in range %d to %d.", 16, 256);
        ConsoleWriteA(buffer, DEFAULT_COLOR);

        return false;
    }

    World::SetDetailDoodadDensity(density);

    return true;
}

bool CWorldParam::GroundEffectDistCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float dist = SStrToFloat(value);

    if (dist < 0.0f || dist > 140.0f) {
        char buffer[256];
        sprintf(buffer, "Ground effect distance must be in range %0f to %0f.", 0.0, 140.0);
        ConsoleWriteA(buffer, DEFAULT_COLOR);

        return false;
    }

    World::SetDetailDoodadDist(dist);

    return true;
}

bool CWorldParam::ObjectFadeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Object distance fade enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_ObjectFade;
    } else {
        ConsoleWrite("Object distance fade disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_ObjectFade;
    }

    return true;
}

bool CWorldParam::ObjectFadeZFillCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Object distance fade ZFill pass enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_ObjectFadeZFill;
    } else {
        ConsoleWrite("Object distance fade ZFill pass disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_ObjectFadeZFill;
    }

    return true;
}

bool CWorldParam::FarClipOverrideCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value) > 1) {
        ConsoleWrite("farClipOverride must be 0 or 1.", DEFAULT_COLOR);

        return false;
    }

    return true;
}

bool CWorldParam::EnvironmentDetailCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float detail = SStrToFloat(value);

    if (detail < 0.5f) {
        detail = 0.5f;
    } else if (detail > 1.5f) {
        detail = 1.5f;
    }

    CWorldScene::ScaleFadeDist(detail);

    return true;
}

bool CWorldParam::ExtShadowQualityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t mode = SStrToInt(value);
    ConsoleWrite(CShadowCache::GetShadowModeDesc(mode), DEFAULT_COLOR);

    if (!CShadowCache::ValidateShadowMode(static_cast<EShadowMode>(mode))) {
        return false;
    }

    CShadowCache::SetShadowMode(static_cast<EShadowMode>(mode));

    return true;
}

bool CWorldParam::ProjectedTexturesCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Projected textures enabled.", DEFAULT_COLOR);
        CWorld::enables2 |= Enable_ProjectedTextures;
    } else {
        ConsoleWrite("Projected textures disabled.", DEFAULT_COLOR);
        CWorld::enables2 &= ~Enable_ProjectedTextures;
    }

    return true;
}

bool CWorldParam::SpecularCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    if (!SStrToInt(newValue)) {
        ConsoleWrite("Specular disabled on restart.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Specular;

        return true;
    }

    if (g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel] <= GxShPS_none) {
        ConsoleWrite("Specular not enabled.  Requires pixel shaders.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("Specular enabled on restart.", DEFAULT_COLOR);
    CWorld::enables |= Enables::Enable_Specular;

    return true;
}

bool CWorldParam::MapObjLightLODCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t lod = SStrToInt(value);

    if (lod > 2) {
        ConsoleWrite("MapObjLightLOD must be 0-2", DEFAULT_COLOR);

        return false;
    }

    s_mapObjLightLOD = lod;

    return true;
}

bool CWorldParam::BaseMipCallback(CVar* var, const char* oldValue, const char* newValue, void* arg) {
    uint32_t level = SStrToInt(newValue);

    if (level == g_theGxDevicePtr->DeviceBaseMipLevel()) {
        return true;
    }

    if (level <= 1) {
        g_theGxDevicePtr->DeviceSetBaseMipLevel(level);
        TextureNotifyGxRestart();
        UpdateAllPortraits();
        World::s_texCacheDirty = 1;

        char buffer[256];
        SStrPrintf(buffer, sizeof(buffer), "BaseMip level changed to %d", level);
        ConsoleWrite(buffer, DEFAULT_COLOR);

        return true;
    }

    ConsoleWrite("BaseMip must be 0 or 1", DEFAULT_COLOR);

    return false;
}

bool CWorldParam::BspCacheCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        if (g_BspDigestCache) {
            ConsoleWrite("Enabling BSP node cache (already enabled, so clearing content.)", DEFAULT_COLOR);
            g_BspDigestCache->Reset();
        } else {
            ConsoleWrite("Enabling BSP node cache (first time - starting up)", DEFAULT_COLOR);
            void* mem = SMemAlloc(sizeof(CAaBspDigestCache), __FILE__, __LINE__, 0);
            g_BspDigestCache = mem ? new (mem) CAaBspDigestCache() : nullptr;
        }
    } else if (g_BspDigestCache) {
        ConsoleWrite("Disabling BSP node cache.", DEFAULT_COLOR);
        CAaBspDigestCache* cache = g_BspDigestCache;

        if (cache) {
            cache->Reset();
            delete cache;
        }

        g_BspDigestCache = nullptr;
    } else {
        ConsoleWrite("BSP node cache already disabled.", DEFAULT_COLOR);
    }

    return true;
}

bool CWorldParam::HWPCFCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t enable = SStrToInt(value);
    uint32_t previous = CWorld::enables2;

    if (enable) {
        if (!g_theGxDevicePtr->Caps().m_rttFormat[12]) {
            ConsoleWrite("Hardware PCF not supported by this graphics card.", DEFAULT_COLOR);

            return false;
        }

        ConsoleWrite("Hardware PCF enabled.", DEFAULT_COLOR);
        CWorld::enables2 |= Enable_HwPcf;
    } else {
        ConsoleWrite("Hardware PCF disabled.", DEFAULT_COLOR);
        CWorld::enables2 &= ~Enable_HwPcf;
    }

    if (previous != CWorld::enables2) {
        CShaderEffect::SetUsePcfFiltering((CWorld::enables2 & Enable_HwPcf) != 0);
        CShadowCache::NotifyTexturesRecreate();
        CMap::InitializePCFShaders();
    }

    return true;
}

bool CWorldParam::GxTextureCacheSizeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t size = SStrToInt(value);

    if (size) {
        World::s_texCacheOverride = size << 20;
        g_theGxDevicePtr->TexSetCacheSize(size << 20);

        char buffer[256];
        sprintf(buffer, "Texture cache size set to %dMB.", size);
        ConsoleWrite(buffer, DEFAULT_COLOR);
    } else {
        World::s_texCacheOverride = 0;
        World::s_texCacheDirty = 1;
        ConsoleWrite("Texture cache size set to default.", DEFAULT_COLOR);
    }

    return true;
}

void CWorldParam::Initialize() {
    CWorldParam::cvar_farClipOverride = CVar::Register("farClipOverride", "Override old world graphic settings", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::FarClipOverrideCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_lod = CVar::Register("lod", "Video option: Toggle Lod", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::LodCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_mapShadows = CVar::Register("mapShadows", "Video option: Toggle map shadows", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::MapShadowsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_maxLights = CVar::Register("MaxLights", "Max number of hardware lights", CVAR_FLAGS::CVAR_ARCHIVE, "4", CWorldParam::MaxLightsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_shadowLevel = CVar::Register("shadowLevel", "Terrain shadow map mip level", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ShadowLevelCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_texLodBias = CVar::Register("texLodBias", "Texture LOD Bias", CVAR_FLAGS::CVAR_ARCHIVE, "0.0", CWorldParam::TexLodBiasCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_farClip = CVar::Register("farclip", "Far clip plane distance", CVAR_FLAGS::CVAR_ARCHIVE, "350", CWorldParam::FarClipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_nearClip = CVar::Register("nearclip", "Near clip plane distance", CVAR_FLAGS::CVAR_ARCHIVE, "0.2", CWorldParam::NearClipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_specular = CVar::Register("specular", "Specularity", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::SpecularCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_mapObjLightLOD = CVar::Register("mapObjLightLOD", "Map object light LOD", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::MapObjLightLODCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_particleDensity = CVar::Register("particleDensity", "Video option: Particle density", CVAR_FLAGS::CVAR_ARCHIVE, "1.0", CWorldParam::ParticleDensityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_waterLOD = CVar::Register("waterLOD", "Water geometry LOD", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::WaterLodCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_baseMip = CVar::Register("baseMip", "base mipmap level", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::BaseMipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_horizonFarClip = CVar::Register("horizonFarclipScale", "Far clip plane scale for horizon", CVAR_FLAGS::CVAR_ARCHIVE, "4.0", CWorldParam::HorizonFarClipScaleCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_horizonNearClip = CVar::Register("horizonNearclipScale", "Near clip plane scale for horizon", CVAR_FLAGS::CVAR_ARCHIVE, "0.7", CWorldParam::HorizonNearClipScaleCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_showFootprints = CVar::Register("showfootprints", "toggles rendering of footprints", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ShowFootprintsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_bspCache = CVar::Register("bspcache", "BSP node caching", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::BspCacheCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_footstepBias = CVar::Register("footstepBias", "Unit footstep depth bias", CVAR_FLAGS::CVAR_ARCHIVE, "0.125", CWorldParam::FootstepBiasCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_occlusion = CVar::Register("occlusion", "Use hardware occlusion test", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::HardwareOcclusionCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_worldPoolUsage = CVar::Register("worldPoolUsage", "CGxPool usage static/dynamic", CVAR_FLAGS::CVAR_ARCHIVE, "Dynamic", CWorldParam::WorldPoolUsageCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_terrainAlphaBitDepth = CVar::Register("terrainAlphaBitDepth", "Terrain alpha map bit depth", CVAR_FLAGS::CVAR_ARCHIVE, "8", CWorldParam::TerrainAlphaBitDepthCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_groundEffectDensity = CVar::Register("groundEffectDensity", "Ground effect density", CVAR_FLAGS::CVAR_ARCHIVE, "16", CWorldParam::GroundEffectDensityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_groundEffectDist = CVar::Register("groundEffectDist", "Ground effect dist", CVAR_FLAGS::CVAR_ARCHIVE, "70.0", CWorldParam::GroundEffectDistCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_objectFade = CVar::Register("objectFade", "Fade objects into view", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ObjectFadeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_objectFadeZFill = CVar::Register("objectFadeZFill", "Fade objects using ZFill pass ", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ObjectFadeZFillCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_environmentDetail = CVar::Register("environmentDetail", "Environment detail", CVAR_FLAGS::CVAR_ARCHIVE, "1.0", CWorldParam::EnvironmentDetailCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_hwPCF = CVar::Register("hwPCF", "Hardware PCF Filtering", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::HWPCFCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernBuildingReflections = CVar::Register("modernBuildingReflections", "The metal and the glass of the newer buildings show what is around (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernBuildingLayers = CVar::Register("modernBuildingLayers", "The walls of the newer buildings have all of their textures, or the first one alone (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_extShadowQuality = CVar::Register("extShadowQuality", "Quality of exterior shadows (0-5)", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ExtShadowQualityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_projectedTextures = CVar::Register("projectedTextures", "Projected Textures", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ProjectedTexturesCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_gxTextureCacheSize = CVar::Register("gxTextureCacheSize", "GX Texture Cache Size", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::GxTextureCacheSizeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernGround = CVar::Register("modernGround", "Draws the ground of the newer maps from the card (0-1), from the next map loaded on", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernFarGround = CVar::Register("modernFarGround", "Draws the ground of the newer maps from its own coarse files where it is far (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernGroundLightScale = CVar::Register("modernGroundLightScale", "The size of the pictures that give the programs of the newer client the shadows and the lamps, to that of the screen (0.25-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    ScreenPassDraw::Register();
    ScreenFogDraw::Register();
    PlaceFogDraw::Register();
    SmoothEdges::Register();
    PlacedObjects::Register();
    SkyDraw::Register();
    GrassDraw::Register();
    WaterDraw::Register();
    DetailLevels::Register();
    CWorldParam::cvar_modernModels = CVar::Register("modernModels", "Shows the models that the newer maps and buildings name by number, from the next map loaded on", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernPlayerLamp = CVar::Register("modernPlayerLamp", "Where the programs of the newer client draw the map, the character of the player carries a light, as in that client (0-1). There is none with MaxLights 1", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernStockModels = CVar::Register("modernStockModels", "Where the programs of the newer client draw the map, has them draw the models of the stock files too (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernStockMaps = CVar::Register("modernStockMaps", "Draws the maps of the older files with the programs of the newer client (0-1), from the next map loaded on", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernModelsEverywhere = CVar::Register("modernModelsEverywhere", "On the stock maps too, draws the models of the newer files with the programs of the player's files (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_modernParticles = CVar::Register("modernParticles", "Draws the particles of the newer models, with the particle programs of the player's files (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    ModelFileParticles::SetSetting([] { return CWorldParam::cvar_modernParticles->m_intValue != 0; });
    // The setting of the water (WaterDraw::Register): one for all that bends what is behind it.
    ModelFileParticles::SetBending([] {
        static const CVar* const s_refraction = CVar::Lookup("refraction");
        return static_cast<uint32_t>(std::max(s_refraction->m_intValue, 0));
    });
    CVar::Register("spellEffectLevel", "Video Option: Spell Effects", CVAR_FLAGS::CVAR_ARCHIVE, "9", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);

    AddConsoleDeviceDefaultCallback(CWorldParam::SetDefaults);

    if (ConsoleDeviceHardwareChanged()) {
        for (uint32_t page = OPTION_PAGE_0; page < NUM_OPTION_PAGES; page++) {
            CWorldParam::SetDefaults(static_cast<OPTION_PAGE>(page));
        }
    }

    CVar* videoOptionsVersion = CVar::Lookup("videoOptionsVersion");

    if (!videoOptionsVersion || videoOptionsVersion->m_intValue < 2) {
        CWorldParam::SetDefaultParticleDensity();
        CWorldParam::SetDefaultProjectedTextures();
    }
}
