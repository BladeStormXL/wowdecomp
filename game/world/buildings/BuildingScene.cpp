#include "game/world/buildings/BuildingScene.h"
#include <algorithm>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/c4vector.h"
#include "engine/models/M2Light.h"
#include "engine/storm/storm.h"
#include "game/world/World.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/map/CMap.h"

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

/** The fog of the client: a straight line between two distances, raised to a power, of one colour. */
ModernPrograms::Fog MakeFog(const DNFogInfo& now) {
    ModernPrograms::Fog fog;
    fog.older = true;
    fog.olderPower = now.density;
    fog.start = now.start;
    fog.end = now.end;
    fog.nearColour = fog.farColour = fog.lowNearColour = fog.lowFarColour = Values(now.color);
    return fog;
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

/// No file has it, and no program is for it.
constexpr uint32_t NO_SHADER = UINT32_MAX;

} // namespace

bool BuildingScene::ReadsLayers(const BuildingMaterial& material) {
    return ModernPrograms::BuildingVertexNeeds(material.fileShader) & LAYERS;
}

void BuildingScene::Open(const C44Matrix& toView) {
    this->m_isPrepared = false;
    this->m_places.clear();
    this->m_surfaces.clear();
    this->m_lights.clear();

    const DayNight::DNInfo& info = *DayNight::GetInfo();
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
    frame.light.sunDirection = Values(CMap::s_mapLight->light.m_dir);
    frame.light.sunColour = Values(info.light1.diffuse);
    frame.light.skyAmbient = frame.light.horizonAmbient = frame.light.groundAmbient = Values(info.light1.ambient);
    this->m_hasFog = g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog);

    if (this->m_hasFog) {
        this->m_fogs[0] = MakeFog(info.fog);
        this->m_groupFogs[0] = MakeFog(info.fogInterior);
        frame.fogs = this->m_fogs;
        this->m_frame.groupFogs = this->m_groupFogs;
    }
}

uint32_t BuildingScene::AddPlace(const C44Matrix& toWorld) {
    ModernPrograms::BuildingPlacement& place = this->m_places.emplace_back();
    place.toGround = Values(toWorld);
    place.previousToGround = place.toGround;
    return static_cast<uint32_t>(this->m_places.size() - 1);
}

uint32_t BuildingScene::AddSurface(const BuildingMaterial& material, EGxBlend blend, std::span<const uint32_t> textures) {
    BuildingViewSurface& surface = this->m_surfaces.emplace_back();
    ModernPrograms::BuildingMaterial& to = surface.material;
    // The programs have nothing for the other ways to mix.
    to.shader = blend <= GxBlend_Add ? material.fileShader : NO_SHADER;
    to.blend = BlendOf(blend);
    to.unlit = material.flags & BuildingMaterial::F_UNLIT;
    to.unfogged = material.flags & BuildingMaterial::F_UNFOGGED;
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
    } else if (group.isWindow) {
        light.ownOutside = true;
        light.outsideAmbient = light.skyAmbient = light.horizonAmbient = light.groundAmbient = Values(day.mid1);
        light.outsideSunColour = light.sunColour = Values(day.mid0);
    }

    if (group.isHighlighted) {
        light.highlight = Values(day.ambient);
    }

    if (group.hasRoomFog && this->m_hasFog) {
        light.fogs[0] = ModernPrograms::BuildingGroupFog(this->m_frame, 0);
        light.fogCount = 1;
    }

    return static_cast<uint32_t>(this->m_lights.size() - 1);
}

void BuildingScene::Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts) {
    BuildingView view;
    view.frame = this->m_frame;
    // Without the lamps and the shadows of the client: what stands for them is neutral.
    view.quality.shadows = false;
    view.quality.occlusion = false;
    view.quality.localLights = false;
    view.quality.fogGrid = false;
    view.ways.lights = ModernPrograms::BuildingLightSource::Cells;
    view.places = this->m_places;
    view.surfaces = this->m_surfaces;
    view.lights = this->m_lights;
    view.parts = parts;
    renderer.Prepare(view);
    this->m_isPrepared = true;
}
