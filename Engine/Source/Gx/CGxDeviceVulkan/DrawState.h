#ifndef ENGINE_SOURCE_GX_CGXDEVICEVULKAN_DRAWSTATE_H
#define ENGINE_SOURCE_GX_CGXDEVICEVULKAN_DRAWSTATE_H

#include <cstdint>
#include <memory>
#include <vector>
#include "Engine/Source/Gx/CGxDeviceVulkan/CGxDeviceVulkan.h"
#include "Engine/Source/Gx/Vulkan/Translator/Fixed.h"
#include "Engine/Source/Gx/Vulkan/Translator/Translator.h"

/**
 * What draws need from one call to the next, private to State.cpp, Fixed.cpp and Draw.cpp.
 *
 * It has three levels: the client's render states (CGxDevice), what they make (the pipeline's description, the fixed
 * function's key, the constants' slices, redone only for the dirty groups), and what the command buffer has bound
 * (m_bound), which decides whether a command is recorded.
 */
struct CGxDeviceVulkan::DrawState {
    /// The groups of state a draw redoes when they are dirty.
    enum Dirty : uint32_t {
        /// The vertex and pixel programs, and which of them are fixed function.
        DIRTY_PROGRAMS = 0x1,
        /// The attributes' formats and offsets; not the buffers, which every draw asks for.
        DIRTY_LAYOUT = 0x2,
        DIRTY_BLEND = 0x4,
        DIRTY_ALPHA_TEST = 0x8,
        DIRTY_DEPTH = 0x10,
        DIRTY_CULL = 0x20,
        DIRTY_BIAS = 0x40,
        DIRTY_BLEND_FACTOR = 0x80,
        DIRTY_VIEWPORT = 0x100,
        DIRTY_SCISSOR = 0x200,
        /// The key of the fixed function programs, and the two blocks of numbers they read.
        DIRTY_FIXED_KEY = 0x400,
        DIRTY_FIXED_VERTEX = 0x800,
        DIRTY_FIXED_PIXEL = 0x1000,
        /// Something in m_pipeline changed since its pipeline was asked for.
        DIRTY_PIPELINE = 0x2000,
        /// What a new command buffer has to be told again.
        DIRTY_DYNAMIC = DIRTY_DEPTH | DIRTY_CULL | DIRTY_BIAS | DIRTY_BLEND_FACTOR | DIRTY_VIEWPORT | DIRTY_SCISSOR,
        DIRTY_ALL = 0x3FFF,
    };

    /// Vertex buffers of a draw: the last binding is the buffer of zeros.
    static constexpr uint32_t MAX_STREAMS = 7;
    static constexpr uint32_t MAX_BINDINGS = MAX_STREAMS + 1;
    /// Keys past this many (an animated alpha reference makes many) are drawn with the general program.
    static constexpr size_t MAX_FIXED_PROGRAMS = 256;
    static constexpr VkShaderStageFlags PUSH_STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    /**
     * A program of the game (CGxShader::apiSpecific).
     */
    struct Shader {
        /// Without its SPIR-V, which the pipelines keep.
        GxVk::Translation translation;
        /// A pixel program with the alpha test at its end; a vertex program.
        const GxVk::Program* program = nullptr;
        /// A pixel program without the alpha test, made the first time a draw has it off.
        const GxVk::Program* noAlphaTest = nullptr;
        bool noAlphaTestMade = false;
    };

    /**
     * The register file of one stage, as the GPU has it.
     */
    struct Registers {
        VkDeviceAddress address = 0;
        /// c0 to c(rows - 1) of the slice hold the shadow constants' values.
        uint32_t rows = 0;
    };

    struct FixedProgram {
        uint32_t words[GXVK_FIXED_WORDS];
        const GxVk::Program* program;
    };

    /**
     * The programs of one fixed function stage, one for each key met.
     */
    struct FixedPrograms {
        std::vector<FixedProgram> programs;
        size_t last = 0;
        const GxVk::Program* general = nullptr;
    };

    /**
     * The matrix of a texture stage, as the client's texture shader asks for it.
     */
    struct StageTransform {
        C44Matrix matrix;
        uint32_t count = 0;
        bool projected = false;
    };

