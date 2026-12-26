#include "game/world/visibility/ScreenPassDraw.h"

#include <algorithm>
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/ScreenPassRenderer.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/models/M2Scene.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/buildings/BuildingScene.h"
#include "game/world/map/CMap.h"

namespace {

CVar* s_ssao;
CVar* s_ssaoBlur;
CVar* s_shadowMode;
CVar* s_prepassModels;
CVar* s_depthFade;
CVar* s_shadowBlendCascades;
CVar* s_localLights;
CVar* s_lightBufferPacked;
CVar* s_depthEqual;
bool s_isOpen;
ModernPrograms::PassSettings s_settings;

/// The look of the occlusion: how far around a pixel it looks, in yards, how much it darkens, the power of that and the most of it.
/// What is not here stays as the programs have it by default: the fade between 50 and 300 yards, and the numbers of the edges.
constexpr float OCCLUSION_RADIUS = 1.85f;
constexpr float OCCLUSION_MULTIPLIER = 1.1f;
constexpr float OCCLUSION_POWER = 1.34f;
constexpr float OCCLUSION_CLAMP = 0.98f;
/// Multiplies the multiplier. Chosen here.
constexpr float OCCLUSION_STRENGTH = 2.0f;

CVar* Add(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

uint32_t Number(const CVar* setting, int32_t most) {
    return static_cast<uint32_t>(std::clamp(setting->m_intValue, 0, most));
}

ModernPrograms::PassSettings ReadSettings() {
    ModernPrograms::PassSettings settings;
    settings.ssao = Number(s_ssao, 4);
    settings.ssaoBlur = Number(s_ssaoBlur, 2);
    // Without maps of the sun there is nothing for the mask to read.
    const bool fitted = CShadowCache::IsFitted();
    const uint32_t maps = fitted ? CShadowCache::s_mapCount : ModernPrograms::MAX_SHADOW_MAPS;
    settings.shadowMaps = ScreenPassDraw::ShowsSunShadows() && CWorldParam::cvar_extShadowQuality->m_intValue > 0 ? maps : 0;
    settings.shadowBlendCascades = s_shadowBlendCascades->m_intValue != 0;
    // Only the maps fitted to the view leave a margin around what they hold for the wider read.
    settings.shadowSoft = fitted && CShadowCache::s_fit.soft;
    // One light is the sun. What reads the mask reads the picture of the lamps with it, and no longer finds the lamps itself: with
    // another pass drawn the lamps are in their picture whatever the setting says.
    settings.localLights = (s_localLights->m_intValue != 0 || settings.ssao || settings.shadowMaps) && CWorldParam::cvar_maxLights->m_intValue > 1;
    settings.lightFormat = s_lightBufferPacked->m_intValue ? ModernPrograms::LightImageFormat::Packed : ModernPrograms::LightImageFormat::Float16;
    settings.motion = false;
    // The see-through models that fade against the depth take the one the passes need: they do not ask for a prepass by themselves.
    settings.depthReadLater = false;
    return settings;
}

/// Whether any pass is drawn with some settings.
bool HasPass(const ModernPrograms::PassSettings& settings) {
    return settings.ssao || settings.shadowMaps || settings.localLights;
}

ScreenPassRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->ScreenPasses() : nullptr;
}

} // namespace

