#include <cstdint>
#include <cstring>
#include <string>
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/shader-effects/Types.h"

using namespace GxVk;

struct TextureOp {
    uint32_t op;
    uint32_t arg1;
    uint32_t arg2;
};

static const TextureOp s_texOp[GxTexOps_Last] = {
    { GXVK_OP_MODULATE, GXVK_ARG_TEXTURE, GXVK_ARG_CURRENT },
    { GXVK_OP_MODULATE2X, GXVK_ARG_TEXTURE, GXVK_ARG_CURRENT },
    { GXVK_OP_ADD, GXVK_ARG_TEXTURE, GXVK_ARG_CURRENT },
    { GXVK_OP_SELECTARG2, GXVK_ARG_TEXTURE, GXVK_ARG_CURRENT },
    { GXVK_OP_BLENDCURRENTALPHA, GXVK_ARG_CURRENT, GXVK_ARG_TEXTURE },
    { GXVK_OP_BLENDDIFFUSEALPHA, GXVK_ARG_TEXTURE, GXVK_ARG_CURRENT },
};

static const uint32_t s_generation[GxTexGens_Last] = { GXVK_FIXED_GEN_PASSTHRU, GXVK_FIXED_GEN_POSITION, GXVK_FIXED_GEN_POSITION, GXVK_FIXED_GEN_POSITION, GXVK_FIXED_GEN_REFLECTION, GXVK_FIXED_GEN_NORMAL, GXVK_FIXED_GEN_REFLECTION };

/// How far a light reaches.
static const float s_lightRange = 10000.0f;

/// The bits of a stage's alpha word the vertex program reads: its coordinates and their transform.
static const uint32_t s_coordinateBits = (7u << GXVK_FIXED_TEXCOORD_SET_SHIFT) | (7u << GXVK_FIXED_TEXCOORD_GEN_SHIFT) | (7u << GXVK_FIXED_TRANSFORM_COUNT_SHIFT) | GXVK_FIXED_PROJECTED;
/// Of those, the ones the pixel program reads too, when the coordinates are projected.
static const uint32_t s_projectionBits = (7u << GXVK_FIXED_TRANSFORM_COUNT_SHIFT) | GXVK_FIXED_PROJECTED;

static Float4 Color(uint32_t argb) {
    const float scale = 1.0f / 255.0f;
    return { ((argb >> 16) & 0xFF) * scale, ((argb >> 8) & 0xFF) * scale, (argb & 0xFF) * scale, (argb >> 24) * scale };
}

static Float4 Vector(const C3Vector& v, float w) {
    return { v.x, v.y, v.z, w };
}

static void Copy(FixedMatrix& destination, const C44Matrix& source) {
    static_assert(sizeof(FixedMatrix) == sizeof(C44Matrix));
    memcpy(&destination, &source, sizeof(FixedMatrix));
}

/**
 * The program of a key, specialized for it: the keys are few, and the driver folds every branch on them.
 *
 * @param general  set when there are too many keys: the program reads the draw's key from the push constants
 */
static const Program* FindProgram(CGxDeviceVulkan& device, bool pixel, const uint32_t words[GXVK_FIXED_WORDS], bool& general) {
    CGxDeviceVulkan::DrawState& state = *device.m_drawState;
    CGxDeviceVulkan::DrawState::FixedPrograms& fixed = pixel ? state.fixedPixelPrograms : state.fixedVertexPrograms;
    const size_t bytes = sizeof(uint32_t) * GXVK_FIXED_WORDS;
    general = false;

    if (fixed.last < fixed.programs.size() && !memcmp(fixed.programs[fixed.last].words, words, bytes)) {
        return fixed.programs[fixed.last].program;
    }

    for (size_t i = 0; i < fixed.programs.size(); i++) {
        if (!memcmp(fixed.programs[i].words, words, bytes)) {
            fixed.last = i;
            return fixed.programs[i].program;
        }
    }

    const std::span<const uint32_t> spirv = pixel ? FixedPixelProgram() : FixedVertexProgram();
    const char* entry = pixel ? FIXED_PIXEL_ENTRY : FIXED_VERTEX_ENTRY;

    if (fixed.programs.size() >= CGxDeviceVulkan::DrawState::MAX_FIXED_PROGRAMS) {
        if (!fixed.general) {
            fixed.general = device.m_pipelines.GetProgram(spirv.data(), spirv.size_bytes(), entry, nullptr, 0);
        }

        general = true;
        return fixed.general;
    }

    CGxDeviceVulkan::DrawState::FixedProgram made = {};
    memcpy(made.words, words, bytes);
    std::string why;

    if (CheckFixed(words, &why)) {
        uint32_t constants[GXVK_FIXED_SPEC_COUNT];
        FixedSpecialization(words, constants);
        made.program = device.m_pipelines.GetProgram(spirv.data(), spirv.size_bytes(), entry, constants, GXVK_FIXED_SPEC_COUNT);

        if (!made.program) {
            why = "refused by the driver";
        }
    }

    if (!made.program) {
        CGxDevice::Log("CGxDeviceVulkan: a fixed function %s program cannot be drawn: %s", pixel ? "pixel" : "vertex", why.c_str());
    }

    fixed.last = fixed.programs.size();
    fixed.programs.push_back(made);
    return made.program;
}

