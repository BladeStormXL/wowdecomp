#include "engine/graphics/device/vulkan/PlayerGroundPrograms.h"
#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/vulkan/ProgramNeeds.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

/// The parts of a block of the view, each of them a block of its own for the programs.
constexpr uint32_t PART_ALIGNMENT = 64;

constexpr uint32_t After(uint32_t offset, size_t bytes) {
    return (offset + static_cast<uint32_t>(bytes) + PART_ALIGNMENT - 1) & ~(PART_ALIGNMENT - 1);
}

/// Zeros, for the registers no program of the ground reads.
constexpr uint32_t UNREAD_BYTES = 256;
constexpr uint32_t UNREAD = 0;
constexpr uint32_t FOG_CHOICE = After(UNREAD, UNREAD_BYTES);
constexpr uint32_t SCENE = After(FOG_CHOICE, Modern::GROUND_FOG_CHOICE_BYTES);
constexpr uint32_t EXTRA_LIGHT = After(SCENE, Modern::GROUND_SCENE_BYTES);
constexpr uint32_t LIGHT = After(EXTRA_LIGHT, Modern::GROUND_EXTRA_LIGHT_BYTES);
/// For the chunks without colours, then for those with them.
constexpr uint32_t PLACE_PLAIN = After(LIGHT, Modern::GROUND_LIGHT_BYTES);
constexpr uint32_t PLACE_COLORED = After(PLACE_PLAIN, Modern::GROUND_VERTEX_PLACE_BYTES);
constexpr uint32_t PROJECTION = After(PLACE_COLORED, Modern::GROUND_VERTEX_PLACE_BYTES);
constexpr uint32_t VIEW_BYTES = After(PROJECTION, Modern::GROUND_PROJECTION_BYTES);

// GroundPrograms::Sizes asks for multiples of 16, and one row for the corner.
static_assert(Modern::GROUND_LAYERS_BYTES % 16 == 0 && Modern::GROUND_PLACEMENT_BYTES % 16 == 0 && VIEW_BYTES % 16 == 0);
static_assert(Modern::GROUND_PLACEMENT_ORIGIN_BYTES == sizeof(std::array<float, 4>) && Modern::GROUND_PLACEMENT_ORIGIN_OFFSET % 16 == 0);
static_assert(Modern::GROUND_PLACEMENT_ORIGIN_OFFSET + Modern::GROUND_PLACEMENT_ORIGIN_BYTES <= Modern::GROUND_PLACEMENT_BYTES);
// The places of the shared arrays (Tables.hlsli has the same), and what the vertices hold.
static_assert(Modern::SHARED_SET == 0 && Modern::IMAGES_BINDING == 0 && Modern::SAMPLERS_BINDING == 1);
static_assert(GXVK_GROUND_POSITION == 0 && GXVK_GROUND_NORMAL == 1 && GXVK_GROUND_COLOR == 2);
static_assert(Modern::RECORD_NUMBER_LOCATION == 0);

Modern::GroundVector3 ToVector(const C3Vector& vector) {
    return { vector.x, vector.y, vector.z };
}

/// Up is the other way in the clip space of this device.
Modern::GroundMatrix TurnOver(Modern::GroundMatrix viewToClip) {
    for (uint32_t row = 0; row < 4; row++) {
        viewToClip.m[row * 4 + 1] = -viewToClip.m[row * 4 + 1];
    }

    return viewToClip;
}

Modern::GroundFrame ToModern(const GroundFrame& frame) {
    const auto screen = [&frame](GroundScreenPicture picture) { return frame.screenPictures[static_cast<uint32_t>(picture)]; };
    Modern::GroundFrame modern;
    modern.groundToView = frame.groundToView;
    modern.viewToClip = TurnOver(frame.view.camera.viewToClip);
    modern.previousGroundToView = frame.lastGroundToView;
    modern.previousViewToClip = TurnOver(frame.view.lastCamera.viewToClip);
    modern.width = frame.view.width;
    modern.height = frame.view.height;
    modern.origin = ToVector(frame.origin);
    modern.light = frame.view.placeLight;
    modern.fogs = frame.view.fogs;
    modern.shadowMask = screen(GroundScreenPicture::ShadowMask);
    modern.light0 = screen(GroundScreenPicture::Light0);
    modern.light1 = screen(GroundScreenPicture::Light1);
    modern.reflection = screen(GroundScreenPicture::Reflection);
    modern.fogGrid = screen(GroundScreenPicture::FogGrid);
    modern.layerSampler = frame.layerSampler;
    modern.clampSampler = frame.clampSampler;
    return modern;
}

Modern::GroundChunk ToModern(const GroundChunkValues& chunk, double seconds) {
    // A picture that repeats a part of a time over a chunk goes on in the next one.
    const auto start = [](uint32_t line, float repeats) { return std::fmod(static_cast<float>(line) * repeats, 1.0f); };
    Modern::GroundChunk modern;
    modern.corner = { chunk.cornerX, chunk.cornerY, 0.0f };
    modern.layers = chunk.layers;
    modern.vertexColours = chunk.vertexColors;
    modern.bakedShadow = chunk.bakedShadow;
    modern.bakedShadowSlot = chunk.pictures + Modern::GROUND_WEIGHTS_SLOT;
    modern.repeats = chunk.repeats;
    modern.heightScale = chunk.heightScale;
    modern.heightOffset = chunk.heightOffset;
    modern.pictures = chunk.pictures;

    for (uint32_t i = 0; i < chunk.layers; i++) {
        modern.shift[i].x = start(chunk.row, chunk.repeats[i]) + GroundShift(chunk.movementX[i], seconds);
        modern.shift[i].y = start(chunk.column, chunk.repeats[i]) + GroundShift(chunk.movementY[i], seconds);
    }

    return modern;
}

