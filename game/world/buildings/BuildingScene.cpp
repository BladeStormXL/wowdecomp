#include "game/world/buildings/BuildingScene.h"
#include <algorithm>
#include <tuple>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/LampCells.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/c4vector.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Scene.h"
#include "engine/storm/storm.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/buildings/BuildingLamps.h"
#include "game/world/buildings/BuildingLights.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/lighting/PlayerLamp.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/ViewAmbient.h"
#include "game/world/terrain/ViewFogs.h"
#include "game/world/visibility/ScreenPassDraw.h"

namespace {

/// What a BuildingLayersVertex holds.
constexpr uint32_t LAYERS = ModernPrograms::BUILDING_COORDINATES_3 | ModernPrograms::BUILDING_COORDINATES_4 | ModernPrograms::BUILDING_WEIGHTS;

ModernPrograms::Vector3 Values(const C3Vector& value) {
    return { value.x, value.y, value.z };
}

ModernPrograms::Vector3 Values(const CImVector& color) {
    return Values(C3Vector(color));
}

ModernPrograms::Matrix Values(const C44Matrix& matrix) {
    ModernPrograms::Matrix values;
    std::copy_n(&matrix.a0, values.m.size(), values.m.begin());
    return values;
}

ModernPrograms::BuildingBlend BlendOf(EGxBlend blend) {
    switch (blend) {
        case GxBlend_Opaque:
            return ModernPrograms::BuildingBlend::Opaque;

        case GxBlend_AlphaKey:
            return ModernPrograms::BuildingBlend::CutOut;

        case GxBlend_Alpha:
            return ModernPrograms::BuildingBlend::Blended;

        default:
            return ModernPrograms::BuildingBlend::Added;
    }
}

/// One light is the sun.
bool HasLamps() {
    return CWorldParam::cvar_maxLights->m_intValue > 1;
}

/// No file has it, and no program is for it.
constexpr uint32_t NO_SHADER = UINT32_MAX;

/// The ambient light that shows a texture as it is.
constexpr ModernPrograms::Vector3 UNLIT = { 1.0f, 1.0f, 1.0f };

} // namespace

bool BuildingScene::ReadsLayers(const BuildingMaterial& material) {
    return ModernPrograms::BuildingVertexNeeds(material.fileShader) & LAYERS;
}

void BuildingScene::Open(const C44Matrix& toView) {
    this->m_isPrepared = false;
    this->m_passes = {};
    this->m_hasLamps = false;
    this->m_lamps.clear();
    this->m_places.clear();
    this->m_surfaces.clear();
    this->m_lights.clear();

    this->m_frame = {};
    ModernPrograms::Frame& frame = this->m_frame.frame;
    frame.origin = Values(CWorldScene::s_activeWorldView);
    frame.groundToView = Values(toView);
    frame.viewToClip = Values(g_theGxDevicePtr->m_projNative);
    frame.previousGroundToView = frame.groundToView;
    frame.previousViewToClip = frame.viewToClip;
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    frame.width = static_cast<uint32_t>(window.maxX - window.minX);
    frame.height = static_cast<uint32_t>(window.maxY - window.minY);
    // The numbers the ground is given.
    CM2Lighting lighting(C3Vector(0.0f, 0.0f, 0.0f));
    lighting.AddLight(&CMap::s_mapLight->light);
    C3Vector direction;
    C3Vector ambient;
    C3Vector diffuse;
    C3Vector specular;
    lighting.GetSunLight(direction, ambient, diffuse, specular);
    frame.light.sunDirection = Values(direction);
    frame.light.sunColour = Values(diffuse);
    const ViewAmbient sides = MakeViewAmbient(ambient);
    frame.light.skyAmbient = Values(ambient);
    frame.light.horizonAmbient = Values(sides.horizon);
    frame.light.groundAmbient = Values(sides.ground);
    this->m_sun = ScreenPassDraw::ShowsSunShadows() ? FindSunMaps(toView) : BuildingSunMaps();
    this->m_fogs = MakeViewFogs();
    this->m_roomFogs = MakeRoomFogs();
    frame.fogs = this->m_fogs.View();
    this->m_frame.groupFogs = this->m_roomFogs.View();
}

uint32_t BuildingScene::AddPlace(const C44Matrix& toWorld) {
    ModernPrograms::BuildingPlacement& place = this->m_places.emplace_back();
    place.toGround = Values(toWorld);
    place.previousToGround = place.toGround;
    // The glow of a lantern on the outside of a building is in the colours of its vertices, and is added to the light of the day.
    place.bakedOutside = 1.0f;
    return static_cast<uint32_t>(this->m_places.size() - 1);
}

uint32_t BuildingScene::AddSurface(const BuildingMaterial& material, EGxBlend blend, std::span<const uint32_t> textures, const SurfaceUse& use) {
    BuildingViewSurface& surface = this->m_surfaces.emplace_back();
    ModernPrograms::BuildingMaterial& to = surface.material;
    // The programs have nothing for the other ways to mix.
    to.shader = blend <= GxBlend_Add ? material.fileShader : NO_SHADER;
    to.blend = BlendOf(blend);
    to.unlit = use.isUnlit;
    to.unfogged = !use.isFogged;
    to.clampU = material.flags & BuildingMaterial::F_CLAMP_S;
    to.clampV = material.flags & BuildingMaterial::F_CLAMP_T;
    to.tint = Values(material.diffColor);

    if (material.flags & BuildingMaterial::F_SIDN) {
        to.glow = Values(material.frameSidnColor);
    }

    std::copy_n(textures.begin(), std::min(textures.size(), surface.textures.size()), surface.textures.begin());
    return static_cast<uint32_t>(this->m_surfaces.size() - 1);
}

