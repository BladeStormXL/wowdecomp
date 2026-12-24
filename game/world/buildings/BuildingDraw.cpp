#include "game/world/buildings/BuildingDraw.h"

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <span>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include "engine/console/IConsole.h"
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/models/M2Light.h"
#include "engine/storm/storm.h"
#include "game/world/World.h"
#include "game/world/buildings/BuildingAmbient.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"

namespace {

/** The lights a surface may be in. */
enum LIGHTING : uint32_t {
    OUTSIDE,
    OUTSIDE_UNLIT,
    INSIDE,
    INSIDE_WINDOW,
    /// Each vertex says how much of it is outside. The rest has the light of INSIDE.
    BETWEEN,
    BETWEEN_UNLIT,
    BETWEEN_WINDOW,
    LIGHTINGS,
};

struct SeenThrough {
    /// Of its group, from the camera, and the place of the group among those of the frame.
    float distance;
    uint32_t group;
    WorldDraw draw;
    GxVk::InstanceGpu instance;
};

/** What is drawn while the program of a surface is not ready: it reads the same record, and no more than its first texture. */
constexpr uint32_t PLAIN = GXVK_FORMULA_BUILDING_ONE_LAYER;

/** What the visible buildings of a frame have in common. */
struct BuildingsInView {
    uint32_t number = 0;
    /// Between Begin and End, and once one of the groups is for us.
    bool open = false;
    bool prepared = false;
    /// Something was left out.
    bool refused = false;
    uint32_t view = 0;
    ShadowNumbers shadows;
    /// By placed building.
    std::unordered_map<const CMapObjDef*, uint32_t> objects;
    /// The instance of a draw has the same place in its list.
    std::vector<WorldDraw> draws;
    std::vector<GxVk::InstanceGpu> instances;
    std::vector<SeenThrough> seenThrough;
    /// The instance of the first of seenThrough, once they wait for DrawSeenThrough. 0: they are not to be drawn.
    uint32_t firstSeenThrough = 0;
};

struct Placed {
    const CMapObjDef* def = nullptr;
    const CMapObjDefGroup* group = nullptr;
    const CM2Lighting* lighting = nullptr;
    bool highlighted = false;
    uint32_t place = 0;
    /// The settings that were added for the group, with fog and without. 0: not yet.
    uint32_t lights[LIGHTINGS][2] = {};
};

BuildingsInView s_frame;
Placed s_placed;
bool s_enabled = true;

void Set(GxVk::float3& target, const C3Vector& value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

void Set(GxVk::float3& target, const CImVector& color) {
    const C4Vector value(color);
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

/** What the groups of a frame share, added when the first of them comes: most places have no newer building. */
bool PrepareFrame(WorldRenderer& renderer) {
    if (!s_frame.prepared) {
        s_frame.prepared = true;
        C44Matrix view;
        GxXformView(view);
        const C44Matrix clip = view * g_theGxDevicePtr->m_projNative;
        GxVk::ViewGpu record = {};
        std::copy_n(&clip.a0, std::size(record.viewProjection), record.viewProjection);
        SetRows(record.toView, view);
        s_frame.view = renderer.AddView(record);
        // Where they have no room the walls are drawn without shadows, for one frame.
        s_frame.shadows = AddShadowRecords(renderer, view);
    }

    return s_frame.view != 0;
}

WorldPipeline PipelineOf(uint32_t formula, EGxBlend blend) {
    WorldPipeline pipeline;
    pipeline.formula = formula;
    pipeline.vertices = GxVBF_PNC2T2;
    pipeline.blend = blend;
    pipeline.depthWrite = blend <= GxBlend_AlphaKey;
    return pipeline;
}

EGxBlend BlendOf(const BuildingMaterial& material) {
    return material.blendMode < GxBlends_Last ? static_cast<EGxBlend>(material.blendMode) : GxBlend_Opaque;
}

/** Calls a function with the pipeline of a formula with shadows and without: the setting can change in game. */
template<typename Function>
void WithShadowAndWithout(uint32_t formula, EGxBlend blend, Function&& function) {
    WorldPipeline pipeline = PipelineOf(formula, blend);

    for (const bool shadow : { true, false }) {
        pipeline.shadow = shadow;
        function(pipeline);
    }
}

/** The placed building, relative to the camera. */
uint32_t FindObject(WorldRenderer& renderer, const CMapObjDef& def) {
    uint32_t& number = s_frame.objects[&def];

    if (!number) {
        const C3Vector& camera = CWorldScene::s_activeWorldView;
        C44Matrix toWorld = def.mat;
        toWorld.d0 -= camera.x;
        toWorld.d1 -= camera.y;
        toWorld.d2 -= camera.z;

        GxVk::ObjectGpu record = {};
        SetRows(record.toWorld, toWorld);
        record.scale = C3Vector(toWorld.a0, toWorld.a1, toWorld.a2).Mag();
        record.color = UINT32_MAX;
        number = renderer.AddObjects({ &record, 1 });
    }

    return number;
}

void SetFog(GxVk::LightGpu& light, bool fogged, bool inside) {
    light.fogOffset = 1.0f;
    light.fogDensity = 1.0f;

    if (!fogged || !g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog)) {
        return;
    }

    const DayNight::DNInfo& info = *DayNight::GetInfo();
    const DNFogInfo& fog = inside ? info.fogInterior : info.fog;
    const double scale = 1.0 / (fog.end - fog.start);
    light.fogScale = static_cast<float>(-(CShaderEffect::s_fogMul * scale));
    light.fogOffset = static_cast<float>(fog.end * scale);
    light.fogDensity = fog.density;
    Set(light.fogColor, fog.color);
}

/** The torches and the spells that reach the group, the ones the game gives its own programs. */
uint32_t FindLocalLights(std::span<GxVk::LocalLightGpu> locals) {
    const CM2Lighting& lighting = *s_placed.lighting;
    uint32_t count = 0;

    for (uint32_t i = 0; i < lighting.m_lightCount && count < locals.size(); i++) {
        const CM2Light& light = *lighting.m_lights[i];

        if (light.m_type == M2LIGHT_POINT) {
            GxVk::LocalLightGpu& local = locals[count++];
            Set(local.position, light.m_pos - CWorldScene::s_activeWorldView);
            Set(local.color, light.m_dirColor);
            Set(local.attenuation, C3Vector(light.m_constantAttenuation, light.m_linearAttenuation, light.m_quadraticAttenuation));
        }
    }

    return count;
}

/** @return 0 when there is no room for it, or for one it needs */
uint32_t FindLight(WorldRenderer& renderer, const CMapObjGroup& group, LIGHTING lighting, bool fogged) {
    uint32_t& number = s_placed.lights[lighting][fogged];

    if (number) {
        return number;
    }

    const DNLightInfo& day = DayNight::GetInfo()->light1;
    const bool inside = lighting == INSIDE || lighting == INSIDE_WINDOW;
    GxVk::LightGpu record = {};
    record.rule = GXVK_LIGHT_ADDED;
    record.shadow = inside ? s_frame.shadows.inside : s_frame.shadows.outside;
    Set(record.sunDirection, CMap::s_mapLight->light.m_dir);

    switch (lighting) {
        case OUTSIDE:
        case BETWEEN:
            Set(record.sunColor, day.diffuse);
            Set(record.ambient, day.ambient);
            break;

        case INSIDE_WINDOW:
        case BETWEEN_WINDOW:
            Set(record.sunColor, day.mid0);
            Set(record.ambient, day.mid1);
            break;

        case INSIDE:
            Set(record.ambient, BuildingAmbient(*group.parent->root, *group.data, static_cast<uint32_t>(s_placed.def->doodadSet)));
            break;

        case OUTSIDE_UNLIT:
            record.rule = GXVK_LIGHT_NONE;
            break;

        default:
            // Unlit, but for what comes from inside.
            break;
    }

    if (lighting >= BETWEEN) {
        record.rule = GXVK_LIGHT_BETWEEN;
        record.inside = FindLight(renderer, group, INSIDE, true);

        if (!record.inside) {
            return 0;
        }
    }

    SetFog(record, fogged, inside && s_placed.group->flags & MAPOBJ_FLAG_INT_FOG);
    std::array<GxVk::LocalLightGpu, std::extent_v<decltype(CM2Lighting::m_lights)>> locals = {};
    number = renderer.AddLight(record, std::span(locals).first(FindLocalLights(locals)));
    return number;
}

LIGHTING LightingOf(const CMapObjGroup& group, bool between, const BuildingMaterial& material) {
    const bool unlit = material.flags & BuildingMaterial::F_UNLIT;
    const bool window = material.flags & BuildingMaterial::F_WINDOW;

    if (between) {
        return unlit ? BETWEEN_UNLIT : window ? BETWEEN_WINDOW : BETWEEN;
    }

    if (group.flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK) {
        return unlit ? OUTSIDE_UNLIT : OUTSIDE;
    }

    return window ? INSIDE_WINDOW : INSIDE;
}

/**
 * The light a material gives by itself: windows at night, and the whole building when the player points at it. An unlit surface has
 * neither, as in the game.
 *
 * @param[out] parameters  for InstanceGpu::parameters
 * @return                 false when there is no room
 */
bool FindGlow(WorldRenderer& renderer, BuildingDrawData::Material& drawn, const BuildingMaterial& material, LIGHTING lighting, uint32_t& parameters) {
    parameters = 0;

    if (lighting == OUTSIDE_UNLIT) {
        return true;
    }

    const CImVector own = material.flags & BuildingMaterial::F_SIDN ? material.frameSidnColor : CImVector();
    const CImVector highlight = s_placed.highlighted ? DayNight::GetInfo()->light1.ambient : CImVector();
    // As the game: in whole steps, and half of it.
    const auto add = [](uint32_t a, uint32_t b) { return static_cast<uint8_t>(std::min(a + b, 255u) >> 1); };
    const CImVector sum(add(own.b, highlight.b), add(own.g, highlight.g), add(own.r, highlight.r), 0);

    if (!sum.r && !sum.g && !sum.b) {
        return true;
    }

    uint32_t& number = drawn.glow[s_placed.highlighted];

    if (!number) {
        const C4Vector row(sum);
        number = renderer.AddParameters({ &row, 1 });
    }

    parameters = number;
    return number != 0;
}

/** @return false while one of them is on its way */
bool FindTextures(WorldRenderer& renderer, const BuildingMaterial& material, std::array<uint32_t, BuildingMaterial::MAX_TEXTURES>& words) {
    const bool lacksFirst = material.fileShader == static_cast<uint32_t>(BuildingMaterial::FileShader::NineTextures) && !material.textureFiles[0].id;

    for (uint32_t i = lacksFirst; i < words.size(); i++) {
        if (material.textures[i]) {
            CGxTex* const texture = TextureGetGxTex(material.textures[i], 0, nullptr);

            if (!texture) {
                return false;
            }

            // The game's own programs change how a texture repeats at any draw; here the material says it.
            words[i] = WrapTextureWord(renderer.TextureWord(texture), true, true);
        }
    }

    return true;
}

/**
 * Writes the record of a material the first time all its textures are there, and again when one of them has another number.
 *
 * @return null while a texture is on its way, or without room
 */
BuildingDrawData::Material* FindMaterial(WorldRenderer& renderer, CMapObj& building, uint32_t index) {
    const std::span<const BuildingMaterial> materials = building.root->materials;

    if (!building.drawData) {
        building.drawData = std::make_unique<BuildingDrawData>();
        building.drawData->materials.resize(materials.size());
    }

    BuildingDrawData::Material& drawn = building.drawData->materials[index];

    if (drawn.frame == s_frame.number) {
        return drawn.ready ? &drawn : nullptr;
    }

    const uint32_t replacements = TextureReplacements();
    drawn.frame = s_frame.number;
    drawn.glow = {};

    if (drawn.ready && drawn.replacements == replacements) {
        return &drawn;
    }

    const BuildingMaterial& material = materials[index];
    std::array<uint32_t, BuildingMaterial::MAX_TEXTURES> words = {};
    drawn.ready = false;

    if (!FindTextures(renderer, material, words)) {
        return nullptr;
    }

    if (!drawn.number.value || drawn.words != words) {
        const EGxBlend blend = BlendOf(material);
        GxVk::MaterialGpu record = {};
        // What nothing is seen through leaves an alpha of 1 on the target.
        record.flags = blend == GxBlend_Opaque ? GXVK_MATERIAL_SOLID : 0;
        // To the last bit what the game gives its own programs, for the alphas that are the limit itself.
        record.alphaTest = static_cast<float>(CGxDevice::s_alphaRef[blend]) * (1.0f / 255.0f);
        const uint32_t formula = SetBuildingMaterial(record, { material.fileShader, words, !(material.flags & BuildingMaterial::F_CLAMP_S), !(material.flags & BuildingMaterial::F_CLAMP_T), material.diffColor });
        drawn.pipeline = PipelineOf(formula, blend);
        drawn.pipeline.culling = material.flags & BuildingMaterial::F_UNCULLED ? 0 : 1;
        drawn.words = words;
        renderer.ReplaceMaterial(drawn.number, record);
    }

    drawn.replacements = replacements;
    drawn.ready = drawn.number.value != 0;
    s_frame.refused |= !drawn.ready;
    return drawn.ready ? &drawn : nullptr;
}

} // namespace

BuildingDrawData::~BuildingDrawData() {
    WorldRenderer* const renderer = g_theGxDevicePtr ? g_theGxDevicePtr->World() : nullptr;

    if (renderer) {
        for (const Material& material : this->materials) {
            renderer->DestroyMaterial(material.number);
        }
    }
}

void BuildingDraw::Prepare(const BuildingRoot& root) {
    WorldRenderer* const renderer = g_theGxDevicePtr->World();

    if (!root.filesByNumber || !renderer) {
        return;
    }

    for (const BuildingMaterial& material : root.materials) {
        WithShadowAndWithout(PLAIN, BlendOf(material), [renderer](const WorldPipeline& pipeline) { renderer->PreparePipeline(pipeline, true); });
    }

    for (const BuildingMaterial& material : root.materials) {
        // Any number for those the file names. One the archives do not have makes the surface a plain one.
        std::array<uint32_t, BuildingMaterial::MAX_TEXTURES> words = {};
        std::ranges::transform(material.textureFiles, words.begin(), [](const FileRef& file) { return file.id ? 1u : 0u; });
        GxVk::MaterialGpu record = {};
        const uint32_t formula = SetBuildingMaterial(record, { material.fileShader, words });
        WithShadowAndWithout(formula, BlendOf(material), [renderer](const WorldPipeline& pipeline) { renderer->PreparePipeline(pipeline); });
    }

    renderer->StartPipelines();
}

void BuildingDraw::FinishPlain() {
    if (WorldRenderer* const renderer = g_theGxDevicePtr->World()) {
        renderer->FinishStandIns();
    }
}

void BuildingDraw::Begin() {
    s_frame.number++;
    s_frame.open = true;
    s_frame.prepared = false;
    s_frame.view = 0;
    s_frame.shadows = {};
    // Those of a view whose models were not drawn. Their numbers may be of a frame that is over.
    s_frame.seenThrough.clear();
    s_frame.firstSeenThrough = 0;
}

void BuildingDraw::SetGroup(const CMapObjDef& def, const CMapObjDefGroup& group, const CM2Lighting& lighting, bool highlighted) {
    s_placed = { &def, &group, &lighting, highlighted, s_placed.place + 1 };
}

bool BuildingDraw::AddGroup(CMapObjGroup& group, uint32_t index) {
    CMapObj& building = *group.parent;
    WorldRenderer* const renderer = g_theGxDevicePtr->World();

    if (!building.root->filesByNumber || !s_enabled || !s_frame.open || !s_placed.def || !renderer) {
        return false;
    }

    group.timer = 0.0f;
    WorldDraw draw;
    draw.standIn = PLAIN;
    GxVk::InstanceGpu instance = {};
    bool lacksRoom = false;
    uint32_t leftOut = 0;

    for (uint32_t i = 0; i < group.data->batches.size(); i++) {
        BuildingBatch& batch = group.data->batches[i];

        if (!index) {
            batch.flags &= ~BuildingBatch::F_RENDERED;
        }

        CAaBox box = batch.box;

        if ((batch.flags & BuildingBatch::F_RENDERED) || !batch.count || CWorldScene::FrustumCull(&box)) {
            continue;
        }

        batch.flags |= BuildingBatch::F_RENDERED;
        BuildingDrawData::Material* const drawn = lacksRoom ? nullptr : FindMaterial(*renderer, building, batch.material);

        if (!drawn) {
            leftOut++;
            continue;
        }

        if (!draw.vertices) {
            if (!PrepareFrame(*renderer) || !group.PrepareBuffers(draw.vertices, draw.indices)) {
                // The others of the group are only counted.
                lacksRoom = true;
                leftOut++;
                continue;
            }

            draw.view = s_frame.view;
            instance.object = FindObject(*renderer, *s_placed.def);
        }

        const BuildingMaterial& material = building.root->materials[batch.material];
        const LIGHTING lighting = LightingOf(group, i < group.transBatchCount, material);
        // As the game, which reads the flag nowhere else.
        const bool fogged = lighting < BETWEEN || !(material.flags & BuildingMaterial::F_UNFOGGED);
        instance.light = FindLight(*renderer, group, lighting, fogged);
        instance.material = drawn->number.value;

        // In a record 0 is the number of something else than what is meant.
        if (!instance.object || !instance.light || !FindGlow(*renderer, *drawn, material, lighting, instance.parameters)) {
            s_frame.refused = true;
            leftOut++;
            continue;
        }

        // Without them the plain formula is drawn.
        if (ReadsTwoStreams(drawn->pipeline.formula) && !draw.layers && !group.PrepareLayers(draw.layers)) {
            draw.layers = nullptr;
            s_frame.refused = true;
        }

        draw.pipeline = drawn->pipeline;
        draw.pipeline.shadow = s_frame.shadows.outside || s_frame.shadows.inside;
        draw.firstIndex = batch.indexStart;
        draw.indexCount = batch.count;

        if (draw.pipeline.depthWrite) {
            s_frame.draws.push_back(draw);
            s_frame.instances.push_back(instance);
        } else {
            s_frame.seenThrough.push_back({ s_placed.group->distanceToCamera, s_placed.place, draw, instance });
        }
    }

    s_frame.refused |= lacksRoom;
    renderer->CountLeftOut(leftOut);
    return true;
}

void BuildingDraw::End() {
    WorldRenderer* const renderer = g_theGxDevicePtr->World();
    std::ranges::stable_sort(s_frame.seenThrough, std::ranges::greater(), [](const SeenThrough& seen) { return std::pair(seen.distance, seen.group); });

    for (const SeenThrough& seen : s_frame.seenThrough) {
        s_frame.instances.push_back(seen.instance);
    }

    if (renderer && !s_frame.instances.empty()) {
        const uint32_t first = renderer->AddInstances(s_frame.instances);
        const uint32_t solid = static_cast<uint32_t>(s_frame.draws.size());
        s_frame.refused |= !first;
        s_frame.firstSeenThrough = first ? first + solid : 0;
        renderer->CountLeftOut(first ? 0 : static_cast<uint32_t>(s_frame.instances.size()));

        for (uint32_t i = 0; first && i < solid; i++) {
            renderer->DrawWorld(s_frame.draws[i], first + i, 1);
        }
    }

    static bool s_said = false;

    if (s_frame.refused && !s_said) {
        s_said = true;
        ConsoleWriteA("No memory to draw all of the newer buildings", WARNING_COLOR);
    }

    s_frame.open = false;
    s_frame.refused = false;
    s_frame.objects.clear();
    s_frame.draws.clear();
    s_frame.instances.clear();
    s_placed = {};
}

void BuildingDraw::DrawSeenThrough() {
    WorldRenderer* const renderer = g_theGxDevicePtr->World();

    if (renderer && s_frame.firstSeenThrough) {
        for (uint32_t i = 0; i < s_frame.seenThrough.size(); i++) {
            renderer->DrawWorld(s_frame.seenThrough[i].draw, s_frame.firstSeenThrough + i, 1);
        }
    }

    s_frame.seenThrough.clear();
    s_frame.firstSeenThrough = 0;
}

void BuildingDraw::SetEnabled(bool enabled) {
    s_enabled = enabled;
}
