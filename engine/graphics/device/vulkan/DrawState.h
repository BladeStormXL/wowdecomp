#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/GamePipelines.h"
#include "engine/graphics/device/vulkan/StateTables.h"
#include "engine/graphics/device/shader-translator/Fixed.h"
#include "engine/graphics/device/shader-translator/Translator.h"
#include "engine/graphics/device/world-programs/Records.h"

/**
 * What draws need from one call to the next, private to State.cpp, Fixed.cpp, Draw.cpp and WorldRendererVulkan.cpp.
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
        /// The variants of the programs: the alpha test, the clip planes and the bone buffer.
        DIRTY_VARIANTS = 0x8,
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
        /// The limits of a translated vertex program's point size.
        DIRTY_POINT_LIMITS = 0x4000,
        DIRTY_ALL = 0x7FFF,
    };

    /// Vertex buffers of a draw.
    static constexpr uint32_t MAX_STREAMS = 7;
    /// Keys past this many (an animated alpha reference makes many) are drawn with the general program.
    static constexpr size_t MAX_FIXED_PROGRAMS = 256;
    /// Those of the pipeline layout: vkCmdPushConstants has to name them all.
    static constexpr VkShaderStageFlags PUSH_STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;

    /**
     * A program of the game (CGxShader::apiSpecific).
     */
    struct Shader {
        /// Without its SPIR-V, which the pipelines keep.
        GxVk::Translation translation;
        /// Its modules, each made the first time a draw needs it: a vertex program's by the number of its clip planes, first
        /// those that read their bones in the register file, then those that read them in the bone buffer; a pixel program's
        /// without and with the alpha test.
        const GxVk::Program* variants[2 * (GXVK_CLIP_PLANES + 1)] = {};
        /// The variants asked for, made or refused, a bit each.
        uint32_t asked = 0;
        /// A variant was made, and what the program reads is known from it.
        bool known = false;
        /// With its bones in the register file, it reads c0 to c(floatRows - 1): known once such a variant was made.
        uint32_t floatRows = 0;
        /// The end of what it reads above the bones, the shadow matrices; 0 when it reads nothing there.
        uint32_t aboveBones = 0;
        /// Its registers were looked at once for one nobody set (debug feature).
        bool unsetChecked = false;
    };

    /**
     * The register file of one stage, as the GPU has it.
     */
    struct Registers {
        VkDeviceAddress address = 0;
        /// c0 to c(rows - 1) of the slice hold the shadow constants' values.
        uint32_t rows = 0;
        /// The slice holds the clip planes too.
        bool clipPlanes = false;
    };

    /**
     * The register file of a vertex program that reads its bones in the bone buffer: only what is below and above them. It is
     * apart from the other one so that a model does not have it all copied again for the next draw that is not one.
     */
    struct BoneRegisters {
        /// 0 when what is below the bones changed since.
        VkDeviceAddress address = 0;
        GxVk::BonePlaces places = {};
        /// The slice has the registers from GXVK_BONE_REGISTERS_END to this one.
        uint32_t aboveBones = 0;
        bool clipPlanes = false;
    };

    /**
     * The programs the game loads as the numbered permutations of a name. Names with as many permutations number them the same
     * way (lights, fog, shadows): what is drawn with one of them will be with the others.
     */
    struct ProgramKinds {
        struct Use {
            uint32_t permutations;
            uint32_t permutation;
            uint32_t variant;

            bool operator==(const Use&) const = default;
        };

        /// The names, with their number of permutations.
        std::vector<std::pair<std::string, uint32_t>> names;
        /// What was drawn, whatever the name.
        std::vector<Use> uses;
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
     * What the draws' command buffer has bound. A pipeline of null and counts of 0 stand for nothing. The functions record a
     * state when it differs, or always on a command buffer that was never told any.
     */
    struct Bound {
        VkPipeline pipeline = VK_NULL_HANDLE;
        /// The dynamic states below have been set.
        bool dynamic = false;
        VkViewport viewport = {};
        VkRect2D scissor = {};
        VkCullModeFlags cullMode = 0;
        VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
        VkBool32 depthTest = VK_FALSE;
        VkBool32 depthWrite = VK_FALSE;
        VkCompareOp depthCompare = VK_COMPARE_OP_ALWAYS;
        float depthBias = 0.0f;
        float blendFactor = 0.0f;
        VkBuffer vertexBuffers[MAX_STREAMS] = {};
        VkDeviceSize vertexOffsets[MAX_STREAMS] = {};
        VkDeviceSize vertexStrides[MAX_STREAMS] = {};
        VkBuffer indexBuffer = VK_NULL_HANDLE;
        VkDeviceSize indexOffset = 0;
        /// The push constants of the last draw of the world; without tables when another draw pushed its own since.
        GxVk::WorldPush world = {};

        void SetPipeline(VkCommandBuffer commands, VkPipeline value) {
            if (this->pipeline != value) {
                vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, value);
                this->pipeline = value;
            }
        }

        void SetTopology(VkCommandBuffer commands, VkPrimitiveTopology value) {
            if (!this->dynamic || this->topology != value) {
                vkCmdSetPrimitiveTopology(commands, value);
                this->topology = value;
            }
        }

        /// @param culling  as GxRs_Culling
        void SetCulling(VkCommandBuffer commands, int32_t culling) {
            const VkCullModeFlags value = !culling ? VK_CULL_MODE_NONE : culling == 1 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT;

            if (!this->dynamic || this->cullMode != value) {
                vkCmdSetCullMode(commands, value);
                this->cullMode = value;
            }
        }

        void SetDepth(VkCommandBuffer commands, bool test, bool write, EGxCmp function) {
            const VkCompareOp compare = test ? GxVk::COMPARES[function] : VK_COMPARE_OP_ALWAYS;
            // Vulkan writes no depth with the test disabled: a draw that only writes passes always instead.
            const VkBool32 enable = test || write ? VK_TRUE : VK_FALSE;
            const VkBool32 writes = write ? VK_TRUE : VK_FALSE;

            if (!this->dynamic || this->depthTest != enable) {
                vkCmdSetDepthTestEnable(commands, enable);
                this->depthTest = enable;
            }

            if (!this->dynamic || this->depthWrite != writes) {
                vkCmdSetDepthWriteEnable(commands, writes);
                this->depthWrite = writes;
            }

            if (!this->dynamic || this->depthCompare != compare) {
                vkCmdSetDepthCompareOp(commands, compare);
                this->depthCompare = compare;
            }
        }

        /** @param exact  Features::exactDepthBias */
        void SetDepthBias(VkCommandBuffer commands, float value, bool exact) {
            if (!this->dynamic || (this->depthBias != 0.0f) != (value != 0.0f)) {
                vkCmdSetDepthBiasEnable(commands, value != 0.0f ? VK_TRUE : VK_FALSE);
            }

            if (!this->dynamic || this->depthBias != value) {
                static constexpr VkDepthBiasRepresentationInfoEXT STEP = { VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT, nullptr,
                    VK_DEPTH_BIAS_REPRESENTATION_LEAST_REPRESENTABLE_VALUE_FORCE_UNORM_EXT, VK_TRUE };

                if (exact) {
                    const VkDepthBiasInfoEXT info = { VK_STRUCTURE_TYPE_DEPTH_BIAS_INFO_EXT, &STEP, value, 0.0f, 0.0f };
                    vkCmdSetDepthBias2EXT(commands, &info);
                } else {
                    vkCmdSetDepthBias(commands, value, 0.0f, 0.0f);
                }

                this->depthBias = value;
            }
        }

        void SetBlendFactor(VkCommandBuffer commands, float value) {
            if (!this->dynamic || this->blendFactor != value) {
                const float constants[4] = { value, value, value, value };
                vkCmdSetBlendConstants(commands, constants);
                this->blendFactor = value;
            }
        }
    };

    uint32_t dirty = DIRTY_ALL;
    /// The stages whose word in the push constants has to be asked for again, a bit each.
    uint32_t dirtyTextures = 0xFFFF;
    /// The stages whose word stands for no texture, a bit each, and whether that word is the one of the translated pixel
    /// programs.
    uint32_t emptyStages = 0;
    bool emptyIsBlack = false;

    // Programs. A null shader is a fixed function stage.
    std::vector<std::unique_ptr<Shader>> shaders;
    Shader* vertexShader = nullptr;
    Shader* pixelShader = nullptr;
    /// A program of the draw was refused: it is skipped.
    bool refused = false;
    /// The stages the pixel program samples, a bit each.
    uint32_t samplers = 0;
    /// The draw's instances are models: its vertex program reads their bones in the bone buffer.
    bool bones = false;
    /// The clip planes of a translated vertex program: up to the last one the client enables.
    uint32_t clipPlanes = 0;
    GxVk::PipelineDesc pipeline;
    VkPipeline pipelineHandle = VK_NULL_HANDLE;
    GxVk::GamePipelines pipelines;
    /// The pixel programs, then the vertex programs.
    ProgramKinds programKinds[2];

    // The vertex layout.
    EGxVertexBufferFormat layoutFormat = GxVertexBufferFormats_Last;
    CGxBuf* streams[MAX_STREAMS] = {};
    uint32_t streamStrides[MAX_STREAMS] = {};
    uint32_t streamCount = 0;
    /// The components of each texture coordinate set of the layout, 0 when it has none.
    uint8_t texcoordComponents[8] = {};

    // Constants.
    Registers registers[2];
    BoneRegisters boneRegisters;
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
     * Says whether the vertex program of the next draw reads its bones in the bone buffer.
     */
    void SetBones(bool value) {
        if (this->bones != value) {
            this->bones = value;
            this->dirty |= DIRTY_VARIANTS;
        }
    }

    /// The clip planes changed: they are written after the registers again.
    void ClipPlanesChanged() {
        this->registers[0].clipPlanes = false;
        this->boneRegisters.clipPlanes = false;
    }

    /**
     * Binds a stream of vertices when it is not bound.
     */
    void BindVertexBuffer(VkCommandBuffer commands, uint32_t stream, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize stride) {
        if (this->bound.vertexBuffers[stream] != buffer || this->bound.vertexOffsets[stream] != offset || this->bound.vertexStrides[stream] != stride) {
            vkCmdBindVertexBuffers2(commands, stream, 1, &buffer, &offset, nullptr, &stride);
            this->bound.vertexBuffers[stream] = buffer;
            this->bound.vertexOffsets[stream] = offset;
            this->bound.vertexStrides[stream] = stride;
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
