// The records of the models of one file: which models share them, and that each is given back.
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <vector>
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/models/M2Data.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/ModelSurfaces.h"
#include "tools/gx-vulkan-test/Test.h"

using namespace GxVk;

/// Keeps the materials, and nothing else. It has room for a few of them.
class MaterialKeeper final : public WorldRenderer {
    public:
    /// By number.
    std::map<uint32_t, MaterialGpu> kept;
    uint32_t made = 0;
    size_t room = 100;
    /// Whether one was given back that was not there.
    bool wrong = false;

    uint32_t AddView(const ViewGpu&) override { return 0; }
    uint32_t AddShadow(const ShadowGpu&) override { return 0; }
    uint32_t AddLight(const LightGpu&, std::span<const LocalLightGpu>) override { return 0; }
    uint32_t AddLights(std::span<LightGpu>, std::span<const LocalLightGpu>) override { return 0; }
    uint32_t AddObjects(std::span<const ObjectGpu>) override { return 0; }
    uint32_t AddParameters(std::span<const C4Vector>) override { return 0; }
    uint32_t AddInstances(std::span<const InstanceGpu>) override { return 0; }
    bool AddParticles(ParticleRoom&, uint32_t, uint32_t) override { return false; }
    bool IsCurrent(const ParticleRoom&) const override { return false; }
    uint32_t NumberInRecord(uint32_t number) const override { return number; }

    MaterialNumber CreateMaterial(const MaterialGpu& material) override {
        if (this->kept.size() >= this->room) {
            return {};
        }

        this->kept[++this->made] = material;
        return { this->made };
    }

    void ReplaceMaterial(MaterialNumber& number, const MaterialGpu& material) override {
        this->DestroyMaterial(number);
        number = this->CreateMaterial(material);
    }

    void DestroyMaterial(MaterialNumber number) override {
        this->wrong |= !this->kept.erase(number.value);
    }

    ParticleStyleNumber CreateParticleStyle(std::span<const ParticleRowGpu>) override { return {}; }
    void DestroyParticleStyle(ParticleStyleNumber) override {}
    uint32_t TextureWord(CGxTex*) override { return 0; }
    bool PreparePipeline(const WorldPipeline&, bool) override { return false; }
    void StartPipelines() override {}
    void FinishStandIns() override {}
    bool CanDraw(const WorldPipeline&) override { return false; }
    bool DrawWorld(const WorldDraw&, uint32_t, uint32_t) override { return false; }
    UnreadyDraws Unready() const override { return {}; }
    void CountLeftOut(uint32_t) override {}
    void CountWithoutProgram(uint32_t) override {}
    bool DrawParticles(const ParticleDraw&, uint32_t, uint32_t) override { return false; }
    bool JoinsParticles() const override { return false; }
};

/// The places of the textures in the file: the skin comes after another, which only a particle has.
static constexpr uint32_t SKIN = 1;
static constexpr uint32_t GLOW = 3;

enum BATCHES : uint32_t {
    BODY,
    /// Another part of the body, as each of the geosets of a character.
    HAND,
    /// The body again, blended and moved.
    CLOTH,
    /// Two textures.
    ARMOR,
    /// The second is past the end of the file's.
    BROKEN,
    /// Without a formula.
    ODD,
    /// The same, of a newer client.
    NEWER,
};

static const ModelBatchSurface BATCH_SURFACES[] = {
    { { .shader = 0x00 }, { SKIN } },
    { { .shader = 0x00 }, { SKIN } },
    { { .shader = 0x10, .blend = M2BLEND_ALPHA, .moves = { true } }, { SKIN } },
    { { .shader = 0x4011, .textureCount = 2, .moves = { true, true } }, { GLOW, SKIN } },
    { { .shader = 0x4011, .textureCount = 2 }, { SKIN, ModelBatchSurface::MISSING } },
    { { .shader = 0x20 }, { SKIN } },
    { { .shader = 0x8013, .newer = true }, { SKIN } },
};

/// Those of a set: the formula is not in a record, so BROKEN has the one of BODY.
static constexpr uint32_t RECORDS = 3;

