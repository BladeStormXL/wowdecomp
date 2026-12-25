#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/StateTables.h"
#include "engine/graphics/device/vulkan/ViewportRect.h"
#include "engine/graphics/device/vulkan/ShaderPack.h"
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

/// Triangle fans are drawn as lists, except indexed ones (see Draw).
static const VkPrimitiveTopology s_topology[2][GxPrims_Last] = {
    { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST },
    { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN },
};

/// The topology that stands for each class in a pipeline's description, so that a class has one pipeline.
static const VkPrimitiveTopology s_topologyClass[GxPrims_Last] = { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };

static const uint32_t s_attribSize[GxVertexAttribTypes_Last] = { 4, 4, 4, 8, 12, 4, 4 };

static const uint8_t s_attribComponents[GxVertexAttribTypes_Last] = { 4, 4, 4, 2, 3, 2, 1 };

/// What the fixed function vertex program declares: position, normal, both colours and the texture coordinates.
static const uint32_t s_fixedInputs = (1u << GXVK_INPUT_POSITION) | (1u << GXVK_INPUT_NORMAL) | (3u << GXVK_INPUT_COLOR0) | (0xFFu << GXVK_INPUT_TEXCOORD0);

template <typename T>
static bool Differs(const T& a, const T& b) {
    return memcmp(&a, &b, sizeof(T)) != 0;
}

/**
 * Changes a field of the pipeline's description, and asks for its pipeline again when it differs.
 */
template <typename T>
static void SetPipeline(CGxDeviceVulkan::DrawState& state, T& field, T value) {
    if (field != value) {
        field = value;
        state.dirty |= CGxDeviceVulkan::DrawState::DIRTY_PIPELINE;
    }
}

static TranslateOptions OptionsOf(bool pixel, uint32_t variant) {
    TranslateOptions options;
    options.alphaTest = pixel && variant;
    options.clipPlanes = pixel ? 0 : static_cast<uint8_t>(variant % (GXVK_CLIP_PLANES + 1));
    options.bones = !pixel && variant > GXVK_CLIP_PLANES;
    return options;
}

/**
 * Has the program of a permutation made before a draw needs it, if it can be drawn this way.
 */
static void PrepareVariant(CGxDeviceVulkan& device, bool pixel, const std::string& name, const CGxDeviceVulkan::ProgramKinds::Use& use) {
    const CGxShader* shader = device.m_shaderList[pixel ? GxSh_Pixel : GxSh_Vertex].Ptr((name + ":" + std::to_string(use.permutation)).c_str());

    if (!shader || !shader->code.Count()) {
        return;
    }

    const CGxDeviceVulkan::DrawState::Shader* known = static_cast<const CGxDeviceVulkan::DrawState::Shader*>(shader->apiSpecific);

    if (known && (known->asked & (1u << use.variant))) {
        return;
    }

    // The game may let go of the code before a thread reads it.
    std::vector<uint8_t> code(shader->code.m_data, shader->code.m_data + shader->code.Count());
    device.m_drawState->pipelines.Prepare(pixel, [&pipelines = device.m_pipelines, code = std::move(code), options = OptionsOf(pixel, use.variant)]() -> const Program* {
        Translation translation;

        if (!options.alphaTest && !GetShaderPack().Translate(code.data(), code.size(), {}, translation, nullptr)) {
            return nullptr;
        }

        // The programs that read no bones are drawn otherwise than those that do.
        if (!translation.pixel && !options.alphaTest && ReadsBones(translation) != options.bones) {
            return nullptr;
        }

        if (options != TranslateOptions() && !GetShaderPack().Translate(code.data(), code.size(), options, translation, nullptr)) {
            return nullptr;
        }

        return pipelines.GetProgram(translation.spirv.data(), translation.spirv.size() * sizeof(uint32_t), "main", nullptr, 0);
    });
}

/**
 * Remembers how a permutation is drawn, and has the same one of the names like its own prepared.
 */
static void NoteUse(CGxDeviceVulkan& device, const CGxShader& shader, uint32_t variant) {
    const bool pixel = shader.target == GxSh_Pixel;
    CGxDeviceVulkan::ProgramKinds& kinds = device.m_programKinds[!pixel];
    const std::string key = shader.m_key.m_str ? shader.m_key.m_str : "";
    const size_t colon = key.rfind(':');
    const auto own = std::ranges::find(kinds.names, key.substr(0, colon), &std::pair<std::string, uint32_t>::first);

    if (colon == std::string::npos || own == kinds.names.end()) {
        return;
    }

    const CGxDeviceVulkan::ProgramKinds::Use use = { own->second, static_cast<uint32_t>(strtoul(key.c_str() + colon + 1, nullptr, 10)), variant };

    if (std::ranges::find(kinds.uses, use) != kinds.uses.end()) {
        return;
    }

    kinds.uses.push_back(use);

    for (const auto& [name, permutations] : kinds.names) {
        if (permutations == use.permutations) {
            PrepareVariant(device, pixel, name, use);
        }
    }
}

/**
 * The variant of a program of the game for a draw, translated the first time. A refused one is remembered, so that it is
 * said once.
 *
 * @return null when it is refused
 */
static const Program* ShaderVariant(CGxDeviceVulkan& device, CGxShader* gxShader, CGxDeviceVulkan::DrawState::Shader* shader, uint32_t variant) {
    if (shader->asked & (1u << variant)) {
        return shader->variants[variant];
    }

    const bool pixel = gxShader->target == GxSh_Pixel;
    shader->asked |= 1u << variant;

    const TranslateOptions options = OptionsOf(pixel, variant);
    Translation translation;
    std::string error;
    NoteUse(device, *gxShader, variant);

    if (!gxShader->code.Count()) {
        error = "no code";
    } else if (GetShaderPack().Translate(gxShader->code.m_data, gxShader->code.Count(), options, translation, &error)) {
        const std::vector<uint32_t>& spirv = translation.spirv;
        shader->variants[variant] = device.m_pipelines.GetProgram(spirv.data(), spirv.size() * sizeof(uint32_t), "main", nullptr, 0);

        if (!shader->variants[variant]) {
            error = "refused by the driver";
        }
    }

    if (!shader->variants[variant]) {
        CGxDevice::Log("CGxDeviceVulkan: %s shader %s (variant %u) cannot be drawn: %s", pixel ? "pixel" : "vertex", gxShader->m_key.m_str ? gxShader->m_key.m_str : "?", variant, error.c_str());
        return nullptr;
    }

    if (!options.bones) {
        shader->floatRows = translation.floatRows;
    }

    // What else a program reads is the same in all its variants.
    if (!shader->known) {
        shader->known = true;
        const uint32_t end = 192 + static_cast<uint32_t>(std::bit_width(translation.floatReads[3]));
        shader->aboveBones = end > GXVK_BONE_REGISTERS_END ? end : 0;
        std::vector<uint32_t>().swap(translation.spirv);
        shader->translation = std::move(translation);
    }

    return shader->variants[variant];
}

