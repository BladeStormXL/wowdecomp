#include "game/world/doodads/ModelScene.h"
#include <algorithm>
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/models/ModelFilePrograms.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/buildings/BuildingScene.h"
#include "game/world/lighting/PlayerLamp.h"
#include "game/world/lighting/ViewFrame.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapLoad.h"
#include "game/world/visibility/ScreenPassDraw.h"

namespace {

/// The scene of a view none of whose buildings opened one, and what it was opened for.
BuildingScene s_own;
int32_t s_ownFrame = -1;
C44Matrix s_ownView;

/// The models of the world: on a map these programs draw, and on the others where the setting asks for it.
bool Applies(const CM2Scene& scene) {
    return &scene == World::s_m2Scene && (CMap::DrawsNewer() || CWorldParam::cvar_modernModelsEverywhere->m_intValue != 0);
}

/// On a map the programs of the game draw, the models of the stock files keep them: what is drawn from the stock files alone does not change.
bool TakesStockModels() {
    return CMap::DrawsNewer() && CWorldParam::cvar_modernStockModels->m_intValue != 0;
}

/// There a model outside has the light of a stock one: the sun its place lets through, and the ambient colour of a unit. FitLight then fits it
/// to the shadows of the game. Where these programs draw the map all of it has the light of the frame, and nothing is fitted.
bool HasOwnLight() {
    return !CMap::DrawsNewer();
}

void FitLight(ModernPrograms::Light& light) {
    if (HasSunMaps() && ScreenPassDraw::ShowsSunShadows()) {
        ViewFrame::FitToGameShadows(light);
    }
}

bool FindFrame(const C44Matrix& toView, ModernPrograms::SceneFrame& frame) {
    BuildingRenderer* const renderer = g_theGxDevicePtr->Buildings();

    // The scene is made even where no program draws a building.
    if (!renderer) {
        return false;
    }

    BuildingScene* scene = BuildingDraw::PrepareScene();

    if (!scene) {
        const int32_t now = g_theGxDevicePtr->m_frameCount;

        if (s_ownFrame != now || !std::equal(&toView.a0, &toView.a0 + 16, &s_ownView.a0)) {
            s_ownFrame = now;
            s_ownView = toView;
            s_own.Open(toView);
        }

        if (!s_own.IsPrepared() || !renderer->IsCurrent()) {
            s_own.Prepare(*renderer, {});
        }

        scene = &s_own;
    }

    frame = scene->Frame();
    return renderer->IsCurrent();
}

/// The setting of the sheets the game lays on the ground itself hides those of the newer files as well. Without a depth of the view to lay them on
/// they are drawn as they lie in their files.
ModelFilePrograms::DecalUse FindDecalUse() {
    if (!CWorldParam::cvar_projectedTextures->m_intValue) {
        return ModelFilePrograms::DecalUse::Hidden;
    }

    return ScreenPassDraw::ExpectsDepth() ? ModelFilePrograms::DecalUse::Drawn : ModelFilePrograms::DecalUse::Kept;
}

/// The models of the map and of its buildings are a part of the place. Those of the server, the characters and what they hold stand on it.
bool TakesDecals(const CM2Model& model) {
    const CM2Model* root = &model;

    while (root->m_attachParent) {
        root = root->m_attachParent;
    }

    if (root->m_lightingCallback != CMapStaticEntity::ModelLightingCallback || !root->m_lightingArg) {
        return false;
    }

    return (static_cast<const CMapStaticEntity*>(root->m_lightingArg)->GetType() & CMapBaseObj::Type_DoodadDef) != 0;
}

} // namespace

void ModelScene::Register() {
    ModelFilePrograms::SetSource({ Applies, FindFrame, TakesStockModels,
        [](ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways) {
            // The buildings give their scene the choice of the shadow: the models are drawn with that scene.
            ViewFrame::FindQuality(HasSunMaps() && ScreenPassDraw::ShowsSunShadows(), quality, ways);
            // As the renderer of the buildings has it: no maps of the sun without its shadow.
            ways.shadowMaps = ways.shadowMaps && quality.shadows;
        },
        HasOwnLight, FitLight, ScreenPassDraw::HasModels, [] { return PlayerLamp::FindBearer(); }, FindDecalUse, TakesDecals });
}