static uint32_t NumberOf(const ModelMaterials& materials, const ModelMaterialSet* set, uint32_t batch) {
    return set ? materials.Find(*set, batch, 4).number.value : 0;
}

static void CheckSharing() {
    MaterialKeeper keeper;
    ModelMaterials materials(BATCH_SURFACES);
    Expect(std::ranges::equal(materials.Textures(), std::array{ SKIN, GLOW }) && !keeper.made, "a file names the textures its batches read, once each, and has no record before a model asks");

    // The words of the skins and of what glows, in the order above.
    const uint32_t red[] = { WrapTextureWord(7, true, true), WrapTextureWord(9, true, true) };
    const uint32_t blue[] = { WrapTextureWord(8, true, true), red[1] };
    const uint32_t clamped[] = { WrapTextureWord(7, false, true), red[1] };
    const uint32_t bare[] = { 0, red[1] };
    const ModelMaterialSet* const first = materials.Acquire(keeper, red);
    const ModelMaterialSet* const second = materials.Acquire(keeper, red);
    const uint32_t body = NumberOf(materials, first, BODY);
    Expect(first && first == second && ModelMaterials::Matches(*first, red) && keeper.made == RECORDS, "two models with the same textures share their records");
    Expect(body && body == NumberOf(materials, first, HAND) && body != NumberOf(materials, first, CLOTH), "and so do the batches that ask for the same");

    const auto words = [&](const ModelMaterialSet* set, uint32_t batch, uint32_t one, uint32_t other) {
        const MaterialGpu& record = keeper.kept[NumberOf(materials, set, batch)];
        return record.textures[0] == one && record.textures[1] == other;
    };
    Expect(words(first, BODY, red[0], 0) && words(first, ARMOR, red[1], red[0]), "a record names the textures of its batch");
    Expect(words(first, BROKEN, red[0], 0), "and none for one past the end of the file's");
    Expect(!NumberOf(materials, first, ODD) && !NumberOf(materials, first, NEWER), "a batch without a formula has no record");
    Expect(materials.LeftOut() == 1 && materials.Find(*first, NEWER, 4).leftOut && !materials.Find(*first, ODD, 4).leftOut && !materials.Find(*first, BODY, 4).leftOut,
        "and one of a newer client is to be left out: the programs of the game are not for it");

    const ModelMaterialSet* const other = materials.Acquire(keeper, blue);
    Expect(other && other != first && NumberOf(materials, other, BODY) != body && words(other, BODY, blue[0], 0), "another skin has other records");
    materials.Release(&keeper, other);
    const ModelMaterialSet* const back = materials.Acquire(keeper, red);
    Expect(back == first && keeper.kept.size() == RECORDS, "the skin of before gives the records of before, and those of the other are gone");

    const ModelMaterialSet* const held = materials.Acquire(keeper, clamped);
    Expect(held && NumberOf(materials, held, BODY) != body && words(held, BODY, clamped[0], 0), "the same texture repeated otherwise has other records");
    const ModelMaterialSet* const naked = materials.Acquire(keeper, bare);
    Expect(naked && words(naked, BODY, 0, 0) && words(naked, ARMOR, red[1], 0), "one that is missing stays 0");

    for (const ModelMaterialSet* const set : { first, second, back, held }) {
        materials.Release(&keeper, set);
    }

    Expect(materials.SetCount() == 1 && keeper.kept.size() == RECORDS, "a set lives as long as one model holds it");
    // The renderer may be gone before the last model.
    materials.Release(nullptr, naked);
    Expect(!materials.SetCount() && !keeper.wrong, "and every record is given back once");
}

