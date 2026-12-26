#include "game/world/visibility/ScreenFogDraw.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/ScreenFogRenderer.h"
#include "engine/math/C44Matrix.h"
#include "game/world/WorldParam.h"
#include "game/world/lighting/MapFogs.h"
#include "game/world/lighting/ViewFrame.h"

namespace {

namespace Modern = ModernPrograms;

CVar* s_volumeFog;
CVar* s_volumeFogLevel;
CVar* s_computeEffects;
CVar* s_blend;
CVar* s_shadows;
CVar* s_lamps;
CVar* s_boxes;

/// The frame Open said yes for, -1 for none.
int32_t s_openIn = -1;

/** The view of the last frame that had the fog, for the mix of two frames. */
struct LastView {
    /// The frame, -1 for none.
    int32_t frame = -1;
    uint32_t map = 0;
    Modern::Vector3 eye;
    Modern::Matrix toView;
};

LastView s_last;

/// Between two frames a camera that moves further, in yards, or turns by more has jumped: what the frame before had is of no use.
constexpr float JUMP = 50.0f;
constexpr float COSINE_OF_JUMP = 0.7071f;

CVar* Add(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

uint32_t Number(const CVar* setting, int32_t most) {
    return static_cast<uint32_t>(std::clamp(setting->m_intValue, 0, most));
}

Modern::FogSettings ReadSettings() {
    Modern::FogSettings settings;
    settings.volumeFog = s_volumeFog->m_intValue != 0;
    settings.volumeFogLevel = Number(s_volumeFogLevel, 3);
    settings.graphicsComputeEffects = Number(s_computeEffects, 4);
    settings.blend = static_cast<Modern::FogBlend>(Number(s_blend, 3));
    settings.bodyShadows = s_shadows->m_intValue != 0;
    settings.lamps = s_lamps->m_intValue != 0;

    // The two lowest have wider cells too, and the lowest leaves out all that costs more than the fog itself.
    if (settings.graphicsComputeEffects <= 2) {
        settings.gridWidth = 160;
        settings.gridHeight = 90;
        settings.screenFilter = Modern::FogScreenFilter::CubicAcross;
    }

    if (settings.graphicsComputeEffects <= 1) {
        settings.screenFilter = Modern::FogScreenFilter::Linear;
        settings.blend = Modern::FogBlend::Off;
        settings.bodyShadows = false;
    }

    return settings;
}

/// How the bodies that are boxes are drawn, by the setting volumeFogBoxes.
enum class Boxes : uint32_t {
    LeftOut,
    /// The number of their edge is the power of its curve: a haze that is thick nowhere.
    Soft,
    /// It is one over the power, as for the balls: the largest are walls that hide all that is thirty yards behind their side.
    Hard,
};

/**
 * The bodies that can be in the view, with their places from the eye.
 *
 * The balls were measured on pictures: how thick they are, and that the number of their edge is one over the power of its curve. No picture
 * tells either of a box, and what they give differs from a clear view to a street in which nothing is seen: they are left out by default.
 */
void FindBodies(const Modern::Vector3& eye, float reach, uint32_t level, std::vector<Modern::FogBody>& to) {
    const Boxes boxes = static_cast<Boxes>(Number(s_boxes, 2));
    to.clear();

    for (const Modern::FogBody& body : MapFogs::Bodies()) {
        const Modern::Vector3 place = { body.place.x - eye.x, body.place.y - eye.y, body.place.z - eye.z };
        const float farthest = reach + 0.5f * std::hypot(body.size.x, body.size.y, body.size.z);

        const bool isBox = !(body.flags & Modern::FOG_BODY_CUT_BY_SHADOW);

        if (body.level <= level && !(isBox && boxes == Boxes::LeftOut) && place.x * place.x + place.y * place.y + place.z * place.z < farthest * farthest) {
            to.push_back(body);
            to.back().place = place;

            if (isBox && boxes == Boxes::Soft && body.edgePower > 0.0f) {
                to.back().edgePower = 1.0f / body.edgePower;
            }
        }
    }
}

/// The view of a frame before from the ground space of now, whose origin has moved with the eye.
Modern::Matrix FromNow(const LastView& last, const Modern::Vector3& eye) {
    const double moved[3] = { static_cast<double>(eye.x) - last.eye.x, static_cast<double>(eye.y) - last.eye.y, static_cast<double>(eye.z) - last.eye.z };
    Modern::Matrix toView = last.toView;

    for (uint32_t column = 0; column < 4; column++) {
        for (uint32_t row = 0; row < 3; row++) {
            toView.m[12 + column] += static_cast<float>(moved[row] * last.toView.m[row * 4 + column]);
        }
    }

    return toView;
}

bool HasJumped(const LastView& last, const Modern::Vector3& eye, const Modern::Matrix& toView) {
    // The sum of the products of two turns is one and twice the cosine of the angle between them.
    float sum = 0.0f;

    for (uint32_t row = 0; row < 3; row++) {
        for (uint32_t column = 0; column < 3; column++) {
            sum += last.toView.m[row * 4 + column] * toView.m[row * 4 + column];
        }
    }

    return !(std::hypot(eye.x - last.eye.x, eye.y - last.eye.y, eye.z - last.eye.z) < JUMP) || !(0.5f * (sum - 1.0f) > COSINE_OF_JUMP);
}

ScreenFogRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->ScreenFog() : nullptr;
}

} // namespace

