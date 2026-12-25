#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "engine/graphics/device/FileParticleRenderer.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

class CGxDeviceVulkan;

/**
 * Draws the particles of the newer models in the passes of the Vulkan device, between its other draws, with the particle
 * programs of the player's files.
 *
 * What stays from a submission to the next is the pipelines. Vertices, blocks and records are written again in each. The frame,
 * its light, its lamps and the maps of the sun are those the buildings wrote (Buildings::Scene).
 */
class FileParticleRendererVulkan final : public FileParticleRenderer {
    public:
    /// Submissions after which programs that are missing are asked for again.
    static constexpr uint64_t ASK_EVERY = 600;

    explicit FileParticleRendererVulkan(CGxDeviceVulkan& device);
    ~FileParticleRendererVulkan();

    void Create();
    /// The card is done with everything.
    void Destroy();
    /// Once a frame: gives back the memory nothing was drawn with for a while.
    void Update();

    bool HasPrograms() override;
    State Find(const FileParticleDraw& draw) override;
    uint32_t Prepare(const FileParticleView& view) override;
    bool CanDraw(uint32_t draw) const override;
    void Begin() override { this->m_begins = true; }
    void Draw(uint32_t draw) override;
    FileParticleCounts Counts() const override { return this->m_counts; }
    bool HoldsMemory() const override;

    private:
    /// What an emitter is drawn with: by its count of textures, its blend, its edge and the targets.
    struct Choice {
        uint64_t key = 0;
        State state = State::Loading;
        bool isAsked = false;
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint64_t askedIn = 0;
    };

    struct Pair {
        ModernPrograms::ProgramPair names;
        GxVk::FoundPrograms found = { GxVk::FoundPrograms::State::Later };
    };

    struct Drawn {
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint32_t record = 0;
        uint32_t firstVertex = 0;
        uint32_t vertexCount = 0;
        bool writesDepth = false;
    };

    struct Set {
        VkBuffer pixelRecords = VK_NULL_HANDLE;
        VkBuffer vertexRecords = VK_NULL_HANDLE;
        VkBuffer lamps = VK_NULL_HANDLE;
        VkBufferView lampCells = VK_NULL_HANDLE;
        uint64_t memory = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
        uint64_t usedIn = 0;
    };

    /**
     * What draws an emitter as things are now, its pictures counted.
     *
     * @param pipeline  written when it is ready
     */
    State FindPipeline(const FileParticleDraw& draw, const GxVk::TargetFormats& targets, bool hasViewDepth, VkPipeline& pipeline);
    Choice FindChoice(const FileParticleDraw& draw, const GxVk::TargetFormats& targets, bool isSoft);
    VkDescriptorSet FindSet(const GxVk::SceneOfPicture& scene);
    /// Room in the memory of the submission. @return nothing without room
    std::span<std::byte> Allocate(GxVk::Buffer& buffer, VkDeviceSize& used, VkBufferUsageFlags usage, const char* name, size_t bytes, VkDeviceSize* offset);
    void ReleaseMemory();

    CGxDeviceVulkan& m_device;
    bool m_created = false;
    /// Those of the particles alone, so that they do not wait for the others.
    GxVk::GroundPipelines m_maker;
    std::vector<Pair> m_pairs;
    std::vector<Choice> m_choices;
    std::vector<GxVk::TargetFormats> m_targetsSeen;
    bool m_hasNone = false;
    uint64_t m_askedIn = 0;
    /// The log has its line.
    bool m_said = false;

    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<Set> m_sets;
    GxVk::CardArray m_pixelRecords;
    GxVk::CardArray m_vertexRecords;
    /// The blocks and the vertices of a submission, one after the other.
    GxVk::Buffer m_blocks;
    VkDeviceSize m_blocksUsed = 0;
    GxVk::Buffer m_vertices;
    VkDeviceSize m_verticesUsed = 0;

    // Of the last Prepare.
    uint64_t m_submission = 0;
    uint32_t m_nextRecord = 1;
    bool m_waited = false;
    bool m_isUsed = false;
    std::optional<std::chrono::steady_clock::time_point> m_unusedSince;
    GxVk::TargetFormats m_targets;
    ModernPrograms::SceneFrame m_frame;
    ModernPrograms::ModelQuality m_quality;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    std::vector<Drawn> m_drawn;
    FileParticleCounts m_counts;
    bool m_begins = true;
    VkPipeline m_bound = VK_NULL_HANDLE;
};
