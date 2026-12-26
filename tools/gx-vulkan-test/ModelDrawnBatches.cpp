// Which batches of a stock skin are drawn as one, on skins no file of the game has: those of its files are followed by RenderBench
// (-model-batches).
#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/models/ModelDrawnBatches.h"
#include "engine/models/Types.h"
#include "tools/gx-vulkan-test/Test.h"

namespace {

constexpr uint8_t SPHERE = ModelTextureStage::ENVIRONMENT;

struct MadeBatch {
    uint16_t material;
    uint8_t layer;
    uint16_t effect;
    /// Of all its textures.
    uint16_t weight;
    std::vector<uint8_t> coordinates;
};

/// A stock skin of one section, each texture the number of its place.
struct MadeSkin {
    ModelData model;
    ModelSkin skin;
    std::vector<ModelBatch> batches;
    std::vector<ModelTextureStage> stages;

    MadeSkin(std::span<const ModelFileMaterial> materials, std::span<const MadeBatch> made) {
        this->model.materials = materials;

        for (const MadeBatch& one : made) {
            ModelBatch& batch = this->batches.emplace_back();
            batch.material = one.material;
            batch.layer = one.layer;
            batch.effect = one.effect;
            batch.flags = ModelBatch::F_STOCK_EFFECT;
            batch.stageCount = static_cast<uint8_t>(one.coordinates.size());
            batch.firstStage = static_cast<uint32_t>(this->stages.size());

            for (uint16_t i = 0; i < one.coordinates.size(); i++) {
                ModelTextureStage& stage = this->stages.emplace_back();
                stage.texture = i;
                stage.weight = one.weight;
                stage.coordinates = one.coordinates[i];
            }
        }

        this->skin.batches = this->batches;
        this->skin.stages = this->stages;
        this->skin.indexCount = 3;
    }
};

bool HasStages(const ModelDrawnBatches& drawn, size_t batch, uint16_t effect, uint16_t weight, std::span<const uint8_t> coordinates) {
    if (batch >= drawn.batches.size() || drawn.batches[batch].batch.effect != effect) {
        return false;
    }

    const std::span<const ModelTextureStage> stages = drawn.Stages(drawn.batches[batch].batch);

    for (size_t i = 0; i < stages.size() && i < coordinates.size(); i++) {
        if (stages[i].weight != weight || stages[i].coordinates != coordinates[i]) {
            return false;
        }
    }

    return stages.size() == coordinates.size();
}

} // namespace

void CheckModelDrawnBatches() {
    const std::array<ModelFileMaterial, 4> materials = { { { 0, M2BLEND_OPAQUE }, { 0, M2BLEND_ADD }, { 0, M2BLEND_OPAQUE }, { 0, M2BLEND_ALPHA } } };
    const uint8_t setAndSphere[] = { 0, SPHERE };

    // A surface, a sphere map added to it, and the surface of another section with the same material and an opacity of its own.
    const MadeBatch layers[] = { { 0, 0, 0x0000, 4, { 0 } }, { 0, 0, 0x0000, 5, { 0 } }, { 1, 1, 0x0090, 4, { SPHERE } } };
    const MadeSkin layered(materials, layers);
    const ModelDrawnBatches one = FindDrawnBatches(layered.model, layered.skin);
    Expect(one.batches.size() == 2 && HasStages(one, 0, 0x8002, 4, setAndSphere), "a surface and the sphere map over it are drawn as one");
    Expect(HasStages(one, 1, 0x8002, 5, setAndSphere), "one that follows has its own opacity on both textures");

    // The sphere map is in a batch of the second layer: the first one stands for all, whatever sets its textures had.
    const MadeBatch spheres[] = { { 0, 0, 0x0001, 4, { 0, 1 } }, { 2, 1, 0x000E, 4, { 0, SPHERE } }, { 3, 2, 0x0010, 4, { 0 } } };
    const MadeSkin sphere(materials, spheres);
    const ModelDrawnBatches two = FindDrawnBatches(sphere.model, sphere.skin);
    Expect(HasStages(two, 0, 0x8001, 4, setAndSphere), "a batch that takes the effect of a sphere map has its coordinates");

    const ModelBatch& surface = one.batches[0].batch;
    ModelBatch decal = surface;
    decal.flags |= ModelBatch::F_PROJECTED_DECAL;
    const std::array<ModelSection, 1> sections = {};
    Expect(CanBeJoined(one, surface, surface, sections) && !CanBeJoined(one, decal, surface, sections) && !CanBeJoined(one, surface, decal, sections) && !CanBeJoined(one, decal, decal, sections),
        "batches that are alike are joined, but for the sheets that are laid on the ground");
}