static void CheckElement() {
    MaterialKeeper keeper;
    ModelMaterials materials(BATCH_SURFACES);
    const uint32_t words[] = { 7, 9 };
    const ModelMaterialSet* const set = materials.Acquire(keeper, words);
    const ModelMaterial body = materials.Find(*set, BODY, 1);
    const ModelMaterial cloth = materials.Find(*set, CLOTH, 4);
    const ModelMaterial armor = materials.Find(*set, ARMOR, 0);
    constexpr uint32_t WEIGHTS = 1u << GXVK_INPUT_BLENDWEIGHT;
    constexpr uint32_t BONES = 1u << GXVK_INPUT_BLENDINDICES;
    constexpr uint32_t SECOND = 1u << (GXVK_INPUT_TEXCOORD0 + 1);
    Expect(body.program.formula == GXVK_FORMULA_MODEL_OPAQUE && cloth.program.formula == GXVK_FORMULA_MODEL_MOD && armor.program.formula == GXVK_FORMULA_MODEL_MOD_MOD, "an element has the formula of its batch");
    Expect(body.program.unread == (WEIGHTS | SECOND) && cloth.program.unread == SECOND && armor.program.unread == (WEIGHTS | BONES), "and leaves out what its section and its textures do not need");
    Expect(body.rows == GXVK_MODEL_ROWS && !body.moves[0] && cloth.rows == GXVK_MODEL_ROWS + 2 && cloth.moves[0] && !cloth.moves[1] && armor.rows == GXVK_MODEL_ROWS + 4 && armor.moves[0] && armor.moves[1], "and knows the rows of its parameters");
    materials.Release(&keeper, set);
}

static void CheckNoRoom() {
    MaterialKeeper keeper;
    keeper.room = 2 * RECORDS - 1;
    ModelMaterials materials(BATCH_SURFACES);
    const uint32_t red[] = { 7, 9 };
    const uint32_t blue[] = { 8, 9 };
    const ModelMaterialSet* const first = materials.Acquire(keeper, red);
    const ModelMaterialSet* const refused = materials.Acquire(keeper, blue);
    Expect(first && !refused && keeper.kept.size() == RECORDS && materials.SetCount() == 1, "without room for all the records of a model it has none");
    materials.Release(&keeper, first);
    const ModelMaterialSet* const later = materials.Acquire(keeper, blue);
    Expect(later && keeper.kept.size() == RECORDS, "and has them once there is room");
    materials.Release(&keeper, later);
    Expect(keeper.kept.empty() && !keeper.wrong, "nothing of it is left");
}

/// Thousands of models that come and go, with a skin of a few each, or one of their own.
static void CheckCrowd() {
    constexpr uint32_t FILES = 50;
    constexpr uint32_t MODELS = 4000;
    MaterialKeeper keeper;
    keeper.room = SIZE_MAX;
    std::vector<std::unique_ptr<ModelMaterials>> files;
    std::vector<const ModelMaterialSet*> held(MODELS);
    bool right = true;

    for (uint32_t i = 0; i < FILES; i++) {
        files.push_back(std::make_unique<ModelMaterials>(BATCH_SURFACES));
    }

    const auto acquire = [&](uint32_t model, uint32_t round) {
        // One in ten is a character, whose skin nobody else has.
        const uint32_t skin = model % 10 ? 100 + (model / FILES + round) % 3 : 1000 + model;
        const uint32_t words[] = { skin, 99 };
        held[model] = files[model % FILES]->Acquire(keeper, words);
        right &= held[model] && keeper.kept[NumberOf(*files[model % FILES], held[model], BODY)].textures[0] == skin;
    };

    for (uint32_t model = 0; model < MODELS; model++) {
        acquire(model, 0);
    }

    // The files whose number is a multiple of ten have characters only: of the others, each has three skins.
    const size_t expected = RECORDS * (MODELS / 10 + (FILES - FILES / 10) * 3);
    Expect(right && keeper.kept.size() == expected, "thousands of models have a record for each skin, not for each model");

    for (uint32_t round = 1; round < 4; round++) {
        for (uint32_t model = round; model < MODELS; model += round) {
            files[model % FILES]->Release(&keeper, held[model]);
            acquire(model, round);
        }
    }

    Expect(right && !keeper.wrong, "each has those of its skin whatever the others change");

    for (uint32_t model = 0; model < MODELS; model++) {
        files[model % FILES]->Release(&keeper, held[model]);
    }

    Expect(keeper.kept.empty() && !keeper.wrong, "and none is left once they are gone");
}

