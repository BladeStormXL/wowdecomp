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
    this->m_places.clear();
    this->m_surfaces.clear();
    this->m_lights.clear();
    this->m_view = &ViewFrame::OfView(toView);
}

uint32_t BuildingScene::AddPlace(const C44Matrix& toWorld) {
    ModernPrograms::BuildingPlacement& place = this->m_places.emplace_back();
    place.toGround = Values(toWorld);
    place.previousToGround = place.toGround;
    // The glow of a lantern on the outside of a building is in the colours of its vertices, and is added to the light of the day.
    place.bakedOutside = 1.0f;
    return static_cast<uint32_t>(this->m_places.size() - 1);
}

uint32_t BuildingScene::AddSurface(const BuildingMaterial& material, uint32_t shader, EGxBlend blend, std::span<const uint32_t> textures, const SurfaceUse& use) {
    BuildingViewSurface& surface = this->m_surfaces.emplace_back();
    ModernPrograms::BuildingMaterial& to = surface.material;
    // The programs have nothing for the other ways to mix.
    to.shader = KnowsBlend(blend) ? shader : NO_SHADER;
    to.blend = BlendOf(blend);
    to.unlit = use.isUnlit;
    to.unfogged = !use.isFogged;
    to.clampU = material.flags & BuildingMaterial::F_CLAMP_S;
    to.clampV = material.flags & BuildingMaterial::F_CLAMP_T;
    to.tint = Values(material.diffColor);

    if (use.hasGlow && material.flags & BuildingMaterial::F_SIDN) {
        to.glow = Values(material.frameSidnColor);
    }

    std::copy_n(textures.begin(), std::min(textures.size(), surface.textures.size()), surface.textures.begin());
    return static_cast<uint32_t>(this->m_surfaces.size() - 1);
}

uint32_t BuildingScene::AddLight(const GroupLight& group) {
    const ModernPrograms::Light& outside = this->m_view->Frame().frame.light;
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
        light.fogCount = this->m_view->RoomFogCount();

        for (uint32_t i = 0; i < light.fogCount; i++) {
            light.fogs[i] = ModernPrograms::BuildingGroupFog(this->m_view->Frame(), i);
        }
    }

    return static_cast<uint32_t>(this->m_lights.size() - 1);
}

void BuildingScene::Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts) {
    BuildingView view;
    view.frame = this->m_view->Frame();
    ViewFrame::FindQuality(this->m_view->Sun().count != 0, view.quality, view.ways);
    view.quality.occlusion = this->m_passes.drawn && this->m_passes.occlusion;

    view.passes = this->m_passes.drawn;
    view.depthEqual = this->m_passes.depthEqual;
    view.lamps = this->Lamps();

    view.sun = this->m_view->Sun();
    view.places = this->m_places;
    view.surfaces = this->m_surfaces;
    view.lights = this->m_lights;
    view.parts = parts;
    renderer.Prepare(view);
    this->m_isPrepared = true;
}