/**
 * What the draws keep of a program of the game, made the first time.
 *
 * @param variant  the variant to translate with it, for what the program reads
 */
static CGxDeviceVulkan::DrawState::Shader* FindShader(CGxDeviceVulkan& device, CGxShader* gxShader, uint32_t variant) {
    if (!gxShader->apiSpecific) {
        device.m_drawState->shaders.push_back(std::make_unique<CGxDeviceVulkan::DrawState::Shader>());
        gxShader->apiSpecific = device.m_drawState->shaders.back().get();
        ShaderVariant(device, gxShader, static_cast<CGxDeviceVulkan::DrawState::Shader*>(gxShader->apiSpecific), variant);
    }

    return static_cast<CGxDeviceVulkan::DrawState::Shader*>(gxShader->apiSpecific);
}

bool CGxDeviceVulkan::ICreateDrawState() {
    this->m_drawState = new DrawState();

    // The matrices' own dirty flags may have been consumed by an earlier device.
    for (uint32_t i = 0; i < 8; i++) {
        this->m_xforms[i].m_dirty = 1;
    }

    this->m_hwMasterEnables = ~this->m_appMasterEnables;

    // What was made for them went with the former device.
    for (ProgramKinds& kinds : this->m_programKinds) {
        kinds.uses.clear();
    }

    this->m_drawState->pipelines.Create(this->m_pipelines, this->m_frames, "Cache\\VulkanPipelines.list", [](uint64_t hash) {
        for (const std::span<const uint32_t> words : { FixedVertexProgram(), FixedPixelProgram() }) {
            if (Pipelines::Hash(words.data(), words.size_bytes()) == hash) {
                return std::vector<uint32_t>(words.begin(), words.end());
            }
        }

        std::vector<uint32_t> words = WorldPipelines::FindWords(hash);
        return words.empty() ? GetShaderPack().Module(hash) : words;
    });

    return true;
}

void CGxDeviceVulkan::IDestroyDrawState() {
    if (!this->m_drawState) {
        return;
    }

    this->IReleaseShaders();
    delete this->m_drawState;
    this->m_drawState = nullptr;
}

void CGxDeviceVulkan::ISyncPipelines() {
    if (!this->m_drawState || !this->m_context) {
        return;
    }

    if (this->m_drawState->pipelines.Update({ this->m_color.format, this->m_depth.format, this->m_color.samples })) {
        this->m_drawState->dirty |= DrawState::DIRTY_PIPELINE;
    }
}

void CGxDeviceVulkan::IPrepareShaders(EGxShTarget target, const char* name, uint32_t permutations) {
    if (permutations < 2 || (target != GxSh_Pixel && target != GxSh_Vertex)) {
        return;
    }

    const bool pixel = target == GxSh_Pixel;
    ProgramKinds& kinds = this->m_programKinds[!pixel];

    if (std::ranges::find(kinds.names, name, &std::pair<std::string, uint32_t>::first) != kinds.names.end()) {
        return;
    }

    kinds.names.emplace_back(name, permutations);

    for (const ProgramKinds::Use& use : kinds.uses) {
        if (this->m_drawState && use.permutations == permutations) {
            PrepareVariant(*this, pixel, name, use);
        }
    }
}

void CGxDeviceVulkan::IReleaseShaders() {
    static const EGxShTarget s_targets[2] = { GxSh_Pixel, GxSh_Vertex };

    for (EGxShTarget target : s_targets) {
        TSHashTable<CGxShader, HASHKEY_STRI>& shaders = this->m_shaderList[target];

        for (CGxShader* shader = shaders.m_fulllist.Head(); shader; shader = shaders.m_fulllist.Next(shader)) {
            if (shader->apiSpecific) {
                shader->apiSpecific = nullptr;
                shader->loaded = 0;
            }
        }
    }

    if (this->m_drawState) {
        this->m_drawState->vertexShader = nullptr;
        this->m_drawState->pixelShader = nullptr;
        this->m_drawState->shaders.clear();
        this->m_drawState->dirty |= DrawState::DIRTY_PROGRAMS;
    }
}

void CGxDeviceVulkan::IShaderRelease(CGxShader* shader) {
    if (!shader->apiSpecific) {
        return;
    }

    if (this->m_drawState) {
        std::vector<std::unique_ptr<DrawState::Shader>>& shaders = this->m_drawState->shaders;

        for (size_t i = 0; i < shaders.size(); i++) {
            if (shaders[i].get() == shader->apiSpecific) {
                shaders[i] = std::move(shaders.back());
                shaders.pop_back();
                break;
            }
        }

        // Another shader may be made at the same address: the render state would not change.
        this->m_drawState->vertexShader = nullptr;
        this->m_drawState->pixelShader = nullptr;
        this->m_drawState->dirty |= DrawState::DIRTY_PROGRAMS;
    }

    shader->apiSpecific = nullptr;
}

void CGxDeviceVulkan::DeviceSetDepthSlopeBias(float texels) {
    if (this->m_depthSlopeBias != texels) {
        this->m_depthSlopeBias = texels;

        if (this->m_drawState) {
            this->m_drawState->dirty |= DrawState::DIRTY_BIAS;
        }
    }
}

void CGxDeviceVulkan::IStateInvalidate() {
    if (!this->m_drawState) {
        return;
    }

    DrawState& state = *this->m_drawState;
    state.bound = DrawState::Bound();
    state.dirty |= DrawState::DIRTY_DYNAMIC;
    state.dirtyTextures = 0xFFFF;
    state.pushMin = 0;
    state.pushMax = sizeof(Push);

    // The slices were of the submission before.
    state.registers[0] = DrawState::Registers();
    state.registers[1] = DrawState::Registers();
    state.boneRegisters = DrawState::BoneRegisters();
    state.fixedVertexAddress = 0;
    state.fixedPixelAddress = 0;
}

