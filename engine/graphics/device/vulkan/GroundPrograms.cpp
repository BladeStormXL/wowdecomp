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

template<typename Block>
void Copy(const Block& block, std::span<uint8_t> to) {
    memcpy(to.data(), &block, std::min(sizeof(Block), to.size()));
}

class OwnPrograms final : public GroundPrograms {
    public:
    Sizes BlockSizes() const override {
        return { sizeof(GroundViewGpu), sizeof(GroundLayersGpu), sizeof(GroundPlacementGpu), offsetof(GroundPlacementGpu, corner) };
    }

    Pair Find(Pipelines& pipelines, const GroundKind& kind) const override {
        static_assert(static_cast<uint32_t>(GroundMix::Over) == GXVK_GROUND_MIX_OVER && static_cast<uint32_t>(GroundMix::Weights) == GXVK_GROUND_MIX_WEIGHTS
            && static_cast<uint32_t>(GroundMix::Heights) == GXVK_GROUND_MIX_HEIGHTS);
        uint32_t constants[GXVK_GROUND_CONSTANTS] = {};
        constants[GXVK_GROUND_CONSTANT_LAYERS] = kind.manyLayers ? GXVK_GROUND_LAYERS : GXVK_GROUND_LAYERS_PER_SET;
        constants[GXVK_GROUND_CONSTANT_MIX] = static_cast<uint32_t>(kind.mix);
        return { pipelines.GetProgram(Shaders::GroundVs, sizeof(Shaders::GroundVs), "GroundVs", nullptr, 0),
            pipelines.GetProgram(Shaders::GroundPs, sizeof(Shaders::GroundPs), "GroundPs", constants, GXVK_GROUND_CONSTANTS) };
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
        return { chunk.cornerX - origin.x, chunk.cornerY - origin.y, 0.0f, 0.0f };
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
