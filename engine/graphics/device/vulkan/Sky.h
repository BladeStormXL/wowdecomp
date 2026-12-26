#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "engine/graphics/device/SkyRenderer.h"
#include "engine/graphics/device/vulkan/DitherPicture.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

/** What a view gives its sky. */
struct SkyPass {
    const SkyPicture& picture;
    /// Turned for this device.
    ModernPrograms::SkyView view;
    /// Slots: of a picture for each planet and of that of the clouds, 0 for one that is not there.
    std::array<uint32_t, ModernPrograms::MAX_SKY_PLANETS> planets = {};
    uint32_t clouds = 0;
};

/**
 * Draws the meshes of the sky with the programs of the player's files (modern-programs/Sky.h).
 *
 * The places and the indices are kept. What a view gives, the blocks, the colours and the squares of the planets, is some kilobytes that the card
 * reads where they are written; only the records are copied, to a buffer that has room for several views in a submission.
 *
 * On the main thread. Nothing waits: a step whose programs are on their way or missing makes Prepare say no.
 */
class Sky {
    public:
    Sky() = default;
    ~Sky() { this->Destroy(); }
    Sky(const Sky&) = delete;
    Sky& operator=(const Sky&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();

    /// Whether the programs of the dome are ready. It asks for them.
    bool HasPrograms();
    bool Prepare(const SkyPass& pass, const TargetFormats& targets);
    /// Whether a step of the last Prepare can be drawn, in the submission it was called in.
    bool CanDraw(uint32_t step) const;
    /// The dynamic states are the caller's: triangles from both sides, and no write of the depth.
    void Draw(VkCommandBuffer commands, uint32_t step);

    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const { return this->m_maker.Waiting(); }

    private:
    /// Every program that is asked for has a pipeline for each kind of target it was drawn into.
    struct Made {
        ModernPrograms::ProgramPair names;
        ModernPrograms::SkyPart part = ModernPrograms::SkyPart::Dome;
        TargetFormats targets;
        FoundPrograms found = { FoundPrograms::State::Later };
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    /// A mesh in the kept buffer.
    struct Mesh {
        VkDeviceSize places = 0;
        VkDeviceSize indices = 0;
        uint32_t vertexCount = 0;
        uint32_t indexCount = 0;
    };

    struct Drawn {
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint32_t record = 0;
        uint32_t indexCount = 0;
        VkDeviceSize indices = 0;
        uint32_t streamCount = 0;
        std::array<VkBuffer, 2> buffers = {};
        std::array<VkDeviceSize, 2> offsets = {};
        std::array<VkDeviceSize, 2> strides = {};
    };

    VkPipeline FindPipeline(const ModernPrograms::SkyStep& step, const TargetFormats& targets);
    bool MakeMeshes(const SkyMeshes& meshes);
    bool MakeRecords();
    bool FillStep(const SkyPass& pass, const ModernPrograms::SkyStep& step, const ModernPrograms::SkySlots& slots, const ModernPrograms::SkyBlocks& blocks, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord, Drawn& drawn);
    void WaitOnce();

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    /// Its own thread, so that the sky does not wait for what the world asks for.
    GroundPipelines m_maker;
    std::vector<Made> m_made;
    /// Those of the dome, for HasPrograms.
    FoundPrograms m_domePrograms = { FoundPrograms::State::Later };

    /// The places, then the indices, of all meshes, and what they were made with.
    Buffer m_kept;
    ModernPrograms::SkyShape m_shape;
    std::array<float, ModernPrograms::SKY_DOME_HEIGHTS> m_domeHeights = {};
    std::vector<float> m_cloudHeights;
    Mesh m_dome;
    Mesh m_band;
    Mesh m_clouds;
    Mesh m_planet;

    /// Those of the pixel stage, then those of the vertex stage.
    Buffer m_records;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    DitherPicture m_pattern;
    uint32_t m_repeatSampler = 0;
    uint32_t m_clampSampler = 0;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    uint32_t m_nextRecord = 0;
    bool m_waited = false;
    std::array<Drawn, ModernPrograms::MAX_SKY_STEPS> m_drawn;
};

} // namespace GxVk