/**
 * Takes the matrices and lights that changed. A texture stage's matrix is made here with the texture shader
 * of this moment: a texture shader that changes later without its matrix is not seen, as on Direct3D 9.
 */
void CGxDeviceVulkan::ISyncFixedTransforms() {
    DrawState& state = *this->m_drawState;

    for (uint32_t i = GxXform_World; i <= GxXform_View; i++) {
        if (this->m_xforms[i].m_dirty) {
            this->m_xforms[i].m_dirty = 0;
            state.dirty |= DrawState::DIRTY_FIXED_VERTEX;
        }
    }

    for (uint32_t i = 0; i < 4; i++) {
        if (this->m_lights[i].m_flags) {
            this->m_lights[i].m_flags = 0;
            state.dirty |= DrawState::DIRTY_FIXED_KEY | DrawState::DIRTY_FIXED_VERTEX;
        }
    }

    const uint32_t stages = this->m_caps.m_numTmus < 8 ? static_cast<uint32_t>(this->m_caps.m_numTmus) : 8;

    for (uint32_t i = 0; i < stages; i++) {
        CGxMatrixStack& texGen = this->m_texGen[i];
        CGxMatrixStack& xform = this->m_xforms[i];

        if (!xform.m_dirty && !texGen.m_dirty) {
            continue;
        }

        DrawState::StageTransform& transform = state.transforms[i];
        transform.count = 0;
        transform.projected = false;

        switch (this->m_appRenderStates[GxRs_TextureShader0 + i].mValue.m_data.i[0]) {
            case 0:
                transform.matrix = texGen.m_mtx[texGen.m_level];

                if (!(texGen.m_flags[texGen.m_level] & CGxMatrixStack::F_Identity)) {
                    transform.count = 3;
                }

                break;

            case 1:
                transform.matrix = texGen.m_mtx[texGen.m_level] * xform.m_mtx[xform.m_level];

                if (this->m_appRenderStates[GxRs_TexGen0 + i].mValue.m_data.i[0]) {
                    transform.count = 3;
                } else {
                    // Two coordinates go through the matrix as (u, v, 1, 0): the translation is in the third row.
                    transform.count = 2;
                    transform.matrix.c0 = transform.matrix.d0;
                    transform.matrix.c1 = transform.matrix.d1;
                }

                break;

            case 2:
                transform.matrix = texGen.m_mtx[texGen.m_level] * xform.m_mtx[xform.m_level];
                transform.count = 3;
                transform.projected = true;
                break;

            default:
                break;
        }

        xform.m_dirty = 0;
        texGen.m_dirty = 0;
        state.dirty |= DrawState::DIRTY_FIXED_KEY | DrawState::DIRTY_FIXED_VERTEX;
    }
}