void CGxDeviceVulkan::XformSetProjection(const C44Matrix& matrix) {
    CGxDevice::XformSetProjection(matrix);

    C44Matrix projNative = matrix;

    if (!(fabs(projNative.c3 - 1.0f) < 0.00000023841858f) && !(fabs(projNative.c3) < 0.00000023841858f)) {
        projNative *= 1.0f / projNative.c3;
    }

    if (projNative.d3 == 0.0f) {
        float minZ = -(projNative.d2 / (projNative.c2 + 1.0f));
        float maxZ = -(projNative.d2 / (projNative.c2 - 1.0f));
        projNative.c2 = maxZ / (maxZ - minZ);
        projNative.d2 = maxZ * minZ / (minZ - maxZ);
    } else {
        float invC2 = 1.0f / projNative.c2;
        float minZ = (-1.0f - projNative.d2) * invC2;
        float maxZ = (1.0f - projNative.d2) * invC2;
        projNative.c2 = 1.0f / (maxZ - minZ);
        projNative.d2 = minZ / (minZ - maxZ);
    }

    if (!(this->m_appMasterEnables & (1 << GxMasterEnable_NormalProjection)) && projNative.d3 != 1.0f) {
        C44Matrix scale;
        scale.a0 = 0.2f;
        scale.b1 = 0.2f;
        scale.c2 = 0.2f;
        projNative = projNative * scale;
    }

    this->m_xforms[GxXform_Projection].m_dirty = 1;
    this->m_projNative = projNative;
}

void CGxDeviceVulkan::XformSetView(const C44Matrix& matrix) {
    CGxDevice::XformSetView(matrix);
}

/**
 * Makes the matrix of generated texture coordinates from the view and the world as they are now: later changes of the
 * world do not count, as on Direct3D 9.
 */
void CGxDeviceVulkan::ISetTexGen(uint32_t tmu, int32_t texGen) {
    if (tmu >= static_cast<uint32_t>(this->m_caps.m_numTmus)) {
        return;
    }

    C44Matrix matrix;

    if (texGen == GxTexGen_ObjectLinear || texGen == GxTexGen_World) {
        CGxMatrixStack& view = this->m_xforms[GxXform_View];
        matrix = view.m_mtx[view.m_level];
        matrix = matrix.AffineInverse();

        if (texGen == GxTexGen_ObjectLinear) {
            CGxMatrixStack& world = this->m_xforms[GxXform_World];
            matrix = matrix * world.m_mtx[world.m_level].Inverse();
        }
    } else if (texGen == GxTexGen_SphereMap) {
        matrix.a0 = 0.5f;
        matrix.b1 = 0.5f;
        matrix.d0 = 0.5f;
        matrix.d1 = 0.5f;
    } else {
        this->m_texGen[tmu].Identity();
        return;
    }

    CGxMatrixStack& stack = this->m_texGen[tmu];
    stack.m_dirty = 1;
    stack.m_flags[stack.m_level] &= ~CGxMatrixStack::F_Identity;
    stack.m_mtx[stack.m_level] = matrix;
}

/**
 * Notes which groups a changed render state belongs to; IStateSync reads the states' values themselves. Only what the
 * client expects to be taken at this moment is computed here.
 */
void CGxDeviceVulkan::IRsSendToHw(EGxRenderState which) {
    CGxStateBom& value = this->m_appRenderStates[which].mValue;

    if (which >= GxRs_TexGen0 && which <= GxRs_TexGen7) {
        this->ISetTexGen(which - GxRs_TexGen0, value.m_data.i[0]);
    }

    if (!this->m_drawState) {
        return;
    }

    DrawState& state = *this->m_drawState;

    if (which >= GxRs_Texture0 && which <= GxRs_Texture15) {
        const uint32_t stage = which - GxRs_Texture0;
        state.dirtyTextures |= 1u << stage;

        // The key says which stages have a texture, and which are cube maps.
        if (stage < GXVK_FIXED_STAGES) {
            state.dirty |= DrawState::DIRTY_FIXED_KEY;
        }

        return;
    }

    switch (which) {
        case GxRs_PolygonOffset:
            state.dirty |= DrawState::DIRTY_BIAS;
            break;

        case GxRs_MatDiffuse:
        case GxRs_MatEmissive:
        case GxRs_MatSpecular:
        case GxRs_MatSpecularExp:
            state.dirty |= DrawState::DIRTY_FIXED_KEY | DrawState::DIRTY_FIXED_VERTEX;
            break;

        case GxRs_Multisample:
            SetPipeline(state, state.pipeline.wholePixels, value.m_data.i[0] == 0);
            break;

        case GxRs_BlendingMode:
        case GxRs_ColorWrite:
            state.dirty |= DrawState::DIRTY_BLEND;
            break;

        case GxRs_AlphaRef:
            state.dirty |= DrawState::DIRTY_VARIANTS | DrawState::DIRTY_FIXED_KEY;
            break;

        case GxRs_FogStart:
        case GxRs_FogEnd:
            state.dirty |= DrawState::DIRTY_FIXED_VERTEX;
            break;

        case GxRs_FogColor:
            state.dirty |= DrawState::DIRTY_FIXED_PIXEL;
            break;

        case GxRs_DepthTest:
        case GxRs_DepthFunc:
        case GxRs_DepthWrite:
            state.dirty |= DrawState::DIRTY_DEPTH;
            break;

        case GxRs_Culling:
            state.dirty |= DrawState::DIRTY_CULL;
            break;

        case GxRs_ScissorTest:
            state.dirty |= DrawState::DIRTY_SCISSOR;
            break;

        case GxRs_VertexShader:
        case GxRs_PixelShader:
            state.dirty |= DrawState::DIRTY_PROGRAMS;
            break;

        case GxRs_PointScale: {
            // Divided by the height the viewport has now; an attenuated point is multiplied by the draw's.
            const C3Vector& attenuation = *reinterpret_cast<const C3Vector*>(this->m_appRenderStates[GxRs_PointScaleAttenuation].mValue.m_data.f);
            state.pointSize = value.m_data.f[0];

            if (attenuation != CGxDevice::s_pointScaleAttenuation) {
                const CRect& window = this->DeviceCurWindow();
                state.pointSize = state.pointSize / ((1.0f - this->m_viewport.y.l) * window.maxY - (1.0f - this->m_viewport.y.h) * window.maxY);
            }

            state.dirty |= DrawState::DIRTY_FIXED_VERTEX;
            break;
        }

        case GxRs_PointScaleAttenuation:
            state.dirty |= DrawState::DIRTY_FIXED_KEY | DrawState::DIRTY_FIXED_VERTEX;
            break;

        case GxRs_ClipPlaneMask:
            state.ClipPlanesChanged();
            state.dirty |= DrawState::DIRTY_VARIANTS | DrawState::DIRTY_FIXED_KEY;
            break;

        case GxRs_PointScaleMin:
        case GxRs_PointScaleMax:
            state.dirty |= DrawState::DIRTY_FIXED_VERTEX | DrawState::DIRTY_POINT_LIMITS;
            break;

        case GxRs_BlendFactor:
            state.dirty |= DrawState::DIRTY_BLEND_FACTOR;
            break;

        case GxRs_NormalizeNormals:
        case GxRs_Lighting:
        case GxRs_Fog:
        case GxRs_PointSprite:
        case GxRs_ColorMaterial:
            state.dirty |= DrawState::DIRTY_FIXED_KEY;
            break;

        default:
            if ((which >= GxRs_ColorOp0 && which <= GxRs_TexGen7) || (which >= GxRs_TextureCoord0 && which <= GxRs_TextureCoord7)) {
                state.dirty |= DrawState::DIRTY_FIXED_KEY;
            }

            break;
    }
}

