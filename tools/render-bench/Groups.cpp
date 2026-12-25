#include "tools/render-bench/Groups.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/CImVector.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelGroups.h"
#include "engine/models/ModelMaterials.h"
#include "tools/render-bench/Image.h"
#include "tools/render-bench/Startup.h"
#include "tools/render-bench/World.h"

namespace {

constexpr float FIELD_OF_VIEW = 1.2f;
/// Frames a file may wait for the pipelines of its groups.
constexpr uint32_t MOST_FRAMES = 600;
constexpr uint32_t MOST_PICTURES = 20;
constexpr uint32_t ANIMATION_MS = 700;

/// What a copy has of its own.
struct Copy {
    CImVector skin;
    C3Vector diffuse;
    C3Vector emissive;
    C3Vector ambient;
    C3Vector sun;
    C3Vector direction;
    float turn;
    float scale;
};

const std::array<Copy, 3> COPIES = { {
    { { 0x30, 0x60, 0xF0, 0xFF }, { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.3f, 0.3f, 0.4f }, { 0.8f, 0.7f, 0.6f }, { 0.6f, 0.0f, -0.8f }, 0.3f, 1.0f },
    { { 0xF0, 0x50, 0x20, 0xFF }, { 0.4f, 0.8f, 1.0f }, { 0.2f, 0.0f, 0.1f }, { 0.1f, 0.4f, 0.2f }, { 0.5f, 0.9f, 0.9f }, { 0.0f, 0.8f, -0.6f }, 2.1f, 0.8f },
    { { 0x40, 0xE0, 0x50, 0xFF }, { 1.0f, 0.5f, 0.3f }, { 0.0f, 0.1f, 0.0f }, { 0.5f, 0.2f, 0.2f }, { 0.9f, 0.4f, 0.8f }, { 0.0f, -0.6f, -0.8f }, 4.4f, 0.9f },
} };

struct Shown {
    std::string name;
    CM2Scene* scene = nullptr;
    std::array<CM2Model*, COPIES.size()> models = {};
};

/// Of the batches that may be drawn in groups.
struct Seen {
    uint32_t files = 0;
    uint32_t batches = 0;
    /// Not drawn so.
    uint32_t left = 0;
    uint32_t alone = 0;
    uint32_t joined = 0;
    /// Their vertices name no bone.
    uint32_t rigid = 0;
    uint32_t multiplied = 0;
    uint32_t moving = 0;
    uint32_t blended = 0;
};

/// Why no batch of a file is marked for the groups.
enum SKIP {
    SKIP_NO_OPAQUE,
    SKIP_NO_FORMULA,
    /// ModelGroups::CanGroup.
    SKIP_SHARED,
    /// The records of the models are not there: a texture is missing, or there is no room.
    SKIP_NO_MATERIAL,
    /// The models are not drawn at all.
    SKIP_HIDDEN,
    /// No reason: a fault.
    SKIP_WRONG,
    SKIPS,
};

const std::array<const char*, SKIPS> SKIP_NAMES = {
    "without an opaque batch",
    "without a formula for one",
    "with a surface the programs of the game draw a part of",
    "WITHOUT MATERIALS",
    "NOT DRAWN AT ALL",
    "LEFT OUT WITHOUT A REASON",
};

std::vector<std::string> s_names;
std::array<HTEXTURE, COPIES.size()> s_skins;
size_t s_next;
Shown s_shown;
uint32_t s_frames;
Seen s_seen;
/// Files.
std::array<uint32_t, SKIPS> s_skipped;
uint32_t s_unread;
uint32_t s_different;
/// Of RepeatsInTwoWays, those that show it.
uint32_t s_twoWays;

void Light(CM2Model*, CM2Lighting* lighting, void* arg) {
    const Copy& copy = COPIES[*static_cast<const uint32_t*>(arg)];
    lighting->AddAmbient(copy.ambient);
    lighting->AddDiffuse(copy.sun, copy.direction);
}

/// Has the texels of a texture there for the next frame, which can then name it in its records.
void Fill(HTEXTURE texture) {
    CGxTex* const filled = TextureGetGxTex(texture, 1, nullptr);

    if (filled && filled->m_needsUpdate) {
        g_theGxDevicePtr->TexMarkForUpdate(filled, CiRect(), 1);
    }
}

/// @return false when the file cannot be read
bool Load(const std::string& name) {
    static const std::array<uint32_t, COPIES.size()> NUMBERS = { 0, 1, 2 };
    s_shown = { name, M2CreateScene(), {} };

    for (uint32_t i = 0; i < COPIES.size(); i++) {
        CM2Model* const model = s_shown.scene->CreateModel(name.c_str(), 0);

        if (!model) {
            return false;
        }

        s_shown.models[i] = model;
        model->WaitForLoad(nullptr);

        if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
            return false;
        }

        const std::span<const ModelTexture> textures = model->m_shared->Model().textures;

        for (uint32_t texture = 0; texture < textures.size(); texture++) {
            if (textures[texture].kind) {
                model->ReplaceTexture(textures[texture].kind, s_skins[i]);
            } else if (model->m_textures[texture]) {
                Fill(model->m_textures[texture]);
            }
        }

        model->SetDiffuseTint(COPIES[i].diffuse);
        model->SetEmissiveTint(COPIES[i].emissive);
        model->m_lightingCallback = &Light;
        model->m_lightingArg = const_cast<uint32_t*>(&NUMBERS[i]);
        model->SetEmittersEnabled(0);
        model->SetRibbonsEnabled(0);
    }