void CGxDeviceVulkan::ISyncFixedPrograms() {
    DrawState& state = *this->m_drawState;
    const auto value = [this](uint32_t which) -> const CGxStateBom& { return this->m_appRenderStates[which].mValue; };
    const bool fixedVertex = !state.vertexShader;
    const bool fixedPixel = !state.pixelShader;
    FixedDesc desc;

    const int32_t alphaRef = value(GxRs_AlphaRef).m_data.i[0];
    desc.alphaTest = alphaRef > 0;
    desc.alphaFunc = GXVK_COMPARE_GREATER_EQUAL;
    desc.alphaRef = alphaRef > 255 ? 255 : alphaRef > 0 ? static_cast<uint32_t>(alphaRef) : 0;
    desc.fog = (this->m_appMasterEnables & (1 << GxMasterEnable_Fog)) && value(GxRs_Fog).m_data.i[0];
    desc.specularAdd = value(GxRs_MatSpecularExp).m_data.f[0] > 0.0f && value(GxRs_MatSpecular).m_data.i[0];
    desc.pointSprite = value(GxRs_PointSprite).m_data.i[0] != 0;

    const uint32_t vertexMask = this->m_primVertexMask;
    desc.hasNormal = (vertexMask & (1 << GxVA_Normal)) != 0;
    desc.hasColor0 = (vertexMask & (1 << GxVA_Color0)) != 0;
    desc.hasColor1 = (vertexMask & (1 << GxVA_Color1)) != 0;

    // Without lighting, a material that is not white is shown by a white ambient light alone.
    const bool ambientOnly = !value(GxRs_Lighting).m_data.i[0] && !desc.hasColor0 && value(GxRs_MatDiffuse).m_data.u[0] != 0xFFFFFFFF;

    if (state.ambientOnly != ambientOnly) {
        state.ambientOnly = ambientOnly;
        state.dirty |= DrawState::DIRTY_FIXED_VERTEX;
    }

    desc.lighting = value(GxRs_Lighting).m_data.i[0] ? (this->m_appMasterEnables & (1 << GxMasterEnable_Lighting)) != 0 : state.ambientOnly;
    desc.normalizeNormals = value(GxRs_NormalizeNormals).m_data.i[0] != 0;
    desc.diffuseSource = GXVK_FIXED_SOURCE_MATERIAL;
    desc.ambientSource = GXVK_FIXED_SOURCE_MATERIAL;
    desc.specularSource = GXVK_FIXED_SOURCE_MATERIAL;
    desc.emissiveSource = GXVK_FIXED_SOURCE_MATERIAL;

    if (desc.lighting) {
        desc.specular = desc.specularAdd;

        if (desc.hasColor0) {
            switch (value(GxRs_ColorMaterial).m_data.i[0]) {
                case 0:
                    desc.diffuseSource = GXVK_FIXED_SOURCE_COLOR0;
                    desc.ambientSource = GXVK_FIXED_SOURCE_COLOR0;
                    break;

                case 1:
                    desc.specularSource = GXVK_FIXED_SOURCE_COLOR0;
                    break;

                case 2:
                    desc.emissiveSource = GXVK_FIXED_SOURCE_COLOR0;
                    break;

                default:
                    break;
            }
        }

        for (uint32_t i = 0; i < GXVK_FIXED_LIGHTS && !state.ambientOnly; i++) {
            if (this->m_lights[i].m_enable) {
                desc.lights[i] = this->m_lights[i].m_dir.w == 1.0f ? GXVK_FIXED_LIGHT_POINT : GXVK_FIXED_LIGHT_DIRECTIONAL;
            }
        }
    }

    desc.fogVertexMode = desc.fog ? GXVK_FOG_LINEAR : GXVK_FOG_NONE;
    desc.clipPlanes = value(GxRs_ClipPlaneMask).m_data.u[0] & ((1u << GXVK_FIXED_CLIP_PLANES) - 1);
    desc.pointScale = *reinterpret_cast<const C3Vector*>(value(GxRs_PointScaleAttenuation).m_data.f) != CGxDevice::s_pointScaleAttenuation;

    for (uint32_t i = 0; i < GXVK_FIXED_TEXCOORD_SETS; i++) {
        if (state.texcoordComponents[i]) {
            desc.texcoordSets |= 1u << i;
            desc.texcoordComponents[i] = state.texcoordComponents[i];
        }
    }

    // The stages run up to the first one without a texture; a translated pixel program may read every coordinate.
    state.fixedSamplers = 0;

    for (uint32_t i = 0; i < GXVK_FIXED_STAGES; i++) {
        const CGxTex* texId = static_cast<const CGxTex*>(value(GxRs_Texture0 + i).m_data.p);

        if (fixedPixel && !texId) {
            break;
        }

        FixedStage& stage = desc.stages[i];
        const uint32_t texGen = value(GxRs_TexGen0 + i).m_data.u[0];
        stage.generation = texGen < GxTexGens_Last ? s_generation[texGen] : GXVK_FIXED_GEN_PASSTHRU;
        stage.texcoordSet = stage.generation == GXVK_FIXED_GEN_PASSTHRU ? value(GxRs_TextureCoord0 + i).m_data.u[0] & 7 : 0;
        stage.transformCount = state.transforms[i].count;
        stage.projected = state.transforms[i].projected;

        if (fixedPixel) {
            const TextureOp& color = s_texOp[value(GxRs_ColorOp0 + i).m_data.u[0]];
            const TextureOp& alpha = s_texOp[value(GxRs_AlphaOp0 + i).m_data.u[0]];
            stage.colorOp = color.op;
            stage.colorArg1 = color.arg1;
            stage.colorArg2 = color.arg2;
            stage.alphaOp = alpha.op;
            stage.alphaArg1 = alpha.arg1;
            stage.alphaArg2 = alpha.arg2;
            stage.textureType = texId->m_target == GxTex_CubeMap ? GXVK_FIXED_TEXTURE_CUBE : GXVK_FIXED_TEXTURE_2D;
            state.fixedSamplers |= 1u << i;
        }
    }

    EncodeFixed(desc, state.fixedWords);

    // Each program's key keeps only what that program reads: two draws that differ in the rest share it.
    bool general = false;

    if (fixedVertex) {
        uint32_t words[GXVK_FIXED_WORDS] = {};
        words[GXVK_FIXED_WORD_VERTEX] = state.fixedWords[GXVK_FIXED_WORD_VERTEX];
        words[GXVK_FIXED_WORD_INPUT] = state.fixedWords[GXVK_FIXED_WORD_INPUT];

        for (uint32_t i = 0; i < GXVK_FIXED_STAGES; i++) {
            const uint32_t alpha = GXVK_FIXED_WORD_STAGE0 + 2 * i + 1;
            words[alpha] = state.fixedWords[alpha] & s_coordinateBits;
        }

        bool generalVertex;
        const Program* program = FindProgram(*this, false, words, generalVertex);
        general |= generalVertex;

        if (state.pipeline.vertex != program) {
            state.pipeline.vertex = program;
            state.dirty |= DrawState::DIRTY_PIPELINE;
        }
    }

    if (fixedPixel) {
        uint32_t words[GXVK_FIXED_WORDS] = {};
        words[GXVK_FIXED_WORD_PIXEL] = state.fixedWords[GXVK_FIXED_WORD_PIXEL];

        for (uint32_t i = 0; i < GXVK_FIXED_STAGES && (state.fixedSamplers & (1u << i)); i++) {
            const uint32_t color = GXVK_FIXED_WORD_STAGE0 + 2 * i;
            words[color] = state.fixedWords[color];
            words[color + 1] = state.fixedWords[color + 1] & ~s_coordinateBits;

            if (state.fixedWords[color + 1] & GXVK_FIXED_PROJECTED) {
                words[color + 1] |= state.fixedWords[color + 1] & s_projectionBits;
            }
        }

        bool generalPixel;
        const Program* program = FindProgram(*this, true, words, generalPixel);
        general |= generalPixel;

        if (state.pipeline.pixel != program) {
            state.pipeline.pixel = program;
            state.dirty |= DrawState::DIRTY_PIPELINE;
        }
    }

    if (general) {
        for (uint32_t i = 0; i < GXVK_FIXED_WORDS; i++) {
            // Not a word of the key: the point size limits are the draw's.
            if (i != GXVK_FIXED_WORD_POINT_LIMITS) {
                state.Push(state.push.fixedState[i], state.fixedWords[i]);
            }
        }
    }

    state.dirty &= ~DrawState::DIRTY_FIXED_KEY;
}

