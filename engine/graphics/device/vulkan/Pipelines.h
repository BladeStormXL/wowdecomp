#pragma once

#include <string>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/vulkan/Bindless.h"

namespace GxVk {

/**
 * A program the pipelines are made of, kept by Pipelines until the end: a pointer to it is its identity.
 */
struct Program {
    /// Small and unique: what a pipeline's key holds.
    uint32_t id = 0;
    VkShaderModule module = VK_NULL_HANDLE;
    std::string entry;
    /// Specialization constants 0 to n - 1.
    std::vector<uint32_t> constants;
    /// The hash of the SPIR-V, the entry and the constants: stable from one run to the next.
    uint64_t hash = 0;
    /// A vertex program: the input locations it reads, one bit each.
    uint32_t inputs = 0;
    /// Those it reads as signed, then as unsigned integers.
    uint32_t integerInputs[2] = {};
};

struct VertexAttribute {
    uint8_t location;
    uint8_t binding;
    uint16_t offset;
    VkFormat format;

    bool operator==(const VertexAttribute&) const = default;
};

/**
 * What a graphics pipeline is made for. Everything else is dynamic: viewport and scissor, cull mode, topology
 * within its class, depth test, write and compare, depth bias and its enable, blend constants, and the vertex strides
 * (vkCmdBindVertexBuffers2). A draw has to set every one of them on its command buffer. There is no stencil: a
 * depth format that has one is attached for its depth alone.
 */
struct PipelineDesc {
    const Program* vertex = nullptr;
    /// Null: depth only.
    const Program* pixel = nullptr;
    /// The programs read arrays of records: the pipeline has Bindless::RecordsLayout, not Layout.
    bool records = false;
    /// Bindings 0 to 7. A location the program reads and that is not here reads zeros; one it does not read is ignored.
    uint32_t attributeCount = 0;
    VertexAttribute attributes[16] = {};
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    /// With several samples, a triangle covers all of a pixel's or none: the edges are not smoothed.
    bool wholePixels = false;
    /// VK_FORMAT_UNDEFINED: no such target.
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    bool blend = false;
    VkBlendFactor source = VK_BLEND_FACTOR_ONE;
    VkBlendFactor destination = VK_BLEND_FACTOR_ZERO;
    VkColorComponentFlags writeMask = 0xF;
};

/**
 * Finds the locations a vertex entry point reads, one bit each. An input is a scalar, a vector, or an array of
 * them that takes one location for each element.
 *
 * A damaged module gives some answer: nothing is read or taken beyond it.
 *
 * @param integers  the locations read as signed (first) and unsigned (second) integers
 */
uint32_t VertexInputs(const uint32_t* spirv, size_t words, const char* entry, uint32_t integers[2]);

/**
 * The graphics pipelines, one for each description, created the first time a draw asks and kept in a cache on disk.
 */
class Pipelines {
    public:
    bool Create(Context& context, Bindless& bindless, const char* cacheFile);
    /// Writes the cache to its file, then destroys everything.
    void Destroy();

    /**
     * The program of a SPIR-V module, an entry point and its specialization constants: the same one for the same words.
     *
     * @return null when the driver refuses the module
     */
    const Program* GetProgram(const uint32_t* spirv, size_t bytes, const char* entry, const uint32_t* constants, uint32_t constantCount);

    /**
     * The pipeline of a description. Asking again for the last one is one comparison.
     *
     * @return null when the driver refuses it: written once to the graphics log, the draw is skipped
     */
    VkPipeline Get(const PipelineDesc& desc);

    /// A pipeline that was made on another thread: Make, then Add on the main thread.
    struct Made {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkResult result = VK_SUCCESS;
        double milliseconds = 0.0;
    };

    /**
     * Makes the pipeline of a description, from any thread. The programs come from the main thread.
     */
    Made Make(const PipelineDesc& desc) const;
    /**
     * Keeps what Make made, for the next Get of its description.
     */
    void Add(const PipelineDesc& desc, const Made& made);
    /// Get has no pipeline to make for this description.
    bool Has(const PipelineDesc& desc) const;

    VkPipeline GetCompute(const Program* program);
    /// As Make and Add, for a compute program.
    Made MakeCompute(const Program* program) const;
    void AddCompute(const Program* program, const Made& made);

    /// Whether a description may take VK_BLEND_FACTOR_SRC1_COLOR and those like it.
    bool HasDualSourceBlend() const { return this->m_context->m_features.dualSourceBlend; }
    /// Those of the device.
    const Features& GetFeatures() const { return this->m_context->m_features; }

    /// Pipelines made since the start, and the milliseconds they took.
    uint32_t m_created = 0;
    double m_createdMs = 0.0;

    private:
    struct KeyHash {
        using is_avalanching = void;
        uint64_t operator()(uint64_t key) const noexcept { return key; }
    };

    uint64_t Key(const PipelineDesc& desc) const;

    Context* m_context = nullptr;
    Bindless* m_bindless = nullptr;
    VkPipelineCache m_cache = VK_NULL_HANDLE;
    std::string m_cacheFile;
    std::vector<Program*> m_programs;
    ankerl::unordered_dense::map<uint64_t, Program*, KeyHash> m_programsByHash;
    ankerl::unordered_dense::map<uint64_t, VkPipeline, KeyHash> m_pipelines;
    ankerl::unordered_dense::map<uint64_t, VkPipeline, KeyHash> m_computePipelines;
    PipelineDesc m_last;
    VkPipeline m_lastPipeline = VK_NULL_HANDLE;
};

} // namespace GxVk