    // Moving textures and colors have then left the values they start with.
    s_shown.scene->AdvanceTime(ANIMATION_MS);
    s_shown.models.back()->OptimizeVisibleGeometry();
    return true;
}

void Unload() {
    for (CM2Model* const model : s_shown.models) {
        if (model) {
            model->Release();
        }
    }

    s_shown.scene->Release();
    s_shown = {};
}

/// Puts the copies next to each other: they are drawn in the frame that asks for it.
void Place() {
    const float radius = std::max(s_shown.models[0]->m_shared->Model().radius, 0.1f);

    for (uint32_t i = 0; i < COPIES.size(); i++) {
        const float side = (static_cast<float>(i) - 1.0f) * 1.6f * radius;
        s_shown.models[i]->SetWorldTransform(C3Vector(0.0f, side, 0.0f), COPIES[i].turn, COPIES[i].scale);
        s_shown.models[i]->SetAnimating(1);
        s_shown.models[i]->m_runtimeFlags |= M2_FLAGS::M2_DRAW_ENABLED;
    }
}

void SetCamera() {
    const ModelData& shown = s_shown.models[0]->m_shared->Model();
    const float radius = std::max(shown.radius, 0.1f);
    const C3Vector center(0.0f, 0.0f, 0.5f * (shown.bounds.b.z + shown.bounds.t.z));
    const C3Vector eye = center + C3Vector(-4.0f * radius, 0.0f, radius);
    C44Matrix view;
    C44Matrix projection;
    GxuXformCreateLookAtSgCompat(eye, center, C3Vector(0.0f, 0.0f, 1.0f), view);
    GxuXformCreateProjection_SG(FIELD_OF_VIEW, 16.0f / 9.0f, radius, 8.0f * radius, projection);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxXformSetProjection(projection);
    GxXformSetView(view);
    CShaderEffect::UpdateProjMatrix();
}

/// @return the picture of what Animate left in the lists
Image Draw(bool groups) {
    _putenv(groups ? "WOW_MODELS_NO_DRAW=" : "WOW_MODELS_NO_DRAW=1");
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });

    for (const M2PASS pass : { M2PASS_0, M2PASS_1, M2PASS_2 }) {
        s_shown.scene->Draw(pass);
    }

    return ImageReadScreen();
}