/**
 * Follows the targets: their formats are the pipeline's, their size and origin the viewport's and the scissor's.
 */
void CGxDeviceVulkan::ISyncTargets() {
    DrawState& state = *this->m_drawState;
    const Targets& targets = this->m_targets;
    SetPipeline(state, state.pipeline.colorFormat, targets.color.image ? targets.color.image->format : VK_FORMAT_UNDEFINED);
    SetPipeline(state, state.pipeline.depthFormat, targets.depth.image ? targets.depth.image->format : VK_FORMAT_UNDEFINED);
    SetPipeline(state, state.pipeline.samples, targets.samples);

    // The size and the origin only change with the pass closed.
    state.dirty |= DrawState::DIRTY_VIEWPORT | DrawState::DIRTY_SCISSOR;

    // Whatever closed the pass may have moved an image to another layout.
    state.dirtyTextures = 0xFFFF;
}

/**
 * Finds the programs of the shaders in use, translated the first time.
 */
void CGxDeviceVulkan::ISyncPrograms() {
    DrawState& state = *this->m_drawState;
    CGxShader* vertexShader = static_cast<CGxShader*>(this->m_appRenderStates[GxRs_VertexShader].mValue.m_data.p);
    CGxShader* pixelShader = static_cast<CGxShader*>(this->m_appRenderStates[GxRs_PixelShader].mValue.m_data.p);
    const int32_t alphaRef = this->m_appRenderStates[GxRs_AlphaRef].mValue.m_data.i[0];
    const uint32_t clipPlanes = std::bit_width(this->m_appRenderStates[GxRs_ClipPlaneMask].mValue.m_data.u[0] & ((1u << GXVK_CLIP_PLANES) - 1));
    const uint32_t vertexVariant = clipPlanes + (state.bones ? GXVK_CLIP_PLANES + 1 : 0);
    const uint32_t inputs = state.vertexShader ? state.vertexShader->translation.inputs : s_fixedInputs;

    if (state.dirty & DrawState::DIRTY_PROGRAMS) {
        const bool fixedVertex = !state.vertexShader;
        const bool fixedPixel = !state.pixelShader;
        state.vertexShader = nullptr;
        state.pixelShader = nullptr;

        if (vertexShader) {
            if (!vertexShader->loaded) {
                this->IShaderCreate(vertexShader);
            }

            state.vertexShader = FindShader(*this, vertexShader, vertexVariant);
        }

        if (pixelShader) {
            if (!pixelShader->loaded) {
                this->IShaderCreate(pixelShader);
            }

            state.pixelShader = FindShader(*this, pixelShader, alphaRef > 0);
        }

        // A stage that becomes fixed has its key to find, and the key of one depends on the other being fixed.
        if (!state.vertexShader || !state.pixelShader || fixedVertex || fixedPixel) {
            state.dirty |= DrawState::DIRTY_FIXED_KEY;
        }
    }

    state.refused = false;

    if (state.vertexShader) {
        const Program* program = ShaderVariant(*this, vertexShader, state.vertexShader, vertexVariant);
        SetPipeline(state, state.pipeline.vertex, program);
        state.clipPlanes = clipPlanes;
        state.refused |= !program;
    }

    if (state.pixelShader) {
        if (alphaRef > 0) {
            const uint32_t word = GXVK_FIXED_ALPHA_TEST | (GXVK_COMPARE_GREATER_EQUAL << GXVK_FIXED_ALPHA_FUNC_SHIFT) | ((alphaRef > 255 ? 255u : static_cast<uint32_t>(alphaRef)) << GXVK_FIXED_ALPHA_REF_SHIFT);
            state.Push(state.push.fixedState[GXVK_FIXED_WORD_PIXEL], word);
        }

        const Program* program = ShaderVariant(*this, pixelShader, state.pixelShader, alphaRef > 0);
        SetPipeline(state, state.pipeline.pixel, program);
        state.samplers = state.pixelShader->translation.samplers;
        state.refused |= !program;
    }

    // After the variants: what a program reads is only known once one of them was made.
    if (inputs != (state.vertexShader ? state.vertexShader->translation.inputs : s_fixedInputs)) {
        state.dirty |= DrawState::DIRTY_LAYOUT;
    }

    state.dirty &= ~(DrawState::DIRTY_PROGRAMS | DrawState::DIRTY_VARIANTS);
}

/**
 * Makes the vertex attributes from the client's vertex pointers and the inputs the vertex program reads.
 */
