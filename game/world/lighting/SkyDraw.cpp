#include "game/world/lighting/SkyDraw.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/SkyRenderer.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/ModelFilePrograms.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/map/CMap.h"

namespace {

using ModernPrograms::SkyPart;

CVar* s_modernSky;
CVar* s_sky;
CVar* s_domeOnly;
CVar* s_skyBoxes;
CVar* s_skyClouds;
CVar* s_planets;
CVar* s_stars;
CVar* s_sunGlow;
CVar* s_dither;

/// The sphere of the sky as the day and night code has it: the horizon is at a quarter of the way down, and the whole picture of the
/// clouds is seen once.
constexpr ModernPrograms::SkyShape SHAPE = { 24, 16, 0.70710678f };
/// How far from its middle the picture of the clouds is read at their last height, in repeats of it: all of it is seen, once.
constexpr float CLOUD_REACH = 0.5f;
/// The weight over which a sky box is alone.
constexpr float WHOLE_BOX = 0.99f;
/// How far the sun and the moons are from the eye, in yards, and from which height on they are whole.
constexpr float PLANET_DISTANCE = 12.0f;
constexpr float PLANET_FADE_HEIGHT = 0.4f / PLANET_DISTANCE;
/// How far under the horizon the glow of the sun is gone, a little before the sun is where it stays all night, 100 degrees from the top.
constexpr float LOWEST_SUN = 0.16f;
/// One step of a picture of 8 bits a colour.
constexpr float DITHER = 1.0f / 255.0f;

/** The sky of the view that is drawn now. */
struct ViewSky {
    SkyPicture picture;
    /// Those of SkyInputs::boxes.
    std::array<DayNight::DNOverrideSky*, ModernPrograms::MAX_SKY_BOXES> boxes = {};
    std::array<ModernPrograms::SkyCloudRing, ModernPrograms::SKY_MOST_CLOUD_ROWS> cloudRings = {};
    std::array<ModernPrograms::Vector3, DayNight::DOME_LIT_RINGS * SHAPE.domeSegments> ringColours = {};
};

ViewSky s_view;

CVar* Add(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

SkyRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->Sky() : nullptr;
}

/// For a player without the programs the settings of this sky mean nothing.
bool IsWanted() {
    return s_modernSky && s_modernSky->m_intValue && CMap::DrawsNewer() && Renderer() && Renderer()->HasPrograms();
}

ModernPrograms::SkySettings ReadSettings() {
    ModernPrograms::SkySettings settings;
    settings.sky = s_sky->m_intValue != 0;
    settings.domeOnly = s_domeOnly->m_intValue != 0;
    settings.skyBoxes = s_skyBoxes->m_intValue != 0;
    // The levels of SkyCloudLOD are those of the picture the day and night code makes, and its lowest is no "off".
    settings.skyCloudLOD = s_skyClouds->m_intValue ? settings.skyCloudLOD : 0;
    settings.planets = s_planets->m_intValue != 0;
    settings.stars = s_stars->m_intValue != 0;
    settings.sunGlow = s_sunGlow->m_intValue != 0;
    settings.dither = s_dither->m_intValue != 0;
    return settings;
}

ModernPrograms::Matrix Values(const C44Matrix& matrix) {
    ModernPrograms::Matrix values;
    std::copy_n(&matrix.a0, values.m.size(), values.m.begin());
    return values;
}

ModernPrograms::Vector3 Values(const CImVector& colour) {
    return { colour.r / 255.0f, colour.g / 255.0f, colour.b / 255.0f };
}

/// A column of the light rows, 0x00RRGGBB.
ModernPrograms::Vector3 Colour(uint32_t value) {
    return { static_cast<float>((value >> 16) & 0xFF) / 255.0f, static_cast<float>((value >> 8) & 0xFF) / 255.0f, static_cast<float>(value & 0xFF) / 255.0f };
}

void Mix(ModernPrograms::Vector3& colour, const ModernPrograms::Vector3& other, float part) {
    colour.x += (other.x - colour.x) * part;
    colour.y += (other.y - colour.y) * part;
    colour.z += (other.z - colour.z) * part;
}

/// The six colours of the frame, which the flash of a lightning goes over, but for the top of the sky.
ModernPrograms::SkyColours FindColours(const DayNight::DNInfo& info) {
    std::array<ModernPrograms::Vector3, DayNight::CurrentLight::NUM_SKY_COLORS> colours;

    for (uint32_t i = 0; i < colours.size(); i++) {
        colours[i] = Values(info.bands.skyColors[i]);

        if (i && info.flashBlend) {
            Mix(colours[i], Values(info.flashColor), info.flashBlend / 255.0f);
        }
    }

    return { colours[0], colours[1], colours[2], colours[3], colours[4], colours[5] };
}

/**
 * What the newer rows alone say: the colour of the band of fog and the glow of the sun, each a mean of what the lights over the place
 * give by the part each has in the light. A light that leaves one out has no part in it: its 0 is no colour, and the glow it does not have
 * makes that of the others weaker. A light of a liquid, or one a script puts in the place of the light, says nothing of either.
 *
 * @return the part of the lights with a glow of their own, 0 to 1
 */
float ReadCovers(const DayNight::LightState& state, ModernPrograms::SkyLight& light) {
    namespace Column = DayNight::LightColumn;
    light.bandColour = light.colours.fog;

    if (state.liquidLight || state.overrideLight) {
        return 0.0f;
    }

    float ofBand = 0.0f;
    float ofGlow = 0.0f;
    float withGlow = 0.0f;
    float start = 0.0f;
    ModernPrograms::Vector3 glow;

    for (uint32_t i = 0; i < state.coverCount; i++) {
        const DayNight::LightCover& cover = state.covers[i];

        if (!cover.hasData || !(cover.share > 0.0f)) {
            continue;
        }

        if (cover.given & Column::END_FOG) {
            ofBand += cover.share;
            Mix(light.bandColour, Colour(cover.data.endFog), cover.share / ofBand);
        }

        // As the fog reads them: a glow without a colour would be a black one, and one that starts at the middle of the sun has no width.
        const float angle = cover.data.sunFogAngle;
        const float strength = cover.share * cover.data.sunFogStrength;

        if ((cover.given & Column::SUN_FOG) && std::isfinite(angle) && angle < 1.0f && std::isfinite(strength) && strength > 0.0f) {
            withGlow += cover.share;
            ofGlow += strength;
            Mix(glow, Colour(cover.data.sunFog), strength / ofGlow);
            start += (angle - start) * strength / ofGlow;
        }
    }

    if (ofGlow > 0.0f) {
        light.glowStart = start;
        light.glowColour = glow;
        light.glowStrength = light.glowStrengthBelow = std::min(ofGlow, 1.0f);
    }

    return std::min(withGlow, 1.0f);
}

/**
 * Dawn and dusk light one side of the sky of the older rows. A light with a glow of its own says there what they do: for its part the rings
 * have the colours of its row all around.
 */
void LightRings(ViewSky& view, float withGlow) {
    const ModernPrograms::SkyColours& colours = view.picture.inputs.light.colours;
    const std::array<ModernPrograms::Vector3, DayNight::DOME_LIT_RINGS> plain = { colours.middle, colours.upperBand, colours.lowerBand, colours.smog };
    const std::span<const CImVector> lit = DayNight::DomeColours();

    if (lit.size() != view.ringColours.size()) {
        return;
    }

    for (size_t i = 0; i < lit.size(); i++) {
        view.ringColours[i] = Values(lit[i]);
        Mix(view.ringColours[i], plain[i / SHAPE.domeSegments], withGlow);
    }

    view.picture.ringColours = view.ringColours;
}

/**
 * The glow is around the sun that is seen, not where the light of the world comes from, which never rises as high. It goes as the sun
 * sinks under the horizon, and is gone where that one waits for the morning.
 */
void PlaceGlow(ModernPrograms::SkyLight& light) {
    const C3Vector way = DayNight::g_planets.m_sun.m_pos - DayNight::g_dnInfo.cameraPos;
    light.towardSun = { way.x / PLANET_DISTANCE, way.y / PLANET_DISTANCE, way.z / PLANET_DISTANCE };
    const float left = std::clamp(1.0f + light.towardSun.z / LOWEST_SUN, 0.0f, 1.0f);
    light.glowStrength *= left;
    light.glowStrengthBelow *= left;
}

/// The picture of a texture, null while it is loading.
CGxTex* FindTexture(HTEXTURE texture) {
    return texture ? TextureGetGxTex(texture, 0, nullptr) : nullptr;
}

void AddPlanet(const DayNight::DNPlanet& planet, const C3Vector& eye, SkyPicture& picture) {
    CGxTex* const texture = FindTexture(planet.m_texid);
    const C3Vector way = planet.m_pos - eye;

    if (!texture || picture.inputs.planetCount == ModernPrograms::MAX_SKY_PLANETS || (way.x == 0.0f && way.y == 0.0f && way.z == 0.0f)) {
        return;
    }

    picture.planets[picture.inputs.planetCount] = texture;
    ModernPrograms::SkyPlanet& to = picture.inputs.planets[picture.inputs.planetCount++];
    to = {};
    to.toward = { way.x / PLANET_DISTANCE, way.y / PLANET_DISTANCE, way.z / PLANET_DISTANCE };
    to.size = planet.m_scale / PLANET_DISTANCE;
    to.colour = Values(planet.m_color);
    to.alpha = planet.m_color.a / 255.0f;
    to.fadeHeight = PLANET_FADE_HEIGHT;
}

/// Two lights may name one box: it is then drawn once, by the sum of their weights.
void AddBox(DayNight::DNOverrideSky* sky, float weight, ViewSky& view) {
    ModernPrograms::SkyInputs& inputs = view.picture.inputs;

    if (weight <= 0.0f) {
        return;
    }

    const auto end = view.boxes.begin() + inputs.boxCount;
    const auto found = std::find(view.boxes.begin(), end, sky);

    if (found != end) {
        ModernPrograms::SkyBox& box = inputs.boxes[found - view.boxes.begin()];
        box.weight = std::min(box.weight + weight, 1.0f);
        return;
    }

    if (inputs.boxCount == ModernPrograms::MAX_SKY_BOXES) {
        return;
    }

    // A box that is alone has nothing drawn behind it: one that would not be drawn is none.
    const ModelFilePrograms::SkyScope scope(view.picture.view, std::min(weight, 1.0f));

    if (DayNight::CanDrawSky(sky)) {
        view.boxes[inputs.boxCount] = sky;
        inputs.boxes[inputs.boxCount++] = { sky->m_flags, std::min(weight, 1.0f), true, false };
    }
}

void FillInputs(ViewSky& view) {
    const DayNight::DNInfo& info = DayNight::g_dnInfo;
    const DayNight::LightState& state = DayNight::State();
    SkyPicture& picture = view.picture;
    ModernPrograms::SkyInputs& inputs = picture.inputs;
    ModernPrograms::SkyLight& light = inputs.light;
    light.colours = FindColours(info);
    LightRings(view, ReadCovers(state, light));
    PlaceGlow(light);
    light.dither = DITHER;


    const DayNight::SkyParts shown = DayNight::ShownInSky();
    light.stars = shown.stars ? DayNight::g_stars.Shown() : 0.0f;
    inputs.starModel = DayNight::g_stars.m_model != nullptr;

    if (shown.sun) {
        AddPlanet(DayNight::g_planets.m_sun, info.cameraPos, picture);
    }

    if (shown.moons) {
        AddPlanet(DayNight::g_planets.m_moon, info.cameraPos, picture);
        AddPlanet(DayNight::g_planets.m_moon2, info.cameraPos, picture);
    }

    // Its picture has the colours and the density of the clouds, and the sun on them.
    const DayNight::DNClouds& clouds = DayNight::g_clouds;
    picture.clouds = clouds.m_enabled ? FindTexture(clouds.m_textures[clouds.m_texIndex]) : nullptr;
    inputs.cloudPicture = picture.clouds != nullptr;
    light.cloudDensity = DayNight::s_lightFlags & DayNight::LIGHT_FLAG_GLOW ? DayNight::s_glowBlend : 1.0f;

    if (!info.skybox || info.skyboxWeight < 1.0f) {
        for (uint32_t i = 0; i < std::size(info.blendSkybox); i++) {
            AddBox(info.blendSkybox[i], info.blendSkyboxWeight[i], view);
        }
    }

    AddBox(info.skybox, info.skyboxWeight, view);
    inputs.order = ModernPrograms::SkyOrder::AfterWorld;
    inputs.wholeBox = WHOLE_BOX;
}

} // namespace