/**
 * Gives the fixed function vertex program its block of numbers, made again when one of them changed.
 */
bool CGxDeviceVulkan::ISyncFixedVertex() {
    DrawState& state = *this->m_drawState;

    if ((state.dirty & DrawState::DIRTY_FIXED_VERTEX) || !state.fixedVertexAddress) {
        const auto value = [this](uint32_t which) -> const CGxStateBom& { return this->m_appRenderStates[which].mValue; };
        const CGxMatrixStack& world = this->m_xforms[GxXform_World];
        const CGxMatrixStack& view = this->m_xforms[GxXform_View];
        FixedVertex block = {};
        Copy(block.world, world.m_mtx[world.m_level]);
        Copy(block.view, view.m_mtx[view.m_level]);
        Copy(block.projection, this->m_projNative);

        for (uint32_t i = 0; i < GXVK_FIXED_STAGES; i++) {
            Copy(block.texture[i], state.transforms[i].matrix);
        }

        block.diffuse = Color(value(GxRs_MatDiffuse).m_data.u[0]);
        block.ambient = block.diffuse;
        block.specular = Color(value(GxRs_MatSpecular).m_data.u[0]);
        block.emissive = Color(value(GxRs_MatEmissive).m_data.u[0]);
        block.power.x = value(GxRs_MatSpecularExp).m_data.f[0];

        if (state.ambientOnly) {
            block.globalAmbient = { 1.0f, 1.0f, 1.0f, 1.0f };
        }

        block.fog = { value(GxRs_FogStart).m_data.f[0], value(GxRs_FogEnd).m_data.f[0], 0.0f, 0.0f };
        block.pointSize = { state.pointSize, value(GxRs_PointScaleMin).m_data.f[0], value(GxRs_PointScaleMax).m_data.f[0], this->IViewport().height };
        block.pointScale = Vector(*reinterpret_cast<const C3Vector*>(value(GxRs_PointScaleAttenuation).m_data.f), 0.0f);

        for (uint32_t i = 0; i < GXVK_FIXED_CLIP_PLANES; i++) {
            block.clipPlanes[i] = Vector(this->m_clipPlane[i].n, this->m_clipPlane[i].d);
        }

        for (uint32_t i = 0; i < GXVK_FIXED_LIGHTS; i++) {
            const CGxApiLight& light = this->m_lights[i];

            if (!light.m_enable) {
                continue;
            }

            FixedLight& fixed = block.lights[i];
            fixed.diffuse = Vector(light.m_dirColor, 1.0f);
            fixed.specular = Vector(light.m_specColor, 0.0f);
            fixed.ambient = Vector(light.m_ambColor, 0.0f);
            fixed.position = { light.m_dir.x, light.m_dir.y, light.m_dir.z, 0.0f };
            fixed.direction = fixed.position;
            fixed.attenuation = { light.m_constantAttenuation, light.m_linearAttenuation, light.m_quadraticAttenuation, s_lightRange };
        }

        const Slice slice = this->m_frames.Upload(sizeof(FixedVertex), 16);

        if (!slice.data) {
            return false;
        }

        memcpy(slice.data, &block, sizeof(FixedVertex));
        state.fixedVertexAddress = slice.address;
        state.dirty &= ~DrawState::DIRTY_FIXED_VERTEX;
    }

    state.Push(state.push.vertexRegisters, static_cast<uint64_t>(state.fixedVertexAddress));
    return true;
}

/**
 * Gives the fixed function pixel program its block of numbers. No texture operation of the client reads the texture
 * factor or a stage's constant.
 */
bool CGxDeviceVulkan::ISyncFixedPixel() {
    DrawState& state = *this->m_drawState;

    if ((state.dirty & DrawState::DIRTY_FIXED_PIXEL) || !state.fixedPixelAddress) {
        const Slice slice = this->m_frames.Upload(sizeof(FixedPixel), 16);

        if (!slice.data) {
            return false;
        }

        FixedPixel block = {};
        block.textureFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
        block.fogColor = Color(this->m_appRenderStates[GxRs_FogColor].mValue.m_data.u[0]);
        memcpy(slice.data, &block, sizeof(FixedPixel));
        state.fixedPixelAddress = slice.address;
        state.dirty &= ~DrawState::DIRTY_FIXED_PIXEL;
    }

    state.Push(state.push.pixelRegisters, static_cast<uint64_t>(state.fixedPixelAddress));
    return true;
}