/// The opaque batches on the screen that may be drawn in groups.
std::vector<const M2Element*> FindGrouped() {
    const TSGrowableArray<uint32_t>& order = s_shown.scene->m_passElements[M2PASS_0];
    std::vector<const M2Element*> grouped;

    for (uint32_t i = 0; i < order.m_count; i++) {
        const M2Element& element = s_shown.scene->m_elements.m_data[order.m_data[i]];

        if (element.m_flags & M2Element::FLAGS::GROUPED) {
            grouped.push_back(&element);
        }
    }

    return grouped;
}

void Count(std::span<const M2Element* const> grouped, const ModelGroups::Counts& counts) {
    s_seen.files++;
    s_seen.batches += counts.elements;
    s_seen.left += counts.left;
    s_seen.alone += counts.alone;
    s_seen.joined += counts.joined;

    for (const M2Element* const element : grouped) {
        const uint16_t blend = element->m_model->m_shared->Model().materials[element->m_batch->material].blend;
        s_seen.rigid += !element->m_skinSection->boneInfluences;
        s_seen.multiplied += blend == M2BLEND_MOD || blend == M2BLEND_MOD2X;
        s_seen.blended += blend > M2BLEND_ALPHA_KEY;
        s_seen.moving += element->m_model->GetMaterial(element->index, *element->m_skinSection).rows > GXVK_MODEL_ROWS;
    }
}

/// Why FindGrouped finds nothing.
SKIP FindReason() {
    if (std::ranges::none_of(s_shown.models, [](CM2Model* model) { return model->IsDrawable(0, 0) != 0; })) {
        return SKIP_HIDDEN;
    }

    const CM2Scene& scene = *s_shown.scene;
    SKIP reason = SKIP_NO_OPAQUE;

    for (const TSGrowableArray<uint32_t>* const list : { &scene.m_passElements[M2PASS_0], &scene.m_doodadElements }) {
        for (const uint32_t index : std::span(list->m_data, list->m_count)) {
            const M2Element& element = scene.m_elements.m_data[index];

            if (element.m_type != M2_ELEMENT_BATCH && element.m_type != M2_ELEMENT_DOODAD_BATCH) {
                continue;
            }

            const CM2Model& model = *element.m_model;

            // The last in the list above that is true of a batch is the one to know.
            if (model.m_materialsFrame != g_theGxDevicePtr->m_frameCount) {
                reason = std::max(reason, SKIP_NO_MATERIAL);
            } else if (!model.GetMaterial(element.index, *element.m_skinSection).number.value) {
                reason = std::max(reason, SKIP_NO_FORMULA);
            } else {
                reason = std::max(reason, ModelGroups::CanGroup(model, scene.m_projectTextureCallback != nullptr) ? SKIP_WRONG : SKIP_SHARED);
            }
        }
    }

    return reason;
}

/**
 * Whether a batch has one texture in both of its stages, and the file repeats it in one and not in the other. The programs of the
 * game repeat a texture in one way at a time, that of the last stage; ours do as the file says.
 */
bool RepeatsInTwoWays(const M2Element& element) {
    const std::span<const ModelTexture> textures = element.m_model->m_shared->Model().textures;
    const std::span<const ModelTextureStage> stages = element.m_model->m_shared->GetDraws().drawn.Stages(*element.m_batch);

    if (stages.size() < 2) {
        return false;
    }

    const uint32_t first = stages[0].texture;
    const uint32_t second = stages[1].texture;

    if (first >= textures.size() || second >= textures.size() || !element.m_model->m_textures[first] || !element.m_model->m_textures[second]) {
        return false;
    }

    return TextureGetGxTex(element.m_model->m_textures[first], 0, nullptr) == TextureGetGxTex(element.m_model->m_textures[second], 0, nullptr)
        && ((textures[first].flags ^ textures[second].flags) & (ModelTexture::F_WRAP_U | ModelTexture::F_WRAP_V)) != 0;
}

