#include "engine/models/ModelGroups.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/base/Profile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2LightRecords.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/ModelSurfaces.h"
#include "engine/models/Refusals.h"

namespace {

/// Blocks of the loops: some microseconds each.
constexpr uint32_t LIGHT_BLOCK = 32;
constexpr uint32_t MOST_LOCALS = std::tuple_size_v<decltype(M2LightRecord::locals)>;
constexpr uint32_t INSTANCE_BLOCK = 32;
constexpr uint32_t MOST_ROWS = GXVK_MODEL_ROWS + 4;
/// What a pixel needs of the alpha of a model under an alpha key, as CM2SceneRender::SetupMaterial.
constexpr float ALPHA_KEY = 0.87843138f;

/// A light setting. A model shares it with those attached to it.
struct Light {
    const CM2Lighting* lighting;
    uint32_t number;
};

constexpr uint32_t NO_OBJECT = UINT32_MAX;

struct Drawn {
    CM2Model* model;
    uint32_t light;
    /// In s_objects, for the sections whose vertices name their bones; NO_OBJECT until one asks for it.
    uint32_t object;
    /// It is left to the programs of the game.
    bool refused;
};

struct Instance {
    const M2Element* element;
    /// In s_drawn.
    uint32_t model;
    /// In s_objects.
    uint32_t object;
};

struct Group {
    /// The place of its first element in the order, and how many it goes over: the hidden ones too.
    uint32_t place;
    uint32_t places;
    /// In s_instances.
    uint32_t first;
    uint32_t count;
    WorldPipeline pipeline;
};

std::vector<Light> s_lights;
std::vector<Drawn> s_drawn;
std::vector<GxVk::ObjectGpu> s_objects;
std::vector<Instance> s_instances;
/// One for each of s_instances.
std::vector<GxVk::InstanceGpu> s_records;
std::vector<Group> s_groups;
/// The pipelines of the pass that are ready, and the others.
std::vector<WorldPipeline> s_ready;
std::vector<WorldPipeline> s_late;
ModelGroups::Counts s_counts;
uint32_t s_pass;
uint32_t s_view;
uint32_t s_firstInstance;
/// TextureReplacements and CM2Model::MaterialReleases when the pass was prepared.
uint32_t s_replacements;
uint32_t s_releases;
/// The first group that Draw has not gone past.
uint32_t s_cursor;
/// RefusedEvery of the pass, for the models and for the draws of groups.
uint32_t s_refusedModels;
uint32_t s_refusedGroups;

bool IsJoined(const M2Element& element) {
    return element.m_flags & M2Element::FLAGS::OPTIMIZED;
}

/// The model has records for this frame, made again when a texture was replaced meanwhile.
bool HasMaterials(WorldRenderer& renderer, CM2Model& model) {
    if (model.m_materialsFrame != g_theGxDevicePtr->m_frameCount || model.m_materialReplacements != TextureReplacements()) {
        model.UpdateMaterials(renderer);
    }

    return model.m_materialsFrame == g_theGxDevicePtr->m_frameCount;
}

/// Finds a model of the pass, or adds it with its light setting.
Drawn& FindDrawn(WorldRenderer& renderer, CM2Model& model) {
    if (model.m_groupPass != s_pass) {
        CM2Lighting& lighting = *model.m_currentLighting;

        if (lighting.m_groupPass != s_pass) {
            lighting.m_groupPass = s_pass;
            lighting.m_groupNumber = static_cast<uint32_t>(s_lights.size());
            s_lights.push_back({ &lighting, 0 });
        }

        model.m_groupPass = s_pass;
        model.m_groupNumber = static_cast<uint32_t>(s_drawn.size());
        s_drawn.push_back({ &model, lighting.m_groupNumber, NO_OBJECT, !HasMaterials(renderer, model) || IsNthRefused(s_refusedModels, model.m_groupNumber) });
    }

    return s_drawn[model.m_groupNumber];
}

/**
 * Finds the object of an element. The vertices of a section that needs no bone are at the first one of its object, so it has one of its
 * own there; the other sections of a model have one together.
 *
 * @return NO_OBJECT without room for the bones
 */
uint32_t FindObject(Drawn& drawn, const M2Element& element) {
    const bool named = element.m_skinSection->boneInfluences;

    if (named && drawn.object != NO_OBJECT) {
        return drawn.object;
    }

    GxVk::ObjectGpu object = {};

    if (!drawn.model->PlaceBones(*element.m_skinSection, object.firstBone)) {
        return NO_OBJECT;
    }

    const uint32_t number = static_cast<uint32_t>(s_objects.size());
    s_objects.push_back(object);

    if (named) {
        drawn.object = number;
    }

    return number;
}

/// Whether the models of two elements that are neighbours are drawn with the same triangles and the same pipeline.
bool AreAlike(const M2Element& a, const M2Element& b) {
    return a.m_model->m_shared == b.m_model->m_shared && a.index == b.index && !IsJoined(a) && !IsJoined(b);
}

/// Finds the groups among the elements whose models are not refused. @return false when it refused one more: those before may have it
bool MakeGroups(WorldRenderer& renderer, std::span<const M2Element> elements, std::span<const uint32_t> order) {
    s_instances.clear();
    s_groups.clear();
    s_counts = {};
    bool all = true;
    // One of the game between two of ours has its place there.
    bool open = false;

    for (uint32_t place = 0; place < order.size(); place++) {
        const M2Element& element = elements[order[place]];

        if (element.m_model->m_runtimeFlags & M2_FLAGS::M2_CULLED && element.m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        if (!(element.m_flags & M2Element::FLAGS::GROUPED)) {
            open = false;
            continue;
        }

        s_counts.left++;
        Drawn& drawn = FindDrawn(renderer, *element.m_model);
        const uint32_t object = drawn.refused ? NO_OBJECT : FindObject(drawn, element);

        if (object == NO_OBJECT) {
            all &= drawn.refused;
            drawn.refused = true;
            open = false;
            continue;
        }

        if (!open || !AreAlike(*s_instances.back().element, element)) {
            s_groups.push_back({ place, 0, static_cast<uint32_t>(s_instances.size()), 0, {} });
            open = true;
        }

        Group& group = s_groups.back();
        s_instances.push_back({ &element, element.m_model->m_groupNumber, object });
        group.places = place + 1 - group.place;
        group.count++;
    }

    return all;
}

WorldPipeline MakePipeline(const Group& group, bool shadows) {
    const std::span<const Instance> instances = std::span(s_instances).subspan(group.first, group.count);
    const M2Element& element = *instances[0].element;
    const ModelFileMaterial& settings = element.m_model->m_shared->Model().materials[element.m_batch->material];
    const ModelProgram program = element.m_model->GetMaterial(element.index, *element.m_skinSection).program;
    WorldPipeline pipeline;
    pipeline.formula = program.formula;
    pipeline.unread = program.unread;
    pipeline.vertices = GxVBF_PBNT2;
    pipeline.blend = static_cast<EGxBlend>(s_blendModes[M2PASS_0][settings.blend]);
    pipeline.shadow = shadows && !(settings.flags & (ModelFileMaterial::F_UNLIT | ModelFileMaterial::F_NO_SHADOW_RECEIVE)) && std::ranges::any_of(instances, [](const Instance& instance) {
        return s_lights[s_drawn[instance.model].light].lighting->m_flags & CM2Lighting::SHADOW_MAP_ALLOWED;
    });
    pipeline.culling = !(settings.flags & ModelFileMaterial::F_TWO_SIDED);
    pipeline.depthTest = !(settings.flags & ModelFileMaterial::F_NO_DEPTH_TEST);
    pipeline.depthWrite = !(settings.flags & ModelFileMaterial::F_NO_DEPTH_WRITE);
    return pipeline;
}

bool IsReady(WorldRenderer& renderer, const WorldPipeline& pipeline) {
    if (std::ranges::find(s_ready, pipeline) != s_ready.end()) {
        return true;
    }

    if (std::ranges::find(s_late, pipeline) != s_late.end()) {
        return false;
    }

    const bool ready = renderer.CanDraw(pipeline) && !IsRefused("WOW_MODELS_NO_PIPELINE", static_cast<uint32_t>(s_ready.size() + s_late.size()));
    (ready ? s_ready : s_late).push_back(pipeline);
    return ready;
}

/// Gives each group its pipeline, and refuses the models of those whose pipeline is not ready.
bool FindPipelines(WorldRenderer& renderer, bool shadows) {
    bool all = true;

    for (Group& group : s_groups) {
        group.pipeline = MakePipeline(group, shadows);

        if (IsReady(renderer, group.pipeline)) {
            continue;
        }

        all = false;

        for (const Instance& instance : std::span(s_instances).subspan(group.first, group.count)) {
            s_drawn[instance.model].refused = true;
        }
    }

    return all;
}

uint32_t AddView(WorldRenderer& renderer) {
    C44Matrix projection;
    GxXformProjNative(projection);
    GxVk::ViewGpu view = {};
    std::copy_n(&projection.a0, std::size(view.viewProjection), view.viewProjection);
    // The bones are in the space of the camera already.
    SetRows(view.toView, C44Matrix());
    return renderer.AddView(view);
}

/// Makes the records of a block of light settings. Without room for them their numbers are 0.
void WriteLightBlock(WorldRenderer& renderer, std::span<Light> settings, const ShadowNumbers& shadows, bool fog) {
    std::array<GxVk::LightGpu, LIGHT_BLOCK> lights;
    std::array<GxVk::LocalLightGpu, LIGHT_BLOCK * MOST_LOCALS> locals;
    uint32_t localCount = 0;

    for (uint32_t i = 0; i < settings.size(); i++) {
        const CM2Lighting& lighting = *settings[i].lighting;
        const M2LightRecord record = MakeLightRecord(lighting);
        GxVk::LightGpu& light = lights[i];
        light = record.light;
        light.firstLocal = localCount;
        light.localCount = record.localCount;
        std::ranges::copy(record.Locals(), locals.begin() + localCount);
        localCount += record.localCount;

        if (lighting.m_flags & CM2Lighting::SHADOW_MAP_ALLOWED) {
            light.shadow = lighting.m_flags & CM2Lighting::INTERIOR ? shadows.inside : shadows.outside;
        }

        if (!fog) {
            light.fogScale = 0.0f;
            light.fogOffset = 1.0f;
            light.fogDensity = 1.0f;
        }
    }

    const uint32_t first = renderer.AddLights(std::span(lights).first(settings.size()), std::span(locals).first(localCount));

    for (uint32_t i = 0; i < settings.size(); i++) {
        settings[i].number = first ? first + i : 0;
    }
}

/**
 * Runs a function on all the blocks of a list, then again on those that found no room, now that the tables may grow: they do on the
 * main thread alone.
 *
 * @param write  gets the first of a block and the one after its last
 * @param written  says whether the block that starts there has its records
 * @return false when one has none in the end
 */
template<typename Write, typename Written>
bool WriteBlocks(uint32_t count, uint32_t block, bool threads, Write&& write, Written&& written) {
    const auto writeAll = [&](uint32_t begin, uint32_t end) {
        for (; begin < end; begin += block) {
            write(begin, std::min(begin + block, end));
        }
    };

    if (threads) {
        Jobs::For(count, block, writeAll);
    } else {
        writeAll(0, count);
    }

    for (uint32_t begin = 0; begin < count; begin += block) {
        if (!written(begin)) {
            write(begin, std::min(begin + block, count));
        }

        if (!written(begin)) {
            return false;
        }
    }

    return true;
}

C4Vector Extend(const C3Vector& vector, float w) {
    C4Vector extended;
    extended.x = vector.x;
    extended.y = vector.y;
    extended.z = vector.z;
    extended.w = w;
    return extended;
}

/// Writes the rows of an element. @return how many
uint32_t MakeRows(const M2Element& element, const ModelMaterial& material, std::span<C4Vector, MOST_ROWS> rows) {
    const CM2Model& model = *element.m_model;
    const ModelData& data = model.m_shared->Model();
    const ModelBatch& batch = *element.m_batch;
    const ModelFileMaterial& settings = data.materials[batch.material];
    const std::span<const ModelTextureStage> stages = model.m_shared->GetDraws().drawn.Stages(batch);
    C3Vector diffuse = model.m_diffuseColor;
    C3Vector emissive = model.m_emissiveColor;

    if (settings.blend == M2BLEND_MOD || settings.blend == M2BLEND_MOD2X) {
        // What changes nothing under these blends.
        const float neutral = settings.blend == M2BLEND_MOD2X ? 0.5f : 1.0f;
        diffuse = C3Vector(0.0f, 0.0f, 0.0f);
        emissive = C3Vector(neutral, neutral, neutral);
    } else if (batch.color < data.colors.size()) {
        const C3Vector& color = model.m_colors[batch.color].m_colorTrack.m_currentValue;
        diffuse = C3Vector(color.x * diffuse.x, color.y * diffuse.y, color.z * diffuse.z);
    }

    const float limit = settings.blend == M2BLEND_OPAQUE ? 0.0f : settings.blend == M2BLEND_ALPHA_KEY ? element.m_alpha * ALPHA_KEY : 1.0f / 255.0f;
    rows[0] = Extend(diffuse, element.m_alpha);
    rows[1] = Extend(emissive, limit);
    uint32_t count = GXVK_MODEL_ROWS;

    for (uint32_t i = 0; i < 2; i++) {
        if (material.moves[i]) {
            const C44Matrix& matrix = model.m_textureMatrices[stages[i].transform];
            rows[count++] = Extend(C3Vector(matrix.a0, matrix.b0, matrix.c0), matrix.d0);
            rows[count++] = Extend(C3Vector(matrix.a1, matrix.b1, matrix.c1), matrix.d1);
        }
    }

    STORM_ASSERT(count == material.rows);
    return count;
}

/// Writes the records of a block of instances, with parameters 0 without room for them.
void WriteInstanceBlock(WorldRenderer& renderer, uint32_t begin, uint32_t end, uint32_t firstObject) {
    std::array<C4Vector, INSTANCE_BLOCK * MOST_ROWS> rows;
    uint32_t used = 0;
    // Those of the instance before.
    uint32_t last = 0;
    uint32_t lastCount = 0;

    for (uint32_t i = begin; i < end; i++) {
        const Instance& instance = s_instances[i];
        const M2Element& element = *instance.element;
        const ModelMaterial material = element.m_model->GetMaterial(element.index, *element.m_skinSection);
        const std::span<C4Vector, MOST_ROWS> own = std::span(rows).subspan(used).first<MOST_ROWS>();
        const uint32_t count = MakeRows(element, material, own);

        // Most models of a group have the same colors.
        if (count != lastCount || memcmp(own.data(), &rows[last], count * sizeof(C4Vector)) != 0) {
            last = used;
            lastCount = count;
            used += count;
        }

        s_records[i] = { firstObject + instance.object, s_lights[s_drawn[instance.model].light].number, material.number.value, last };
    }

    const uint32_t first = renderer.AddParameters(std::span(rows).first(used));

    for (uint32_t i = begin; i < end; i++) {
        s_records[i].parameters = first ? first + s_records[i].parameters : 0;
    }
}

/// Makes the records of the pass. @return false without room for all
bool WriteRecords(WorldRenderer& renderer, const ShadowNumbers& shadows, bool threads) {
    s_view = AddView(renderer);
    const uint32_t firstObject = renderer.AddObjects(s_objects);

    if (!s_view || !firstObject) {
        return false;
    }

    const bool fog = g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog);
    const bool lit = WriteBlocks(
        static_cast<uint32_t>(s_lights.size()), LIGHT_BLOCK, threads, [&](uint32_t begin, uint32_t end) { WriteLightBlock(renderer, std::span(s_lights).subspan(begin, end - begin), shadows, fog); },
        [](uint32_t begin) { return s_lights[begin].number != 0; });

    if (!lit) {
        return false;
    }

    s_records.resize(s_instances.size());
    const bool written = WriteBlocks(
        static_cast<uint32_t>(s_instances.size()), INSTANCE_BLOCK, threads, [&](uint32_t begin, uint32_t end) { WriteInstanceBlock(renderer, begin, end, firstObject); },
        [](uint32_t begin) { return s_records[begin].parameters != 0; });

    if (!written) {
        return false;
    }

    s_firstInstance = renderer.AddInstances(s_records);
    return s_firstInstance != 0;
}

/// Whether the models of a group still have the textures their records name: a draw of the game may wait for one, and get another.
bool StillHasTextures(WorldRenderer& renderer, const Group& group) {
    for (uint32_t i = group.first; i < group.first + group.count; i++) {
        const M2Element& element = *s_instances[i].element;

        if (!HasMaterials(renderer, *element.m_model) || element.m_model->GetMaterial(element.index, *element.m_skinSection).number.value != s_records[i].material) {
            return false;
        }
    }

    return true;
}

/// Has the textures of a group repeat as the draws of the game leave them: a particle drawn later may be of the same file, and say nothing of it.
void SetWraps(const Group& group) {
    for (uint32_t number = group.first; number < group.first + group.count; number++) {
        // One material, the same textures.
        if (number > group.first && s_records[number].material == s_records[number - 1].material) {
            continue;
        }

        const M2Element& element = *s_instances[number].element;
        const CM2Model& model = *element.m_model;
        const std::span<const ModelTexture> textures = model.m_shared->Model().textures;

        for (const ModelTextureStage& stage : model.m_shared->GetDraws().drawn.Stages(*element.m_batch)) {
            const HTEXTURE texture = stage.texture < textures.size() ? model.m_textures[stage.texture] : nullptr;
            CGxTex* const gxTex = texture ? TextureGetGxTex(texture, 0, nullptr) : nullptr;

            if (gxTex) {
                const uint32_t flags = textures[stage.texture].flags;
                GxTexSetWrap(gxTex, static_cast<EGxTexWrapMode>(flags & 1), static_cast<EGxTexWrapMode>(flags >> 1 & 1));
            }
        }
    }
}

bool DrawGroup(const Group& group) {
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const M2Element& element = *s_instances[group.first].element;
    CM2Model& model = *element.m_model;
    CM2Shared& shared = *model.m_shared;
    shared.m_cache->LinkToSharedUpdateList(&shared);

    if ((s_replacements != TextureReplacements() || s_releases != CM2Model::MaterialReleases()) && !StillHasTextures(renderer, group)) {
        return false;
    }

    if (!model.SetBuffers()) {
        return false;
    }

    WorldDraw draw;
    draw.pipeline = group.pipeline;
    // For it never to wait.
    draw.standIn = group.pipeline.formula;
    draw.vertices = shared.GetGeometry()->VertexBuffer();
    draw.indices = IsJoined(element) ? model.m_optGeo->m_indexBuf : shared.GetGeometry()->IndexBuffer();
    draw.firstIndex = element.m_skinSection->firstIndex;
    draw.indexCount = element.m_skinSection->indexCount;
    draw.view = s_view;

    if (IsNthRefused(s_refusedGroups, group.first) || !renderer.DrawWorld(draw, s_firstInstance + group.first, group.count)) {
        return false;
    }

    SetWraps(group);
    return true;
}

} // namespace

