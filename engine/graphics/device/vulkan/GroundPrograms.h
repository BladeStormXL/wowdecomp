#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include "engine/graphics/device/GroundRenderer.h"
#include "engine/graphics/device/vulkan/Pipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

/** What chooses the programs of a chunk. */
struct GroundKind {
    static constexpr uint32_t COUNT = 24;

    /// More than GXVK_GROUND_LAYERS_PER_SET: its pictures take the longer run.
    bool manyLayers = false;
    GroundMix mix = GroundMix::Heights;
    /// One of its layers reflects what is around.
    bool reflects = false;
    /// One of its layers is overbright, and has to show as such (GroundChunk::showsOverbright).
    bool overbright = false;

    uint32_t Number() const { return (this->overbright ? 12 : 0) + (this->reflects ? 6 : 0) + (this->manyLayers ? 3 : 0) + static_cast<uint32_t>(this->mix); }
};

/** The pictures all of the screen shares. Each has one slot as long as the device lives, whatever image is behind it. */
enum class GroundScreenPicture : uint32_t {
    /// White without one. From GroundLighting: in red the share of the sun the shadow maps leave, in green that of the ambient light.
    ShadowMask,
    /// Black without one, as the next two. From GroundLighting too: the linear light of the lamps.
    Light0,
    Light1,
    Reflection,
    /// All zeros without one.
    FogGrid,
};

constexpr uint32_t GROUND_SCREEN_PICTURES = 5;

/** What a view gives to the blocks and to the records. It holds during the call alone. */
struct GroundFrame {
    GroundView view;
    /// Of the ground: what all vertices are relative to, a corner of the grid of the map near the camera. Its height is 0.
    C3Vector origin = { 0.0f, 0.0f, 0.0f };
    /// The camera, and GroundView::origin, both relative to the origin of the ground. A matrix is to be made from these, never from
    /// places of the map: a float has two thousandths of a yard at the border of it, and pixels of the ground would change.
    C3Vector eye = { 0.0f, 0.0f, 0.0f };
    C3Vector scene = { 0.0f, 0.0f, 0.0f };
    /// From the vertices to the view, made from `eye` and the turn of the camera. The second one is that of the last picture, for the
    /// vertices of this one: from the origin of now, wherever that was then.
    GroundMatrix groundToView;
    GroundMatrix lastGroundToView;
    /// GroundView::light as the programs know it.
    uint32_t light = 0;
    /// Slots.
    uint32_t layerSampler = 0;
    uint32_t clampSampler = 0;
    std::array<uint32_t, GROUND_SCREEN_PICTURES> screenPictures = {};
};

/** What is kept of a chunk for its blocks and its record. */
struct GroundChunkValues {
    /// In the world, the north west one.
    float cornerX = 0.0f;
    float cornerY = 0.0f;
    /// Half way between its lowest and its highest place.
    float middleZ = 0.0f;
    uint32_t row = 0;
    uint32_t column = 0;
    GroundKind kind;
    uint32_t layers = 0;
    bool vertexColors = false;
    bool bakedShadow = false;
    /// A bit a layer.
    uint32_t reflects = 0;
    uint32_t overbright = 0;
    std::array<float, GROUND_MAX_LAYERS> repeats = {};
    std::array<float, GROUND_MAX_LAYERS> heightScale = {};
    std::array<float, GROUND_MAX_LAYERS> heightOffset = {};
    std::array<float, GROUND_MAX_LAYERS> movementX = {};
    std::array<float, GROUND_MAX_LAYERS> movementY = {};
    /// The first slot of its pictures (GXVK_GROUND_WEIGHTS_SLOT...). The baked shadow is the alpha of that one.
    uint32_t pictures = 0;

    bool Moves() const;
};

/** Where the blocks of a chunk are, as the card knows them. The one of the view is the same for all chunks. */
struct GroundAddresses {
    VkDeviceAddress view = 0;
    VkDeviceAddress layers = 0;
    VkDeviceAddress placement = 0;
};

/**
 * Programs that draw the ground, and how what they read is written: the vertices, the records and the pictures are the same for all of
 * them (GroundRecords.h), the blocks are their own business.
 *
 * Every function that fills writes the whole of `to`, in one go from its start: it is memory the card reads, slow to read back.
 */
class GroundPrograms {
    public:
    struct Sizes {
        /// Of the blocks: that of the view may hold several one after the other. Multiples of 16.
        uint32_t view = 0;
        uint32_t layers = 0;
        uint32_t placement = 0;
        /// Of the row of 16 bytes in the placement that has the corner of the chunk relative to the origin: when that moves nothing
        /// else is written again.
        uint32_t cornerRow = 0;
        /// The block of the layers holds the size of the target: with another size it is written again.
        bool sizeInLayers = true;
    };

    using Found = FoundPrograms;

    virtual ~GroundPrograms() = default;

    virtual Sizes BlockSizes() const = 0;
    /**
     * The programs of a kind, on the main thread. It never waits: the first call has them made ready.
     */
    virtual Found Find(Pipelines& pipelines, const GroundKind& kind) = 0;
    /**
     * The programs that write the depth and the normals of every chunk before the colours, into the two targets of the prepass: they read the
     * records and the blocks of the colours. The same way as Find. Never, for programs that have none.
     */
    virtual Found FindPrepass(Pipelines& pipelines) { return {}; }

    virtual void FillView(const GroundFrame& frame, std::span<uint8_t> to) const = 0;
    /// It may depend on the size of the target, with Sizes::sizeInLayers, and on nothing else of the frame. That size is the one of the first
    /// view of the submission.
    virtual void FillLayers(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const = 0;
    virtual void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const = 0;
    /// The row at Sizes::cornerRow alone.
    virtual std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const = 0;
    /// Records depend on the slots of the frame alone, which never change, and on the chunk.
    virtual void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const = 0;
    virtual void FillVertexRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const = 0;
};

/// Our own (Ground.hlsl): they draw every kind, and are always ready.
std::unique_ptr<GroundPrograms> MakeOwnGroundPrograms();

/// How far a layer has moved after a time, in repeats, from 0 to 1: a picture is the same after a whole one.
float GroundShift(float movement, double seconds);

} // namespace GxVk