void SkyDraw::Register() {
    s_modernSky = Add("modernSky", "On the maps the programs of the newer client draw, draws the sky too with the programs of the player's files (0-1), 0 for the sky of the game", "1");
    s_sky = Add("sky", "With modernSky: a sky (0-1), 0 for the colour of the horizon alone", "1");
    s_domeOnly = Add("domeOnly", "With modernSky: the colours of the sky alone, without anything on them (0-1). The cheapest sky", "0");
    s_skyBoxes = Add("skyBoxes", "With modernSky: the skies that are models (0-1)", "1");
    s_skyClouds = Add("skyClouds", "With modernSky: the clouds (0-1). How fine they are is SkyCloudLOD", "1");
    s_planets = Add("planets", "With modernSky: the sun and the moons (0-1)", "1");
    s_stars = Add("stars", "With modernSky: the stars (0-1)", "1");
    s_sunGlow = Add("sunGlow", "With modernSky: the colour of the sun in the sky around it (0-1)", "1");
    s_dither = Add("dither", "With modernSky: a fine noise that hides the steps between the colours (0-1)", "1");
}

std::optional<CImVector> SkyDraw::PlainColour() {
    if (!IsWanted() || s_sky->m_intValue || !DayNight::g_dnInfo.showSky) {
        return std::nullopt;
    }

    CImVector colour = DayNight::g_dnInfo.bands.skyColors[DayNight::CurrentLight::NUM_SKY_COLORS - 1];

    if (DayNight::g_dnInfo.flashBlend) {
        colour.InterpColor(DayNight::g_dnInfo.flashBlend, &DayNight::g_dnInfo.flashColor);
    }

    colour.a = 0;
    return colour;
}