uint32_t BuildingScene::AddLight(const GroupLight& group) {
    const ModernPrograms::Light& outside = this->m_frame.frame.light;
    const DNLightInfo& day = DayNight::GetInfo()->light1;
    ModernPrograms::BuildingLight& light = this->m_lights.emplace_back();
    light.skyAmbient = light.horizonAmbient = light.groundAmbient = Values(group.room);

    if (group.isLitAsOutside) {
        light.skyAmbient = outside.skyAmbient;
        light.horizonAmbient = outside.horizonAmbient;
        light.groundAmbient = outside.groundAmbient;
        light.sunColour = outside.sunColour;
    } else if (group.isBetween && group.isUnlit) {
        light.ownOutside = true;
        light.outsideAmbient = UNLIT;
    } else if (group.isWindow) {
        light.ownOutside = true;
        light.outsideAmbient = Values(day.mid1);
        light.outsideSunColour = Values(day.mid0);

        if (!group.isBetween) {
            light.skyAmbient = light.horizonAmbient = light.groundAmbient = light.outsideAmbient;
            light.sunColour = light.outsideSunColour;
        }
    }

    if (group.isHighlighted) {
        light.highlight = Values(day.ambient);
    }

    if (group.hasRoomFog) {
        // Without any the room has those of the view.
        light.fogCount = this->m_roomFogs.count;

        for (uint32_t i = 0; i < light.fogCount; i++) {
            light.fogs[i] = ModernPrograms::BuildingGroupFog(this->m_frame, i);
        }
    }

    return static_cast<uint32_t>(this->m_lights.size() - 1);
}

void BuildingScene::FindLamps() {
    const C3Vector& eye = CWorldScene::s_activeWorldView;
    this->m_lamps.clear();

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        if (!def->mapObj || def->mapObj->lamps.empty()) {
            continue;
        }

        C44Matrix toWorld = def->mat;
        toWorld.d0 -= eye.x;
        toWorld.d1 -= eye.y;
        toWorld.d2 -= eye.z;

        for (const BuildingLamp& lamp : def->mapObj->lamps) {
            AddBuildingLamp(lamp, toWorld, this->m_lamps);
        }
    }

    this->m_pointLights.clear();
    World::s_m2Scene->GatherPointLights(this->m_pointLights);

    for (const CM2Light* light : this->m_pointLights) {
        AddBuildingLamps(*light, light->m_pos - eye, this->m_lamps);
    }

    // Only so many are taken: those behind the camera must not have the places.
    std::erase_if(this->m_lamps, [this](const ModernPrograms::BuildingLamp& lamp) { return !ReachesView(this->m_frame.frame, lamp); });
    std::ranges::sort(this->m_lamps, {}, [](const ModernPrograms::BuildingLamp& lamp) {
        const ModernPrograms::Vector3& place = lamp.place;
        return std::tuple(place.x * place.x + place.y * place.y + place.z * place.z, place.x, place.y, place.z, lamp.end, lamp.colour.x, lamp.colour.y, lamp.colour.z);
    });

    C3Vector place;

    if (PlayerLamp::Find(place)) {
        ModernPrograms::BuildingLamp lamp;
        lamp.place = Values(place - eye);
        lamp.colour = { 1.0f, 1.0f, 1.0f };
        lamp.start = PlayerLamp::START;
        lamp.end = PlayerLamp::END;

        // The first of all: a far camera would else have those near it take its place.
        if (ReachesView(this->m_frame.frame, lamp)) {
            this->m_lamps.insert(this->m_lamps.begin(), lamp);
        }
    }
}

std::span<const ModernPrograms::BuildingLamp> BuildingScene::Lamps() {
    if (!this->m_hasLamps && HasLamps()) {
        this->m_hasLamps = true;
        this->FindLamps();
    }

    return this->m_lamps;
}

void BuildingScene::FindQuality(bool hasSunMaps, ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways) {
    quality.shadows = hasSunMaps;
    quality.localLights = HasLamps();
    quality.reflections = CWorldParam::cvar_modernBuildingReflections->m_intValue != 0;
    quality.layers = CWorldParam::cvar_modernBuildingLayers->m_intValue != 0;
    // Nothing here makes a picture for them.
    quality.occlusion = false;
    quality.fogGrid = false;
    ways.lights = ModernPrograms::BuildingLightSource::Cells;
    ways.shadowMaps = true;
}

void BuildingScene::Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts) {
    BuildingView view;
    view.frame = this->m_frame;
    FindQuality(this->m_sun.count != 0, view.quality, view.ways);
    view.quality.occlusion = this->m_passes.drawn && this->m_passes.occlusion;

    view.passes = this->m_passes.drawn;
    view.depthEqual = this->m_passes.depthEqual;
    view.lamps = this->Lamps();

    view.sun = this->m_sun;
    view.places = this->m_places;
    view.surfaces = this->m_surfaces;
    view.lights = this->m_lights;
    view.parts = parts;
    renderer.Prepare(view);
    this->m_isPrepared = true;
}