/// @return false while the pipelines of its groups are being made
bool Compare(const std::string& out) {
    Place();
    SetCamera();
    // The camera has its place in the view already.
    s_shown.scene->Animate(C3Vector());
    const std::vector<const M2Element*> grouped = FindGrouped();

    if (grouped.empty()) {
        const SKIP reason = FindReason();
        s_skipped[reason]++;

        if (reason >= SKIP_NO_MATERIAL) {
            printf("%s: %s\n", SKIP_NAMES[reason], s_shown.name.c_str());
        }

        return true;
    }

    const WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const uint32_t before = renderer.Unready().plainer;
    const Image ours = Draw(true);
    const ModelGroups::Counts counts = ModelGroups::LastCounts();

    if (renderer.Unready().plainer != before && ++s_frames < MOST_FRAMES) {
        return false;
    }

    s_frames = 0;
    Count(grouped, counts);
    const Image theirs = Draw(false);
    ImageDifference result;
    Image difference;

    if (!ImageCompare(theirs, ours, 1, 8, result, difference) || result.share > 0.0) {
        const bool twoWays = std::ranges::any_of(grouped, [](const M2Element* element) { return RepeatsInTwoWays(*element); });
        printf("%s: %s, %.4f%% of the pixels, largest %u\n", twoWays ? "one texture repeated in two ways" : "DIFFERENT", s_shown.name.c_str(), result.share * 100.0, result.largest);

        if (twoWays) {
            s_twoWays++;
            return true;
        }

        if (s_different++ < MOST_PICTURES) {
            const std::string path = out + "\\groups-" + std::to_string(s_different);
            ImageWriteBmp((path + "-game.bmp").c_str(), theirs);
            ImageWriteBmp((path + "-ours.bmp").c_str(), ours);
        }
    }

    return true;
}

} // namespace

GROUPS_STATE GroupsPaint(uint32_t every, const std::string& out) {
#ifndef WOWDECOMP_DEBUG_FEATURES
    printf("-groups needs the debug features\n");
    return GROUPS_DIFFERENT;
#endif

    if (s_names.empty()) {
        // The world sets what the programs of the game read and no model gives them.
        WorldOpen(WorldFindMap("1"), C3Vector(-2350.0f, -500.0f, 5.0f), 0.0f, 0.0f, 720, {});
        WorldDrawFrame(0.0f);
        StartupListFiles(".m2", s_names);
        M2SetCacheFlags(M2GetCacheFlags() | CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS);

        for (uint32_t i = 0; i < COPIES.size(); i++) {
            s_skins[i] = TextureCreateSolid(COPIES[i].skin);
            Fill(s_skins[i]);
        }
    }

    // A file is loaded in the frame before the one it is drawn in.
    if (s_shown.scene) {
        if (!Compare(out)) {
            return GROUPS_RUNNING;
        }

        Unload();
    }

    while (s_next < s_names.size()) {
        const std::string& name = s_names[s_next];
        s_next += every;

        if (Load(name)) {
            return GROUPS_RUNNING;
        }

        s_unread++;
        Unload();
    }

    WorldClose();

    for (const HTEXTURE skin : s_skins) {
        HandleClose(std::bit_cast<HOBJECT>(skin));
    }

    printf("%u files drawn in groups, one of %u of %zu, %u not read, %u with other pixels, and %u that repeat one texture in two ways\n", s_seen.files, every, s_names.size(), s_unread, s_different, s_twoWays);
    printf("no group for");

    for (uint32_t i = 0; i < SKIPS; i++) {
        printf("%s %u %s", i ? "," : "", s_skipped[i], SKIP_NAMES[i]);
    }

    printf("\n");
    printf("%u batches: %u whose vertices name no bone, %u with a moving texture, %u blended over another, %u of these multiply, %u groups of joined parts, %u of one; %u batches left to the game's programs\n",
        s_seen.batches, s_seen.rigid, s_seen.moving, s_seen.blended, s_seen.multiplied, s_seen.joined, s_seen.alone, s_seen.left);
    return s_different || s_skipped[SKIP_WRONG] || s_seen.left || !s_seen.files ? GROUPS_DIFFERENT : GROUPS_ALIKE;
}