bool SkyDraw::HasPlanets() {
    return !IsWanted() || (s_planets->m_intValue && s_sky->m_intValue && !s_domeOnly->m_intValue);
}

bool SkyDraw::Open() {
    if (!IsWanted()) {
        return false;
    }

    s_view = {};
    SkyPicture& picture = s_view.picture;
    picture.settings = ReadSettings();
    const CGxMatrixStack& toView = g_theGxDevicePtr->m_xforms[GxXform_View];
    picture.view.groundToView = Values(toView.m_mtx[toView.m_level]);
    picture.view.viewToClip = Values(g_theGxDevicePtr->m_projNative);
    FillInputs(s_view);
    ModernPrograms::PlanSky(picture.settings, picture.inputs, picture.plan);
    picture.view.depth = picture.plan.depth;
    picture.meshes.shape = SHAPE;
    std::ranges::copy(DayNight::DomeHeights(), picture.meshes.domeHeights.begin());
    picture.meshes.cloudHeights = DayNight::CloudHeights();
    const std::span<const float> alphas = DayNight::CloudAlphas();
    const uint32_t rows = static_cast<uint32_t>(std::min(alphas.size(), s_view.cloudRings.size()));

    for (uint32_t row = 0; row < rows; row++) {
        s_view.cloudRings[row] = { alphas[row], CLOUD_REACH * static_cast<float>(row) / static_cast<float>(rows - 1) };
    }

    picture.cloudRings = std::span<const ModernPrograms::SkyCloudRing>(s_view.cloudRings).first(rows);
    return Renderer()->Prepare(picture);
}

void SkyDraw::Draw() {
    const SkyPicture& picture = s_view.picture;

    for (uint32_t i = 0; i < picture.plan.stepCount; i++) {
        const ModernPrograms::SkyStep& step = picture.plan.steps[i];

        switch (step.part) {
            case SkyPart::Stars: {
                const ModelFilePrograms::SkyScope sky(picture.view, step.alpha);
                DayNight::g_stars.Render();
                break;
            }

            case SkyPart::Box: {
                const ModelFilePrograms::SkyScope sky(picture.view, step.alpha);
                DayNight::DrawSky(s_view.boxes[step.index], step.alpha);
                break;
            }

            // No row has its model loaded.
            case SkyPart::CelestialBox:
                break;

            default:
                Renderer()->Draw(i);
                break;
        }
    }
}