    /**
     * What the draws' command buffer has bound. A pipeline of null and counts of 0 stand for nothing.
     */
    struct Bound {
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool descriptors = false;
        /// The dynamic states below have been set.
        bool dynamic = false;
        VkViewport viewport = {};
        VkRect2D scissor = {};
        VkCullModeFlags cullMode = 0;
        VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
        VkBool32 depthTest = VK_FALSE;
        VkBool32 depthWrite = VK_FALSE;
        VkCompareOp depthCompare = VK_COMPARE_OP_ALWAYS;
        float depthBias = 0.0f;
        float blendFactor = 0.0f;
        VkBuffer vertexBuffers[MAX_BINDINGS] = {};
        VkDeviceSize vertexOffsets[MAX_BINDINGS] = {};
        VkDeviceSize vertexStrides[MAX_BINDINGS] = {};
        VkBuffer indexBuffer = VK_NULL_HANDLE;
        VkDeviceSize indexOffset = 0;
    };

    uint32_t dirty = DIRTY_ALL;
    /// The stages whose word in the push constants has to be asked for again, a bit each.
    uint32_t dirtyTextures = 0xFFFF;
    /// CGxDeviceVulkan::m_textureVersion when the words were last asked for.
    uint32_t textureVersion = 0;

    // Programs. A null shader is a fixed function stage.
    std::vector<std::unique_ptr<Shader>> shaders;
    Shader* vertexShader = nullptr;
    Shader* pixelShader = nullptr;
    /// A program of the draw was refused: it is skipped.
    bool refused = false;
    /// The stages the pixel program samples, a bit each.
    uint32_t samplers = 0;
    GxVk::PipelineDesc pipeline;
    VkPipeline pipelineHandle = VK_NULL_HANDLE;

    // The vertex layout.
    EGxVertexBufferFormat layoutFormat = GxVertexBufferFormats_Last;
    CGxBuf* streams[MAX_STREAMS] = {};
    uint32_t streamStrides[MAX_STREAMS] = {};
    uint32_t streamCount = 0;
    /// The vertex program reads an input the draw has no data for.
    bool zeroStream = false;
    /// The components of each texture coordinate set of the layout, 0 when it has none.
    uint8_t texcoordComponents[8] = {};
    GxVk::Buffer zeros;

    // Constants.
    Registers registers[2];
    GxVk::Push push = {};
    /// The bytes of push that differ from what was last recorded, [pushMin, pushMax).
    uint32_t pushMin = 0;
    uint32_t pushMax = sizeof(GxVk::Push);

    // The fixed function.
    StageTransform transforms[8];
    /// The point size as it was when its render state was sent.
    float pointSize = 1.0f;
    /// No light: the global ambient is white and the material's colour comes out.
    bool ambientOnly = false;
    uint32_t fixedWords[GXVK_FIXED_WORDS] = {};
    /// The texture stages the fixed pixel program samples, a bit each.
    uint32_t fixedSamplers = 0;
    FixedPrograms fixedVertexPrograms;
    FixedPrograms fixedPixelPrograms;
    VkDeviceAddress fixedVertexAddress = 0;
    VkDeviceAddress fixedPixelAddress = 0;

    Bound bound;

    // What IStateSync leaves for the draw's own command.
    uint32_t firstIndex = 0;
    int32_t vertexOffset = 0;

    /**
     * Changes bytes of the push constants, and notes them for the next draw when they differ.
     */
    template <typename T>
    void Push(T& field, const T& value) {
        if (field != value) {
            field = value;
            const uint32_t offset = static_cast<uint32_t>(reinterpret_cast<const uint8_t*>(&field) - reinterpret_cast<const uint8_t*>(&this->push));
            this->pushMin = this->pushMin < offset ? this->pushMin : offset;
            this->pushMax = this->pushMax > offset + sizeof(T) ? this->pushMax : static_cast<uint32_t>(offset + sizeof(T));
        }
    }

    /**
     * Binds a buffer of 16 bit indices when it is not bound.
     */
    void BindIndexBuffer(VkCommandBuffer commands, VkBuffer buffer, VkDeviceSize offset) {
        if (this->bound.indexBuffer != buffer || this->bound.indexOffset != offset) {
            vkCmdBindIndexBuffer(commands, buffer, offset, VK_INDEX_TYPE_UINT16);
            this->bound.indexBuffer = buffer;
            this->bound.indexOffset = offset;
        }
    }
};

#endif