void ScreenPassDraw::Register() {
    s_ssao = Add("ssao", "The occlusion of the corners on the maps that the programs of the newer client draw (0-4), 0 for none", "4");
    s_ssaoBlur = Add("ssaoBlur", "How many times the occlusion of the corners is smoothed (0-2)", "2");
    s_shadowMode = Add("shadowMode", "The shadow of the sun on the ground and the walls of the maps that the programs of the newer client draw (0-1), 0 for none", "1");
    s_shadowBlendCascades = Add("shadowBlendCascades", "Mixes two shadow maps of the sun where they meet (0-1)", "1");
    s_localLights = Add("localLights", "On the maps that the programs of the newer client draw the lamps light the ground and the walls through a picture of the screen (0-1). At 0 each surface finds its lamps itself, unless ssao or shadowMode is on: what reads their pictures reads the one of the lamps too", "1");
    s_lightBufferPacked = Add("lightBufferPacked", "The picture of the lamps takes half the memory, for the same picture within 1 of 255 (0-1)", "0");
    s_prepassModels = Add("prepassModels", "On the maps that the programs of the newer client draw the models give the passes over the screen their depth, so that the occlusion of the corners sees furniture, fences and trees (0-1)", "1");
    s_depthFade = Add("DepthBasedOpacity", "On the maps that the programs of the newer client draw mist and other see-through models fade out where they come near the ground and the walls (0-1). It needs ssao, shadowMode or localLights: with all three at 0 there is no depth to fade against", "1");
    s_depthEqual = Add("prepassDepthEqual", "After the prepass of the passes over the screen the colours are drawn where the depth is equal, without writing it (0-1)", "1");
}

bool ScreenPassDraw::AsksForModels() {
    return Renderer() && s_ssao && CMap::DrawsNewer() && HasModels() && HasPass(ReadSettings());
}

bool ScreenPassDraw::ExpectsDepth() {
    return AsksForModels() && Renderer()->ExpectsDepth();
}

bool ScreenPassDraw::Open() {
    s_isOpen = false;
    ScreenPassRenderer* const renderer = Renderer();

    if (!renderer || !s_ssao || !CMap::DrawsNewer()) {
        return false;
    }

    renderer->BeginView(s_depthFade->m_intValue != 0);

    // The pictures are of the whole target, and what reads them takes a pixel of the target for a pixel of the view.
    constexpr float EDGE = 1.0f / 65536.0f;
    float minX, maxX, minY, maxY, minZ, maxZ;
    GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);

    if (minX > EDGE || minY > EDGE || maxX < 1.0f - EDGE || maxY < 1.0f - EDGE) {
        return false;
    }

    s_settings = ReadSettings();

    // All off: nothing is asked, and nothing is kept.
    if (!HasPass(s_settings)) {
        return false;
    }

    s_isOpen = renderer->Prepare(s_settings);
    return s_isOpen;
}

bool ScreenPassDraw::IsOpen() {
    ScreenPassRenderer* const renderer = Renderer();
    return s_isOpen && renderer && renderer->IsReady();
}

bool ScreenPassDraw::ShowsSunShadows() {
    return !s_shadowMode || s_shadowMode->m_intValue > 0;
}

bool ScreenPassDraw::HasOcclusion() {
    return s_settings.ssao != 0;
}

bool ScreenPassDraw::HasModels() {
    return !s_prepassModels || s_prepassModels->m_intValue != 0;
}

bool ScreenPassDraw::TestsDepthEqual() {
    ScreenPassRenderer* const renderer = Renderer();

    if (!IsOpen() || !renderer->SharesDepth()) {
        return false;
    }

    return s_depthEqual->m_intValue != 0;
}

bool ScreenPassDraw::Begin() {
    ScreenPassRenderer* const renderer = Renderer();
    return IsOpen() && renderer->Begin();
}

void ScreenPassDraw::End(BuildingScene& scene) {
    // The models are drawn after the world: their depths and normals come here, ahead of their colours.
    if (CM2Scene* const models = World::s_m2Scene) {
        models->DrawDepths();
    }

    ScreenPassFrame frame;
    frame.frame = scene.Frame();
    frame.sun = scene.Sun();
    frame.lamps = s_settings.localLights ? scene.Lamps() : std::span<const ModernPrograms::Lamp>();
    frame.occlusion.radius = OCCLUSION_RADIUS;
    frame.occlusion.multiplier = OCCLUSION_MULTIPLIER;
    frame.occlusion.power = OCCLUSION_POWER;
    frame.occlusion.clamp = OCCLUSION_CLAMP;
    frame.occlusion.strength = OCCLUSION_STRENGTH;
    Renderer()->End(frame);
}

void ScreenPassDraw::Close() {
    s_isOpen = false;
}
