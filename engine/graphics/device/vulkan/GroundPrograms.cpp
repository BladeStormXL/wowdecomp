#include "engine/graphics/device/vulkan/GroundPrograms.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <Shaders/GroundPs.h>
#include <Shaders/GroundVs.h>

namespace GxVk {

bool GroundChunkValues::Moves() const {
    const auto moves = [](float value) { return value != 0.0f; };
    return std::any_of(this->movementX.begin(), this->movementX.end(), moves) || std::any_of(this->movementY.begin(), this->movementY.end(), moves);
}

float GroundShift(float movement, double seconds) {
    const double shift = movement * seconds;
    return static_cast<float>(shift - std::floor(shift));
}

namespace {

// What the ground gives has to fit the programs of others as it is: one run of slots, one record, one set, one kind of vertex.
static_assert(ModernPrograms::GROUND_WEIGHTS_SLOT == GXVK_GROUND_WEIGHTS_SLOT && ModernPrograms::GROUND_COLOURS_SLOT == GXVK_GROUND_COLORS_SLOT
    && ModernPrograms::GROUND_HEIGHTS_SLOT == GXVK_GROUND_HEIGHTS_SLOT && ModernPrograms::GROUND_SECOND_SET_SLOT == GXVK_GROUND_SECOND_SET_SLOT);
static_assert(ModernPrograms::GROUND_SLOTS_UP_TO_4_LAYERS == GXVK_GROUND_SLOTS_FEW_LAYERS && ModernPrograms::GROUND_SLOTS_UP_TO_8_LAYERS == GXVK_GROUND_SLOTS_MANY_LAYERS);
static_assert(GROUND_MAX_LAYERS == GXVK_GROUND_LAYERS && ModernPrograms::GROUND_CHUNK_SIDE == GXVK_GROUND_CHUNK_SIDE);
static_assert(ModernPrograms::RECORDS_SET == GXVK_RECORDS_SET && ModernPrograms::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING
    && ModernPrograms::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
static_assert(ModernPrograms::RECORD_BYTES == GXVK_RECORD_BYTES && ModernPrograms::RECORD_BLOCK_ADDRESSES == GXVK_RECORD_BLOCKS
    && ModernPrograms::RECORD_IMAGES == GXVK_RECORD_IMAGES && ModernPrograms::RECORD_SAMPLERS == GXVK_RECORD_SAMPLERS);
static_assert(ModernPrograms::RECORD_NUMBER_PUSH_OFFSET == offsetof(GroundPush, firstRecord));

template<typename Block>
void Copy(const Block& block, std::span<uint8_t> to) {
    memcpy(to.data(), &block, std::min(sizeof(Block), to.size()));
}

class OwnPrograms final : public GroundPrograms {
    public:
    Sizes BlockSizes() const override {
        return { sizeof(GroundViewGpu), sizeof(GroundLayersGpu), sizeof(GroundPlacementGpu), offsetof(GroundPlacementGpu, corner), false };
    }

    Found Find(Pipelines& pipelines, const GroundKind& kind) override {
        static_assert(static_cast<uint32_t>(GroundMix::Over) == GXVK_GROUND_MIX_OVER && static_cast<uint32_t>(GroundMix::Weights) == GXVK_GROUND_MIX_WEIGHTS
            && static_cast<uint32_t>(GroundMix::Heights) == GXVK_GROUND_MIX_HEIGHTS);
        uint32_t constants[GXVK_GROUND_CONSTANTS] = {};
        constants[GXVK_GROUND_CONSTANT_LAYERS] = kind.manyLayers ? GXVK_GROUND_LAYERS : GXVK_GROUND_LAYERS_PER_SET;
        constants[GXVK_GROUND_CONSTANT_MIX] = static_cast<uint32_t>(kind.mix);
        const Program* const vertex = pipelines.GetProgram(Shaders::GroundVs, sizeof(Shaders::GroundVs), "GroundVs", nullptr, 0);
        const Program* const pixel = pipelines.GetProgram(Shaders::GroundPs, sizeof(Shaders::GroundPs), "GroundPs", constants, GXVK_GROUND_CONSTANTS);
        return { vertex && pixel ? Found::State::Ready : Found::State::Never, vertex, pixel };
    }

    void FillView(const GroundFrame& frame, std::span<uint8_t> to) const override {
        Copy(GroundViewGpu{ { -frame.scene.x, -frame.scene.y, -frame.scene.z }, frame.light }, to);
    }

    void FillLayers(const GroundFrame&, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        GroundLayersGpu block = {};

        for (uint32_t i = 0; i < GROUND_MAX_LAYERS; i++) {
            const uint32_t set = i / GXVK_GROUND_LAYERS_PER_SET;
            const uint32_t place = i % GXVK_GROUND_LAYERS_PER_SET;
            block.repeats[set][place] = chunk.repeats[i];
            block.heightScale[set][place] = chunk.heightScale[i];
            block.heightOffset[set][place] = chunk.heightOffset[i];
        }

        block.layers = chunk.layers;
        block.overbright = chunk.overbright;
        block.bakedShadow = chunk.bakedShadow;
        Copy(block, to);
    }

    void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        GroundPlacementGpu block = {};
        const std::array<float, 4> corner = this->CornerRow(frame.origin, chunk);
        std::copy(corner.begin(), corner.end(), block.corner);

        for (uint32_t i = 0; i < GROUND_MAX_LAYERS; i++) {
            // A picture that repeats a part of a time over a chunk goes on in the next one.
            const auto start = [&chunk, i](uint32_t line) { return std::fmod(static_cast<float>(line) * chunk.repeats[i], 1.0f); };
            block.shifts[i / 2][i % 2 * 2] = start(chunk.column) + GroundShift(chunk.movementY[i], frame.view.time);
            block.shifts[i / 2][i % 2 * 2 + 1] = start(chunk.row) + GroundShift(chunk.movementX[i], frame.view.time);
        }

        Copy(block, to);
    }

    std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const override {
        return { chunk.cornerX - origin.x, chunk.cornerY - origin.y, chunk.middleZ - origin.z, 0.0f };
    }

    void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        GroundRecordGpu record = {};
        record.view.address = blocks.view;
        record.layers.address = blocks.layers;
        record.placement.address = blocks.placement;
        record.images[0] = chunk.pictures;
        record.samplers[0] = frame.layerSampler;
        record.samplers[1] = frame.clampSampler;
        Copy(record, to);
    }

    void FillVertexRecord(const GroundFrame&, const GroundChunkValues&, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        GroundRecordGpu record = {};
        record.view.address = blocks.view;
        record.layers.address = blocks.layers;
        record.placement.address = blocks.placement;
        Copy(record, to);
    }
};

} // namespace

std::unique_ptr<GroundPrograms> MakeOwnGroundPrograms() {
    return std::make_unique<OwnPrograms>();
}

} // namespace GxVk
