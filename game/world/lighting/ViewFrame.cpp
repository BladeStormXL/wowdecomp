#include "game/world/lighting/ViewFrame.h"
#include <algorithm>
#include <cmath>
#include <tuple>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/LampCells.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Scene.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/buildings/BuildingLamps.h"
#include "game/world/buildings/BuildingLights.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/lighting/PlayerLamp.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/ViewAmbient.h"
#include "game/world/terrain/ViewFogs.h"
#include "game/world/visibility/ScreenPassDraw.h"

namespace {

ModernPrograms::Vector3 Values(const C3Vector& value) {
    return { value.x, value.y, value.z };
}

ModernPrograms::Matrix Values(const C44Matrix& matrix) {
    ModernPrograms::Matrix values;
    std::copy_n(&matrix.a0, values.m.size(), values.m.begin());
    return values;
}

/// One light is the sun.
bool HasLamps() {
    return CWorldParam::cvar_maxLights->m_intValue > 1;
}

} // namespace

ViewFrame& ViewFrame::OfView(const C44Matrix& toView) {
    static ViewFrame s_view;
    static int32_t s_frame = -1;
    static C44Matrix s_toView;
    static C3Vector s_origin;
    const C3Vector& origin = CWorldScene::s_activeWorldView;
    const int32_t frame = g_theGxDevicePtr->m_frameCount;

    if (s_frame != frame || !std::equal(&toView.a0, &toView.a0 + 16, &s_toView.a0) || origin.x != s_origin.x || origin.y != s_origin.y || origin.z != s_origin.z) {
        s_frame = frame;
        s_toView = toView;
        s_origin = origin;
        s_view.Open(toView);
    }

    return s_view;
}

void ViewFrame::Open(const C44Matrix& toView) {
    this->m_hasLamps = false;
    this->m_lamps.clear();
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

void ViewFrame::FindLamps() {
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
    std::erase_if(this->m_lamps, [this](const ModernPrograms::Lamp& lamp) { return !ReachesView(this->m_frame.frame, lamp); });
    std::ranges::sort(this->m_lamps, {}, [](const ModernPrograms::Lamp& lamp) {
        const ModernPrograms::Vector3& place = lamp.place;
        return std::tuple(place.x * place.x + place.y * place.y + place.z * place.z, place.x, place.y, place.z, lamp.end, lamp.colour.x, lamp.colour.y, lamp.colour.z);
    });

    C3Vector place;

    if (PlayerLamp::Find(place)) {
        ModernPrograms::Lamp lamp;
        lamp.place = Values(place - eye);
        lamp.colour = { 1.0f, 1.0f, 1.0f };
        lamp.start = PlayerLamp::START;
        lamp.end = PlayerLamp::END;
        CAaSphere ball;

        if (PlayerLamp::FindBearer(ball)) {
            ModernPrograms::Lamp bearer;
            bearer.place = Values(ball.c - eye);
            bearer.end = ball.r;

            // Out of sight nothing is made for it.
            if (ReachesView(this->m_frame.frame, bearer)) {
                lamp.bearerPlace = bearer.place;
                lamp.bearerReach = bearer.end;
            }
        }

        // The first of all: a far camera would else have those near it take its place.
        if (ReachesView(this->m_frame.frame, lamp)) {
            this->m_lamps.insert(this->m_lamps.begin(), lamp);
        }
    }
}

std::span<const ModernPrograms::Lamp> ViewFrame::Lamps() {
    if (!this->m_hasLamps && HasLamps()) {
        this->m_hasLamps = true;
        this->FindLamps();
    }

    return this->m_lamps;
}

void ViewFrame::FitToGameShadows(ModernPrograms::Light& light) {
    // As world-programs/Shadow.hlsli has it, whatever the light of the place says of its shadows.
    constexpr float LEFT_IN_SHADOW = 0.7f;
    // The mean cosine of the half of a ball the sun shines on.
    constexpr float FACING = 0.5f;
    const float up = std::clamp(-light.sunDirection.z, 0.0f, 1.0f);
    const float across = std::sqrt(1.0f - up * up);

    const auto fit = [&](float& sun, float& sky, float& horizon) {
        // Where the ambient light is strong a shadow of the game takes more than the sun gives: then the sun stays whole.
        const float moved = std::max(LEFT_IN_SHADOW * sun - (1.0f - LEFT_IN_SHADOW) * sky / FACING, 0.0f);
        sun -= moved;
        sky += moved * up;
        horizon += moved * across * FACING;
    };

    fit(light.sunColour.x, light.skyAmbient.x, light.horizonAmbient.x);
    fit(light.sunColour.y, light.skyAmbient.y, light.horizonAmbient.y);
    fit(light.sunColour.z, light.skyAmbient.z, light.horizonAmbient.z);
}

void ViewFrame::FindQuality(bool hasSunMaps, ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways) {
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