bool ModelGroups::CanGroup(const CM2Model& model, bool projects) {
    if (!model.m_materials || model.m_materialsFrame != g_theGxDevicePtr->m_frameCount) {
        return false;
    }

    const ModelData& data = model.m_shared->Model();
    const ModelMaterials& materials = *model.m_shared->m_materials;

    if (!materials.SharesSurfaces()) {
        return true;
    }

    const M2ModelOptGeo* const joined = model.m_optGeo;
    const std::span<const ModelDrawnBatch> batches = model.GetDrawnBatches();
    const std::span<const ModelSection> sections = model.GetDrawnSections();
    SurfaceSides sides;

    for (uint32_t i = 0; i < batches.size(); i++) {
        const ModelBatch& batch = batches[i].batch;

        if (!model.IsBatchShown(batch)) {
            continue;
        }

        const float alpha = model.GetBatchAlpha(batch);

        // What is projected is drawn on the triangles of the ground, and what no program does is on none.
        if (alpha < CM2Model::LEAST_ALPHA || (projects && batch.flags & ModelBatch::F_PROJECTED_TEXTURE) || model.m_shared->GetDraws().leftOut[model.GetDrawnPart(i)]) {
            continue;
        }

        uint64_t surfaces = 0;

        const uint32_t firstPart = joined ? joined->m_batchRanges[i].m_first : i;
        const uint32_t lastPart = joined ? joined->m_batchRanges[i].m_last : i;

        for (uint32_t part = firstPart; part <= lastPart; part++) {
            surfaces |= materials.SharedSurfaces(part);
        }

        sides.Add(surfaces, !CM2Model::IsBatchTransparent(data, batch, alpha) && model.GetMaterial(i, sections[batch.section]).number.value);
    }

    return sides.AreApart();
}