class PlayerPrograms final : public GroundPrograms {
    public:
    explicit PlayerPrograms(std::shared_ptr<TranslatedPrograms> programs) : m_programs(std::move(programs)) {}

    Sizes BlockSizes() const override {
        return { VIEW_BYTES, Modern::GROUND_LAYERS_BYTES, Modern::GROUND_PLACEMENT_BYTES, Modern::GROUND_PLACEMENT_ORIGIN_OFFSET };
    }

    Found Find(Pipelines& pipelines, const GroundKind& kind) override {
        // Never the programs of a pass before the colours, or of one that writes motion: their blocks are not filled.
        Modern::GroundKind wanted;
        wanted.layers = kind.manyLayers ? GXVK_GROUND_LAYERS : GXVK_GROUND_LAYERS_PER_SET;
        wanted.mix = kind.mix;
        wanted.reflects = kind.reflects;
        Modern::GroundPrograms chosen;

        if (Modern::ChooseGroundPrograms(wanted, chosen) != Modern::GroundChoice::Chosen) {
            return {};
        }

        // Both are asked for before one of them is waited for.
        const auto vertex = this->m_programs->Find(chosen.vertex);
        const auto pixel = this->m_programs->Find(chosen.pixel);

        if ((vertex && !HasNeeds(pipelines.GetFeatures(), *vertex)) || (pixel && !HasNeeds(pipelines.GetFeatures(), *pixel))) {
            return {};
        }

        if (!vertex || !pixel) {
            return { Found::State::Later };
        }

        const Program* const vertexProgram = pipelines.GetProgram(vertex->data(), vertex->size_bytes(), "main", nullptr, 0);
        const Program* const pixelProgram = pipelines.GetProgram(pixel->data(), pixel->size_bytes(), "main", nullptr, 0);
        return { vertexProgram && pixelProgram ? Found::State::Ready : Found::State::Never, vertexProgram, pixelProgram };
    }

    void FillView(const GroundFrame& frame, std::span<uint8_t> to) const override {
        const Modern::GroundFrame modern = ToModern(frame);
        const std::span<std::byte> bytes = std::as_writable_bytes(to);
        std::fill_n(bytes.begin() + UNREAD, UNREAD_BYTES, std::byte(0));
        Modern::FillGroundFogChoice(modern, bytes.subspan(FOG_CHOICE, Modern::GROUND_FOG_CHOICE_BYTES));
        Modern::FillGroundScene(modern, bytes.subspan(SCENE, Modern::GROUND_SCENE_BYTES));
        Modern::FillGroundExtraLight(modern, bytes.subspan(EXTRA_LIGHT, Modern::GROUND_EXTRA_LIGHT_BYTES));
        Modern::FillGroundLight(modern, bytes.subspan(LIGHT, Modern::GROUND_LIGHT_BYTES));
        Modern::FillGroundVertexPlace(modern, false, bytes.subspan(PLACE_PLAIN, Modern::GROUND_VERTEX_PLACE_BYTES));
        Modern::FillGroundVertexPlace(modern, true, bytes.subspan(PLACE_COLORED, Modern::GROUND_VERTEX_PLACE_BYTES));
        Modern::FillGroundProjection(modern, bytes.subspan(PROJECTION, Modern::GROUND_PROJECTION_BYTES));
    }

    /**
     * The block holds the size of the target, by which a pixel finds its place in the pictures of the screen. A second view of
     * another size in the same submission has the size of the first. A smaller one reads its pictures where GroundLighting drew them; a
     * larger one reads past their edges, so the largest has to be the first.
     */
    void FillLayers(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        Modern::FillGroundLayers(ToModern(frame), ToModern(chunk, frame.view.time), std::as_writable_bytes(to));
    }

    void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        Modern::FillGroundPlacement(ToModern(frame), ToModern(chunk, frame.view.time), std::as_writable_bytes(to));
    }

    std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const override {
        std::array<float, 4> row = {};
        Modern::FillGroundPlacementOrigin(ToVector(origin), { chunk.cornerX, chunk.cornerY, 0.0f }, std::as_writable_bytes(std::span(row)));
        return row;
    }

    void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        Modern::GroundPixelBlocks addresses;
        addresses.layers = blocks.layers;
        addresses.placement = blocks.placement;
        addresses.fogChoice = blocks.view + FOG_CHOICE;
        addresses.scene = blocks.view + SCENE;
        addresses.extraLight = blocks.view + EXTRA_LIGHT;
        addresses.light = blocks.view + LIGHT;
        addresses.unread = blocks.view + UNREAD;
        Modern::FillGroundPixelRecord(ToModern(frame), ToModern(chunk, frame.view.time), addresses, std::as_writable_bytes(to));
    }

    void FillVertexRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        Modern::GroundVertexBlocks addresses;
        addresses.place = blocks.view + (chunk.vertexColors ? PLACE_COLORED : PLACE_PLAIN);
        addresses.projection = blocks.view + PROJECTION;
        addresses.unread = blocks.view + UNREAD;
        Modern::FillGroundVertexRecord(ToModern(frame), addresses, std::as_writable_bytes(to));
    }

    private:
    std::shared_ptr<TranslatedPrograms> m_programs;
};

} // namespace

std::shared_ptr<GroundPrograms> MakePlayerGroundPrograms(std::shared_ptr<TranslatedPrograms> programs) {
    return std::make_shared<PlayerPrograms>(std::move(programs));
}

} // namespace GxVk