void ScreenFogDraw::Register() {
    s_volumeFog = Add("volumeFog", "The lit bodies of fog of the maps that the programs of the newer client draw (0-1). They need ssao, shadowMode or localLights: with all three at 0 there is no depth to lay them over", "1");
    s_volumeFogLevel = Add("volumeFogLevel", "The bodies of fog of a higher level are left out (0-3)", "3");
    s_computeEffects = Add("graphicsComputeEffects", "How fine the lit fog is (0-4), 0 for none", "4");
    s_blend = Add("volumeFogBlend", "How the lit fog is mixed with that of the frame before: 0 not at all, 1 as it is, 2 held to what is around it across the screen, 3 in depth as well", "1");
    s_shadows = Add("volumeFogShadows", "The lit fog has the shadow of the sun (0-1)", "1");
    s_lamps = Add("volumeFogLamps", "The lamps light the fog around them (0-1)", "1");
    s_boxes = Add("volumeFogBoxes", "The bodies of fog that are boxes, whose thickness is not known for sure: 0 left out, 1 soft, 2 with hard edges as the others have", "0");
}

void ScreenFogDraw::Open() {
    s_openIn = -1;
    ScreenFogRenderer* const renderer = Renderer();

    if (!renderer || !s_volumeFog || MapFogs::Bodies().empty()) {
        return;
    }

    ScreenFogView view;
    view.settings = ReadSettings();

    if (!Modern::HasFog(view.settings)) {
        renderer->Leave();
        return;
    }

    C44Matrix toView;
    GxXformView(toView);
    ViewFrame& frame = ViewFrame::OfView(toView);
    const Modern::Vector3& eye = frame.Frame().frame.origin;
    static std::vector<Modern::FogBody> s_bodies;
    FindBodies(eye, view.values.farEnd, view.settings.volumeFogLevel, s_bodies);

    if (s_bodies.empty()) {
        return;
    }

    view.frame = frame.Frame();
    view.bodies = s_bodies;
    view.sunMaps = frame.Sun().count;
    view.lamps = view.settings.lamps && CWorldParam::cvar_maxLights->m_intValue > 1;
    // There is no picture of noise: no fog moves by itself.
    view.moment.frameNumber = static_cast<uint32_t>(g_theGxDevicePtr->m_frameCount);
    view.startAgain = s_last.frame < 0 || s_last.frame != g_theGxDevicePtr->m_frameCount - 1 || s_last.map != MapFogs::Generation() || HasJumped(s_last, eye, view.frame.frame.groundToView);

    if (!view.startAgain) {
        view.frame.frame.previousGroundToView = FromNow(s_last, eye);
    }

    if (renderer->Prepare(view)) {
        s_openIn = g_theGxDevicePtr->m_frameCount;
        s_last.map = MapFogs::Generation();
        s_last.eye = eye;
        s_last.toView = view.frame.frame.groundToView;
    }

    // Until Fill has filled it.
    s_last.frame = -1;
}

void ScreenFogDraw::Fill() {
    if (s_openIn >= 0 && s_openIn == g_theGxDevicePtr->m_frameCount && Renderer()->Fill()) {
        s_last.frame = s_openIn;
    }
}

bool ScreenFogDraw::WillDraw() {
    return s_openIn >= 0 && s_openIn == g_theGxDevicePtr->m_frameCount && Renderer()->Grid().farEnd > 0.0f;
}

void ScreenFogDraw::Draw() {
    if (s_openIn >= 0 && s_openIn == g_theGxDevicePtr->m_frameCount) {
        s_openIn = -1;
        Renderer()->Draw();
    }
}
