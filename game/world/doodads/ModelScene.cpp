#include "game/world/doodads/ModelScene.h"
#include <algorithm>
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/ModelFilePrograms.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/buildings/BuildingScene.h"
#include "game/world/map/CMap.h"

namespace {

/// The scene of a view none of whose buildings opened one, and what it was opened for.
BuildingScene s_own;
int32_t s_ownFrame = -1;
C44Matrix s_ownView;

bool Applies(const CM2Scene& scene) {
    return &scene == World::s_m2Scene && CMap::s_map.filesByNumber;
}

bool FindFrame(const C44Matrix& toView, ModernPrograms::SceneFrame& frame) {
    BuildingRenderer* const renderer = g_theGxDevicePtr->Buildings();

    if (!renderer || !renderer->HasPrograms()) {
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

} // namespace

void ModelScene::Register() {
    ModelFilePrograms::SetSource({ Applies, FindFrame, [] { return CWorldParam::cvar_modernStockModels->m_intValue != 0; } });
}