void CGxDeviceVulkan::ISyncLayout() {
    DrawState& state = *this->m_drawState;
    const uint32_t inputs = state.vertexShader ? state.vertexShader->translation.inputs : s_fixedInputs;
    VertexAttribute byLocation[GXVK_INPUTS] = {};
    uint32_t bound = 0;
    uint8_t components[8] = {};
    state.streamCount = 0;

    if (this->m_primVertexFormat < GxVertexBufferFormats_Last) {
        const VertexBufDesc& desc = ::Buffer::s_vertexBufDesc[this->m_primVertexFormat];
        state.streams[0] = this->m_primVertexBuf;
        state.streamStrides[0] = this->m_primVertexSize;
        state.streamCount = 1;

        for (uint32_t i = 0; i < desc.attribCount; i++) {
            const CGxVertexAttrib& attrib = desc.attribs[i];
            const uint32_t location = ATTRIBUTE_LOCATIONS[attrib.m_attrib];
            byLocation[location] = { static_cast<uint8_t>(location), 0, static_cast<uint16_t>(attrib.m_offset), ATTRIBUTE_FORMATS[attrib.m_type] };
            bound |= 1u << location;

            if (attrib.m_attrib >= GxVA_TexCoord0) {
                components[attrib.m_attrib - GxVA_TexCoord0] = s_attribComponents[attrib.m_type];
            }
        }
    } else {
        for (uint32_t i = 0; i < GxVAs_Last; i++) {
            CGxBuf* buf = this->m_primVertexFormatBuf[i];

            if (!(this->m_primVertexMask & (1 << i)) || !buf) {
                continue;
            }

            uint32_t stream = 0;

            while (stream < state.streamCount && state.streams[stream] != buf) {
                stream++;
            }

            if (stream == state.streamCount) {
                if (stream == DrawState::MAX_STREAMS) {
                    continue;
                }

                state.streams[stream] = buf;
                state.streamStrides[stream] = 0;
                state.streamCount++;
            }

            // A stream's vertex is its attributes, one after the other.
            const CGxVertexAttrib& attrib = this->m_primVertexFormatAttrib[i];
            const uint32_t location = ATTRIBUTE_LOCATIONS[i];
            state.streamStrides[stream] += s_attribSize[attrib.m_type];
            byLocation[location] = { static_cast<uint8_t>(location), static_cast<uint8_t>(stream), static_cast<uint16_t>(attrib.m_offset), ATTRIBUTE_FORMATS[attrib.m_type] };
            bound |= 1u << location;

            if (i >= GxVA_TexCoord0) {
                components[i - GxVA_TexCoord0] = s_attribComponents[attrib.m_type];
            }
        }
    }

    PipelineDesc& pipeline = state.pipeline;
    uint32_t count = 0;
    bool changed = false;

    for (uint32_t location = 0; location < GXVK_INPUTS; location++) {
        // An input without data is left out: the pipeline has it read zeros.
        if (!(inputs & bound & (1u << location))) {
            continue;
        }

        const VertexAttribute& attribute = byLocation[location];

        if (!(pipeline.attributes[count] == attribute)) {
            pipeline.attributes[count] = attribute;
            changed = true;
        }

        count++;
    }

    for (uint32_t i = count; i < pipeline.attributeCount; i++) {
        pipeline.attributes[i] = {};
    }

    if (changed || pipeline.attributeCount != count) {
        pipeline.attributeCount = count;
        state.dirty |= DrawState::DIRTY_PIPELINE;
    }

    // The fixed function's key names the inputs there are.
    memcpy(state.texcoordComponents, components, sizeof(components));
    state.layoutFormat = this->m_primVertexFormat;
    state.dirty |= DrawState::DIRTY_FIXED_KEY;
    state.dirty &= ~DrawState::DIRTY_LAYOUT;
    this->m_primVertexDirty = 0;
}

/**
 * Asks for the words of the stages the pixel program samples. May record uploads, and close the pass.
 *
 * As with Direct3D 9, a stage without a texture reads as opaque black in a pixel program, and as white in the fixed function.
 */
void CGxDeviceVulkan::ISyncTextures() {
    DrawState& state = *this->m_drawState;
    const uint32_t samplers = state.pixelShader ? state.samplers : state.fixedSamplers;
    const bool black = state.pixelShader != nullptr;

    if (state.emptyIsBlack != black) {
        state.emptyIsBlack = black;
        state.dirtyTextures |= state.emptyStages;
    }

    uint32_t stages = state.dirtyTextures & samplers;
    state.dirtyTextures &= ~stages;

    while (stages) {
        const uint32_t stage = static_cast<uint32_t>(std::countr_zero(stages));
        stages &= stages - 1;
        CGxTex* texId = static_cast<CGxTex*>(this->m_appRenderStates[GxRs_Texture0 + stage].mValue.m_data.p);
        uint32_t word = this->ITexStageWord(texId);
        const bool empty = !(word & ((1u << GXVK_STAGE_SAMPLER_SHIFT) - 1));

        if (empty) {
            word |= black ? Bindless::BLACK_SLOT : 0;
            state.emptyStages |= 1u << stage;
        } else {
            state.emptyStages &= ~(1u << stage);
        }

        if (state.push.stages[stage] == word) {
            continue;
        }

        state.Push(state.push.stages[stage], word);

        if (empty) {
            continue;
        }

        // Filling the texture may have given it another image: every stage it is bound to follows.
        for (uint32_t other = 0; other < 16; other++) {
            if (this->m_appRenderStates[GxRs_Texture0 + other].mValue.m_data.p == texId) {
                state.Push(state.push.stages[other], word);
                state.emptyStages &= ~(1u << other);
            }
        }
    }
}

/**
 * Has the slices of a stage's registers forget what changed in the shadow constants since the last draw.
 */
static void TakeChangedConstants(CGxDeviceVulkan::DrawState& state, uint32_t stage, ShadowConstants& shadow) {
    if (shadow.dirtyMin > shadow.dirtyMax) {
        return;
    }

    CGxDeviceVulkan::DrawState::Registers& registers = state.registers[stage];
    registers.rows = registers.rows < shadow.dirtyMin ? registers.rows : shadow.dirtyMin;

    if (!stage) {
        if (shadow.dirtyMin < GXVK_BONE_REGISTER) {
            state.boneRegisters.address = 0;
        }

        if (shadow.dirtyMax >= GXVK_BONE_REGISTERS_END) {
            state.boneRegisters.aboveBones = 0;
        }
    }

    shadow.dirtyMin = 255;
    shadow.dirtyMax = 0;
}

/**
 * Writes the clip planes of a vertex program after its registers.
 */