/// Squares side by side, of two triangles each, and what some sections make of them.
static void CheckSurfaces() {
    std::vector<M2Vertex> points;
    std::vector<uint16_t> vertices;

    // The corners of each square twice, as a file has those whose normals differ.
    for (uint32_t i = 0; i < 40; i++) {
        M2Vertex point = {};
        point.m_position = C3Vector(static_cast<float>(i % 20 / 2), static_cast<float>(i % 2), i < 20 ? 0.0f : -0.0f);
        points.push_back(point);
        vertices.push_back(static_cast<uint16_t>(39 - i));
    }

    std::vector<uint16_t> indices;
    std::vector<M2SkinSection> sections;
    // The place in the list of vertices of a corner, of the first copy or the second.
    const auto corner = [](uint32_t number, uint32_t copy) { return static_cast<uint16_t>(39 - number - 20 * copy); };
    const auto add = [&](std::initializer_list<std::array<uint16_t, 3>> triangles) {
        M2SkinSection section = {};
        section.indexStart = static_cast<uint16_t>(indices.size());
        section.indexCount = static_cast<uint16_t>(3 * triangles.size());

        for (const std::array<uint16_t, 3>& triangle : triangles) {
            indices.insert(indices.end(), triangle.begin(), triangle.end());
        }

        sections.push_back(section);
    };
    add({ { corner(0, 0), corner(1, 0), corner(2, 0) }, { corner(1, 0), corner(2, 0), corner(3, 0) } });
    // Its second triangle is one of the first section, from the other copies and turned.
    add({ { corner(6, 0), corner(7, 0), corner(8, 0) }, { corner(3, 1), corner(1, 1), corner(2, 1) } });
    // An edge in common is nothing.
    add({ { corner(2, 0), corner(3, 0), corner(4, 0) } });
    add({ { corner(10, 0), corner(11, 0), corner(12, 0) } });
    // One that joins the fourth section to the first two.
    add({ { corner(6, 1), corner(8, 1), corner(7, 1) }, { corner(12, 1), corner(11, 1), corner(10, 1) } });
    add({ { corner(14, 0), corner(15, 0), corner(16, 0) } });

    const uint16_t drawn[] = { 0, 1, 2, 3, 4, 5, 5 };
    std::vector<M2Batch> batches;

    for (const uint16_t section : drawn) {
        M2Batch batch = {};
        batch.m_skinSectionIndex = section;
        batches.push_back(batch);
    }

    const std::vector<uint64_t> shared = FindSharedSurfaces({ batches, sections, indices, vertices, points });
    Expect(shared.size() == batches.size() && shared[0] && shared[0] == shared[1], "two sections with a triangle in common share a surface");
    Expect(!shared[2], "an edge in common is no surface");
    Expect(shared[3] == shared[0] && shared[4] == shared[0], "and three that touch one another in turn are one");
    Expect(shared[5] && shared[5] == shared[6] && shared[5] != shared[0], "the layers of a section share another");

    // Each batch on the side of its bit.
    const auto areApart = [&shared](uint32_t ours) {
        SurfaceSides sides;

        for (uint32_t i = 0; i < shared.size(); i++) {
            sides.Add(shared[i], ours >> i & 1);
        }

        return sides.AreApart();
    };
    Expect(areApart(0b1111111) && areApart(0b0000000), "one side may draw all the batches of a model");
    Expect(!areApart(0b0111111) && !areApart(0b1011111), "but not one layer of a section and leave the other");
    Expect(!areApart(0b1111110) && !areApart(0b0000010), "nor one of the sections with a triangle in common");
    Expect(areApart(0b0011111) && areApart(0b1100000) && areApart(0b1111011), "a surface that is whole on its side is right, and so is a batch alone");
}

void CheckModelMaterials() {
    CheckSurfaces();
    CheckSharing();
    CheckElement();
    CheckNoRoom();
    CheckCrowd();
}