uint32_t ModelGroups::Write(const CM2Scene& scene, std::span<const M2Element> elements, std::span<const uint32_t> order) {
    PROFILE_ZONE_N("M2 groups");
    JOBS_ASSERT_SERIAL();
    s_pass++;
    s_cursor = 0;
    s_groups.clear();
    s_instances.clear();
    s_drawn.clear();
    s_lights.clear();
    s_objects.clear();
    s_ready.clear();
    s_late.clear();
    WorldRenderer* const renderer = g_theGxDevicePtr->World();

    if (!renderer || std::ranges::none_of(order, [&](uint32_t element) { return (elements[element].m_flags & M2Element::FLAGS::GROUPED) != 0; })) {
        return s_pass;
    }

    s_replacements = TextureReplacements();
    s_releases = CM2Model::MaterialReleases();
    s_refusedModels = RefusedEvery("WOW_MODELS_NO_BONES");
    s_refusedGroups = RefusedEvery("WOW_MODELS_NO_DRAW");
    const ShadowNumbers shadows = AddShadowRecords(*renderer, C44Matrix());
    const bool shadowed = CShadowCache::GetShadowValue();
    const bool threads = scene.m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS;

    // The groups change with the models that are refused, and those that are left have pipelines that are ready.
    while (!MakeGroups(*renderer, elements, order) || !FindPipelines(*renderer, shadowed)) {
    }

    const bool room = (!shadowed || (shadows.outside && shadows.inside)) && (s_instances.empty() || WriteRecords(*renderer, shadows, threads)) && !IsRefused("WOW_MODELS_NO_ROOM", s_pass);

    if (!room) {
        s_groups.clear();
    }

    return s_pass;
}