static void WriteClipPlanes(CGxDeviceVulkan& device, uint8_t* registers) {
    C4Plane* planes = reinterpret_cast<C4Plane*>(registers + GXVK_REGISTER_BYTES);
    const uint32_t mask = device.m_appRenderStates[GxRs_ClipPlaneMask].mValue.m_data.u[0];

    for (uint32_t i = 0; i < GXVK_CLIP_PLANES; i++) {
        if (mask & (1u << i)) {
            memcpy(&planes[i], &device.m_clipPlane[i], sizeof(C4Plane));
        } else {
            memset(&planes[i], 0, sizeof(C4Plane));
        }
    }
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/**
 * Debug feature: names the first register a program reads that nobody ever set; it holds FLT_MAX. Once is enough: a register
 * that was set stays set.
 */
static void CheckUnsetRegisters(CGxDeviceVulkan& device, uint32_t stage) {
    CGxDeviceVulkan::DrawState::Shader& shader = stage ? *device.m_drawState->pixelShader : *device.m_drawState->vertexShader;
    const ShadowConstants& shadow = CGxDevice::s_shadowConstants[stage ? 0 : 1];

    for (uint32_t i = 0; i < GXVK_FLOAT_REGISTERS && !shader.unsetChecked; i++) {
        if ((shader.translation.floatReads[i / 64] >> (i % 64) & 1) && shadow.constants[i * 4] == FLT_MAX) {
            const CGxShader* gxShader = static_cast<const CGxShader*>(device.m_appRenderStates[stage ? GxRs_PixelShader : GxRs_VertexShader].mValue.m_data.p);
            CGxDevice::Log("CGxDeviceVulkan: %s shader %s reads c%u, which nobody set", stage ? "pixel" : "vertex", gxShader->m_key.m_str ? gxShader->m_key.m_str : "?", i);
            break;
        }
    }

    shader.unsetChecked = true;
}
#endif

/**
 * Gives a translated program its registers: the shadow constants it reads, copied again when one of them changed or
 * when the program reads more of them than the last copy holds.
 *
 * A vertex program that clips has its planes after its registers: they change with the model, like the registers, and
 * the push constants have no room for them beside a fixed function pixel stage's key.
 *
 * @param stage  0 for the vertex program, 1 for the pixel program
 */
bool CGxDeviceVulkan::ISyncRegisters(uint32_t stage, uint32_t rows) {
    DrawState::Registers& registers = this->m_drawState->registers[stage];
    ShadowConstants& shadow = CGxDevice::s_shadowConstants[stage ? 0 : 1];

    TakeChangedConstants(*this->m_drawState, stage, shadow);
    const bool clip = !stage && this->m_drawState->clipPlanes;

#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckUnsetRegisters(*this, stage);
#endif

    if (rows > registers.rows || (clip && !registers.clipPlanes)) {
        const uint32_t bytes = rows * 4 * sizeof(float);
        const Slice slice = this->m_frames.Upload(clip ? GXVK_CLIPPED_REGISTER_BYTES : bytes, 16);

        if (!slice.data) {
            return false;
        }

        memcpy(slice.data, shadow.constants, bytes);

        if (clip) {
            WriteClipPlanes(*this, slice.data);
        }

        registers.address = slice.address;
        registers.rows = rows;
        registers.clipPlanes = clip;
    }

    GxVk::Push& push = this->m_drawState->push;
    this->m_drawState->Push(stage ? push.pixelRegisters : push.vertexRegisters, static_cast<uint64_t>(registers.address));
    return true;
}

/**
 * The registers of a vertex program that reads its bones in the bone buffer: what is below the bones, where the buffer is,
 * and what the program reads above them. The model does not change them, so that a draw often finds them as they were.
 */
bool CGxDeviceVulkan::ISyncBoneRegisters() {
    DrawState& state = *this->m_drawState;
    DrawState::BoneRegisters& registers = state.boneRegisters;
    ShadowConstants& shadow = CGxDevice::s_shadowConstants[1];
    TakeChangedConstants(state, 0, shadow);

#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckUnsetRegisters(*this, 0);
#endif

    const BonePlaces places = this->m_world->Tables().BonesForDraw();
    const uint32_t aboveBones = state.vertexShader->aboveBones;
    const bool clip = state.clipPlanes != 0;

    if (!registers.address || registers.places.rows != places.rows || registers.places.instances != places.instances || aboveBones > registers.aboveBones || (clip && !registers.clipPlanes)) {
        constexpr uint32_t ROW = 4 * sizeof(float);
        const uint32_t rows = aboveBones ? aboveBones : GXVK_BONE_REGISTER + 1;
        const Slice slice = this->m_frames.Upload(clip ? GXVK_CLIPPED_REGISTER_BYTES : rows * ROW, 16);

        if (!slice.data) {
            return false;
        }

        memcpy(slice.data, shadow.constants, GXVK_BONE_REGISTER * ROW);
        memcpy(slice.data + GXVK_BONE_REGISTER * ROW, &places, sizeof(places));

        if (aboveBones) {
            memcpy(slice.data + GXVK_BONE_REGISTERS_END * ROW, &shadow.constants[GXVK_BONE_REGISTERS_END * 4], (aboveBones - GXVK_BONE_REGISTERS_END) * ROW);
        }

        if (clip) {
            WriteClipPlanes(*this, slice.data);
        }

        registers.address = slice.address;
        registers.places = places;
        registers.aboveBones = aboveBones;
        registers.clipPlanes = clip;
    }

    state.Push(state.push.vertexRegisters, static_cast<uint64_t>(registers.address));
    return true;
}

/**
 * Finds the vertex buffers and binds those that moved. With one stream, the binding stays at the start of its pool and
 * the draw's own vertex offset says where the buffer is, so that the draws of a pool share it.
 */
bool CGxDeviceVulkan::ISyncVertexBuffers(VkCommandBuffer commands) {
    DrawState& state = *this->m_drawState;
    DrawState::Bound& bound = state.bound;
    VkBuffer buffers[DrawState::MAX_STREAMS];
    VkDeviceSize offsets[DrawState::MAX_STREAMS];
    VkDeviceSize strides[DrawState::MAX_STREAMS];
    const uint32_t count = state.streamCount;

    if (this->m_primVertexFormat < GxVertexBufferFormats_Last) {
        state.streams[0] = this->m_primVertexBuf;
    }

    for (uint32_t i = 0; i < count; i++) {
        const BufferPlace place = this->IBufPlace(state.streams[i]);

        if (!place.buffer) {
            return false;
        }

        buffers[i] = place.buffer;
        offsets[i] = place.offset;
        strides[i] = state.streamStrides[i];
    }

    state.vertexOffset = 0;

    if (count == 1 && strides[0]) {
        state.vertexOffset = static_cast<int32_t>(offsets[0] / strides[0]);
        offsets[0] %= strides[0];
    }

    if (count && (memcmp(bound.vertexBuffers, buffers, count * sizeof(VkBuffer)) || memcmp(bound.vertexOffsets, offsets, count * sizeof(VkDeviceSize)) || memcmp(bound.vertexStrides, strides, count * sizeof(VkDeviceSize)))) {
        vkCmdBindVertexBuffers2(commands, 0, count, buffers, offsets, nullptr, strides);
        memcpy(bound.vertexBuffers, buffers, count * sizeof(VkBuffer));
        memcpy(bound.vertexOffsets, offsets, count * sizeof(VkDeviceSize));
        memcpy(bound.vertexStrides, strides, count * sizeof(VkDeviceSize));
    }

    return true;
}

/**
 * The viewport in pixels. The back buffer's counts from the bottom, a texture's from the top. The half pixel makes pixel
 * centres those of Direct3D 9.
 */
VkViewport CGxDeviceVulkan::IViewport() {
    const ViewportRect rect(this->m_viewport, this->m_targets.width, this->m_targets.height, this->m_targets.backBuffer);
    const VkViewport viewport = { rect.x + 0.5f, rect.y + 0.5f, rect.width, rect.height, this->m_viewport.z.l, this->m_viewport.z.h };
    return viewport;
}

/**
 * The pixels a draw may write: those of the viewport, and of the client's scissor when it is on. Direct3D 9 never draws out
 * of the viewport. Here the half pixel lets a primitive that is larger than it reach one more column and one more row, and
 * a point spills over its edge.
 */
VkRect2D CGxDeviceVulkan::IScissor() {
    const VkRect2D clip = ViewportRect(this->m_viewport, this->m_targets.width, this->m_targets.height, this->m_targets.backBuffer).Clip(this->m_targets.width, this->m_targets.height);

    if (!this->m_appRenderStates[GxRs_ScissorTest].mValue.m_data.i[0]) {
        return clip;
    }

    const float width = static_cast<float>(this->m_targets.width);
    const float height = static_cast<float>(this->m_targets.height);
    int32_t left = static_cast<int32_t>(this->m_scissorRect.minX * width + 0.5f);
    int32_t right = static_cast<int32_t>(this->m_scissorRect.maxX * width + 1.0f);
    int32_t top;
    int32_t bottom;

    if (this->m_targets.backBuffer) {
        top = static_cast<int32_t>((1.0f - this->m_scissorRect.maxY) * height + 0.5f);
        bottom = static_cast<int32_t>(1.0f + (1.0f - this->m_scissorRect.minY) * height);
    } else {
        top = static_cast<int32_t>(this->m_scissorRect.minY * height + 0.5f);
        bottom = static_cast<int32_t>(1.0f + this->m_scissorRect.maxY * height);
    }

    const int32_t clipRight = clip.offset.x + static_cast<int32_t>(clip.extent.width);
    const int32_t clipBottom = clip.offset.y + static_cast<int32_t>(clip.extent.height);
    left = std::clamp(left, clip.offset.x, clipRight);
    top = std::clamp(top, clip.offset.y, clipBottom);
    right = std::clamp(right, left, clipRight);
    bottom = std::clamp(bottom, top, clipBottom);
    return { { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
}

/**
 * Follows the targets, the viewport and the scissor of the client: before what is drawn, and before the pass is opened.
 */
void CGxDeviceVulkan::ISyncArea() {
    DrawState& state = *this->m_drawState;

    if (!this->m_inPass) {
        this->ISyncTargets();
    }

    if (this->m_viewportDirty) {
        this->m_viewportDirty = 0;
        state.dirty |= DrawState::DIRTY_VIEWPORT | DrawState::DIRTY_SCISSOR | DrawState::DIRTY_FIXED_VERTEX;
    }

    if (this->m_scissorRectDirty) {
        this->m_scissorRectDirty = 0;
        state.dirty |= DrawState::DIRTY_SCISSOR;
    }
}

/**
 * Records the viewport and the scissor when they differ from the command buffer's.
 */
void CGxDeviceVulkan::ISyncViewport(VkCommandBuffer commands) {
    DrawState& state = *this->m_drawState;
    DrawState::Bound& bound = state.bound;

    if (state.dirty & DrawState::DIRTY_VIEWPORT) {
        const VkViewport viewport = this->IViewport();

        if (!bound.dynamic || Differs(bound.viewport, viewport)) {
            vkCmdSetViewport(commands, 0, 1, &viewport);
            bound.viewport = viewport;
        }
    }

    if (state.dirty & DrawState::DIRTY_SCISSOR) {
        const VkRect2D scissor = this->IScissor();

        if (!bound.dynamic || Differs(bound.scissor, scissor)) {
            vkCmdSetScissor(commands, 0, 1, &scissor);
            bound.scissor = scissor;
        }
    }

    state.dirty &= ~(DrawState::DIRTY_VIEWPORT | DrawState::DIRTY_SCISSOR);
}

/**
 * Records the dynamic states that differ from the command buffer's; all of them on a new one.
 */
void CGxDeviceVulkan::ISyncDynamicStates(VkCommandBuffer commands, VkPrimitiveTopology topology) {
    DrawState& state = *this->m_drawState;
    DrawState::Bound& bound = state.bound;
    bound.SetTopology(commands, topology);

    if (!(state.dirty & DrawState::DIRTY_DYNAMIC)) {
        return;
    }

    this->ISyncViewport(commands);

    if (state.dirty & DrawState::DIRTY_CULL) {
        bound.SetCulling(commands, this->m_appMasterEnables & (1 << GxMasterEnable_Culling) ? this->m_appRenderStates[GxRs_Culling].mValue.m_data.i[0] : 0);
    }

    if (state.dirty & DrawState::DIRTY_DEPTH) {
        const bool test = (this->m_appMasterEnables & (1 << GxMasterEnable_DepthTest)) && this->m_appRenderStates[GxRs_DepthTest].mValue.m_data.i[0];
        const bool write = (this->m_appMasterEnables & (1 << GxMasterEnable_DepthWrite)) && this->m_appRenderStates[GxRs_DepthWrite].mValue.m_data.i[0];
        bound.SetDepth(commands, test, write, static_cast<EGxCmp>(this->m_appRenderStates[GxRs_DepthFunc].mValue.m_data.i[0]));
    }

    if (state.dirty & DrawState::DIRTY_BIAS) {
        bound.SetDepthBias(commands, this->m_caps.m_depthBias ? -this->m_appRenderStates[GxRs_PolygonOffset].mValue.m_data.f[0] * this->m_vk.m_depthSteps : 0.0f, this->m_depthSlopeBias, this->m_vk.m_features.exactDepthBias);
    }

    if (state.dirty & DrawState::DIRTY_BLEND_FACTOR) {
        // Direct3D 9 takes the factor as a colour of 8 bits a channel.
        const float factor = static_cast<float>(static_cast<uint32_t>(this->m_appRenderStates[GxRs_BlendFactor].mValue.m_data.f[0] * 255.0f) & 0xFF) * (1.0f / 255.0f);
        bound.SetBlendFactor(commands, factor);
    }

    bound.dynamic = true;
    state.dirty &= ~DrawState::DIRTY_DYNAMIC;
}

/**
 * In three parts: the client's states become the pipeline's description and the push constants; then everything that may
 * record an upload or close the pass; then, in the pass, the commands for what differs from the command buffer's state.
 */
bool CGxDeviceVulkan::IStateSync(EGxPrim primType, bool indexed) {
    DrawState& state = *this->m_drawState;

    // First: opening a command buffer forgets what the last one had.
    const VkCommandBuffer commands = this->m_frames.Commands();
    const bool hwFixedVertex = !this->m_hwRenderStates[GxRs_VertexShader].m_data.p;

    this->IRsSync(0);

    this->ISyncArea();

    if (this->m_clipPlaneMask) {
        this->m_clipPlaneMask = 0;
        state.ClipPlanesChanged();
        state.dirty |= DrawState::DIRTY_FIXED_VERTEX;
    }

    if (state.dirty & (DrawState::DIRTY_PROGRAMS | DrawState::DIRTY_VARIANTS)) {
        this->ISyncPrograms();
    }

    if (hwFixedVertex || !state.vertexShader) {
        this->ISyncFixedTransforms();
    }

    if (state.refused) {
        return false;
    }

    if ((state.dirty & DrawState::DIRTY_LAYOUT) || state.layoutFormat != this->m_primVertexFormat || (this->m_primVertexDirty && this->m_primVertexFormat == GxVertexBufferFormats_Last)) {
        this->ISyncLayout();
    }

    if (!state.streamCount) {
        return false;
    }

    if (state.dirty & DrawState::DIRTY_POINT_LIMITS) {
        const float least = std::clamp(this->m_appRenderStates[GxRs_PointScaleMin].mValue.m_data.f[0], 0.0f, 4095.0f);
        const float greatest = std::clamp(this->m_appRenderStates[GxRs_PointScaleMax].mValue.m_data.f[0], least, 4095.0f);
        state.Push(state.push.fixedState[GXVK_FIXED_WORD_POINT_LIMITS], static_cast<uint32_t>(least * 16.0f + 0.5f) | static_cast<uint32_t>(greatest * 16.0f + 0.5f) << 16);
        state.dirty &= ~DrawState::DIRTY_POINT_LIMITS;
    }

    if (this->m_appMasterEnables != this->m_hwMasterEnables) {
        const bool fill = (this->m_appMasterEnables & (1 << GxMasterEnable_PolygonFill)) || !this->m_vk.m_features.fillModeNonSolid;
        SetPipeline(state, state.pipeline.polygonMode, fill ? VK_POLYGON_MODE_FILL : VK_POLYGON_MODE_LINE);
        this->m_hwMasterEnables = this->m_appMasterEnables;
    }

    if (state.dirty & DrawState::DIRTY_BLEND) {
        const uint32_t mode = this->m_appRenderStates[GxRs_BlendingMode].mValue.m_data.u[0];
        const uint32_t mask = this->m_appMasterEnables & (1 << GxMasterEnable_ColorWrite) ? this->m_appRenderStates[GxRs_ColorWrite].mValue.m_data.u[0] : 0;
        const bool blend = Blends(mode);
        // The client's masks have green and blue the other way round.
        const VkColorComponentFlags writeMask = (mask & 0x1 ? VK_COLOR_COMPONENT_R_BIT : 0) | (mask & 0x4 ? VK_COLOR_COMPONENT_G_BIT : 0) | (mask & 0x2 ? VK_COLOR_COMPONENT_B_BIT : 0) | (mask & 0x8 ? VK_COLOR_COMPONENT_A_BIT : 0);
        SetPipeline(state, state.pipeline.blend, blend);
        SetPipeline(state, state.pipeline.source, blend ? SOURCE_BLENDS[mode] : VK_BLEND_FACTOR_ONE);
        SetPipeline(state, state.pipeline.destination, blend ? DESTINATION_BLENDS[mode] : VK_BLEND_FACTOR_ZERO);
        SetPipeline(state, state.pipeline.writeMask, writeMask);
        state.dirty &= ~DrawState::DIRTY_BLEND;
    }

    SetPipeline(state, state.pipeline.topology, s_topologyClass[primType]);

    if ((!state.vertexShader || !state.pixelShader) && (state.dirty & DrawState::DIRTY_FIXED_KEY)) {
        this->ISyncFixedPrograms();
    }

    if (!state.pipeline.vertex || !state.pipeline.pixel) {
        return false;
    }

    if (!(!state.vertexShader ? this->ISyncFixedVertex() : state.bones ? this->ISyncBoneRegisters() : this->ISyncRegisters(0, state.vertexShader->floatRows))) {
        return false;
    }

    if (!(state.pixelShader ? this->ISyncRegisters(1, state.pixelShader->translation.floatRows) : this->ISyncFixedPixel())) {
        return false;
    }

    if (state.dirty & DrawState::DIRTY_PIPELINE) {
        state.pipelineHandle = state.pipelines.Get(state.pipeline);
        state.dirty &= ~DrawState::DIRTY_PIPELINE;
    }

    if (!state.pipelineHandle) {
        return false;
    }

    this->ISyncTextures();

    if (!this->ISyncVertexBuffers(commands)) {
        return false;
    }

    if (indexed) {
        if (!this->m_primIndexBuf) {
            return false;
        }

        const BufferPlace place = this->IBufPlace(this->m_primIndexBuf);

        if (!place.buffer) {
            return false;
        }

        this->m_primIndexDirty = 0;
        state.firstIndex = static_cast<uint32_t>(place.offset >> 1);
        state.BindIndexBuffer(commands, place.buffer, 0);
    }

    this->IPassBegin();

    if (!this->m_inPass) {
        return false;
    }

    state.bound.SetPipeline(commands, state.pipelineHandle);

    if (state.pushMin < state.pushMax) {
        vkCmdPushConstants(commands, this->m_bindless.Layout(), DrawState::PUSH_STAGES, state.pushMin, state.pushMax - state.pushMin, reinterpret_cast<const uint8_t*>(&state.push) + state.pushMin);
        state.pushMin = sizeof(GxVk::Push);
        state.pushMax = 0;
        state.bound.world.tables.address = 0;
    }

    this->ISyncDynamicStates(commands, s_topology[indexed][primType]);
    return true;
}