uint32_t ModelGroups::Draw(uint32_t pass, uint32_t index) {
    // Another scene may be drawn in the middle of a pass, by the callback of a model.
    if (pass != s_pass) {
        return 0;
    }

    while (s_cursor < s_groups.size() && s_groups[s_cursor].place < index) {
        s_cursor++;
    }

    if (s_cursor == s_groups.size() || s_groups[s_cursor].place != index) {
        return 0;
    }

    const Group& group = s_groups[s_cursor++];

    if (!DrawGroup(group)) {
        return 0;
    }

    const bool joined = IsJoined(*s_instances[group.first].element);
    s_counts.groups++;
    s_counts.elements += group.count;
    s_counts.alone += group.count == 1;
    s_counts.joined += joined;
    s_counts.left -= group.count;
    return group.places;
}

uint32_t ModelGroups::DrawDepths(const CM2Scene& scene, std::span<const M2Element> elements, std::span<const uint32_t> order) {
    if (order.empty()) {
        return 0;
    }

    Write(scene, elements, order);
    uint32_t drawn = 0;

    for (const Group& group : s_groups) {
        const WorldPipeline& pipeline = group.pipeline;

        if (pipeline.depthTest && pipeline.depthWrite && (pipeline.blend == GxBlend_Opaque || pipeline.blend == GxBlend_AlphaKey)) {
            drawn += DrawGroup(group);
        }
    }

    s_groups.clear();
    return drawn;
}

const ModelGroups::Counts& ModelGroups::LastCounts() {
    return s_counts;
}
