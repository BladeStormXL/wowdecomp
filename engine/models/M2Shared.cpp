#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <new>
#include <typeinfo>
#include <vector>
#include "engine/models/M2Shared.h"
#include "engine/base/Handle.h"
#include "engine/base/Jobs.h"
#include "engine/base/SIMD.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2BoneError.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/ModelFileLoad.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelKeysLoad.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/ModelSkeletonFile.h"
#include "engine/models/ModelSurfaces.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/WorldFileNames.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/storm/storm.h"
#include "engine/math/CImVector.h"
#include "engine/platform/OsMemory.h"
#include "game/entities/units/Types.h"
/// CM2Shared::m_data and m_skinData of a file that has none. Nothing writes to them.
static M2Data s_noData;

static M2SkinProfile s_noSkin;

static uint32_t s_sequenceIndex = 0xFFFFFFFF;

static const EGxTexOp s_alphaOps[8] = { GxTexOp_PassThru, GxTexOp_Mod, GxTexOp_PassThru, GxTexOp_Add, GxTexOp_Mod2x, GxTexOp_PassThru, GxTexOp_PassThru, GxTexOp_PassThru };

static const EGxTexOp s_colorOps[8] = { GxTexOp_Mod, GxTexOp_Mod, GxTexOp_Decal, GxTexOp_Add, GxTexOp_Mod2x, GxTexOp_Fade, GxTexOp_Mod2x, GxTexOp_Add };

static uint8_t* s_sequenceData;

static uint32_t s_sequenceSize;

/// Frees the load of a read that was cancelled too late, once the thread that parses has let go of it.
static void FreeCancelledLoad(CAsyncObject* object) {
    const std::unique_ptr<ModelFileLoad> load(static_cast<ModelFileLoad*>(object->userParseArg));
    AsyncFileReadDestroyObject(object);
}

static void FreeCancelledKeys(CAsyncObject* object) {
    const std::unique_ptr<ModelKeysLoad> keys(static_cast<ModelKeysLoad*>(object->userParseArg));
    AsyncFileReadDestroyObject(object);
}

uint32_t CM2Shared::AddRef() {
    if (!this->m_refCount && this->m_cache) {
        if (this->m_freePrev) {
            *this->m_freePrev = this->m_freeNext;
        }

        if (this->m_freeNext) {
            this->m_freeNext->m_freePrev = this->m_freePrev;
        } else {
            this->m_cache->m_freeTail = this->m_freePrev;
        }

        this->m_freePrev = nullptr;
        this->m_freeNext = nullptr;
        this->m_freeTime = 0;
    }

    return ++this->m_refCount;
}

int32_t CM2Shared::CallbackWhenLoaded(CM2Model* model) {
    STORM_ASSERT(model);
    STORM_ASSERT(!model->m_callbackPrev);
    STORM_ASSERT(!model->m_callbackNext);
    STORM_ASSERT(m_callbackList != model);

    if (!(model->m_creationFlags & CM2Model::INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND)) {
        if ((this->m_flags & SHARED_FLAGS::FLAG_MODEL_LOADED) && (this->m_flags & SHARED_FLAGS::FLAG_SKIN_LOADED)) {
            model->InitializeLoaded();
            return 1;
        }

        model->LinkToCallbackListTail();
    }

    return 1;
}

void CM2Shared::LoadFailedCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    AsyncFileReadDestroyObject(shared->m_asyncObject);
    shared->m_asyncObject = nullptr;
}

#include "engine/models/M2DataInit.inl"

template <>
int32_t M2Init<M2Sequence>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Sequence>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Sequence) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2Sequence* sequence = &array[i];

        if (sequence->flags & M2Sequence::FLAGS::NON_LOOPING) {
            sequence->flags |= M2Sequence::FLAGS::SECONDARY_NON_LOOPING;
        }

        switch (sequence->id) {
            case ANIMATION_ID::ANIM_STAND:
            case ANIMATION_ID::ANIM_WALK:
            case ANIMATION_ID::ANIM_RUN:
            case ANIMATION_ID::ANIM_WALKBACKWARDS:
            case ANIMATION_ID::ANIM_SWIM_IDLE:
            case ANIMATION_ID::ANIM_SWIM:
            case ANIMATION_ID::ANIM_SWIM_LEFT:
            case ANIMATION_ID::ANIM_SWIM_RIGHT:
            case ANIMATION_ID::ANIM_SWIM_BACKWARDS:
            case ANIMATION_ID::ANIM_EMOTE_DANCE:
            case ANIMATION_ID::ANIM_STEALTH_WALK:
            case ANIMATION_ID::ANIM_STEALTH_STAND:
            case ANIMATION_ID::ANIM_SPRINT:
            case ANIMATION_ID::ANIM_STEALTH_RUN:
                sequence->flags &= ~M2Sequence::FLAGS::NON_LOOPING;
                break;
            default:
                break;
        }
    }

    return 1;
}

void CM2Shared::ConvertTextureCombosToValues() {
    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_textureCount == 2) {
            uint16_t* combos = &this->m_data->textureCombos[batch->m_textureComboIndex];
            uint16_t* transforms = &this->m_data->textureTransformCombos[batch->m_textureTransformComboIndex];
            uint8_t transform0 = transforms[0] == 0xFFFF ? 0 : static_cast<uint8_t>(transforms[0] + 1);
            uint8_t transform1 = transforms[1] == 0xFFFF ? 0 : static_cast<uint8_t>(transforms[1] + 1);
            batch->m_textureComboIndex = static_cast<uint16_t>((combos[0] & 0xFF) | (combos[1] << 8));
            batch->m_textureTransformComboIndex = static_cast<uint16_t>(transform0 | (transform1 << 8));
        } else {
            uint16_t combo = this->m_data->textureCombos[batch->m_textureComboIndex];
            uint16_t transform = this->m_data->textureTransformCombos[batch->m_textureTransformComboIndex];
            batch->m_textureComboIndex = combo;
            batch->m_textureTransformComboIndex = transform == 0xFFFF ? 0 : static_cast<uint16_t>(transform + 1);
        }
    }
}

static void ConvertTextureComboEntry(TextureComboList* list, int32_t adjust, uint16_t value) {
    uint16_t first = value & 0xFF;
    uint16_t second = value >> 8;

    if (adjust) {
        first = first ? first - 1 : 0xFFFF;
        second = second ? second - 1 : 0xFFFF;
    }

    uint32_t count = list->m_count;
    int32_t last = static_cast<int32_t>(count) - 1;

    for (int32_t i = 0; i < last; i++) {
        if (list->m_data[i] == first && list->m_data[i + 1] == second) {
            return;
        }
    }

    uint32_t index = count;

    for (int32_t i = 0; i < last; i += 2) {
        if (list->m_data[i] > first || (list->m_data[i] == first && list->m_data[i + 1] > second)) {
            index = i;
            break;
        }
    }

    if (count + 2 != count) {
        list->m_count = count + 2;
    }

    memmove(&list->m_data[index + 2], &list->m_data[index], sizeof(uint16_t) * (count - index));
    list->m_data[index] = first;
    list->m_data[index + 1] = second;
}

int32_t CM2Shared::SetIndices() {
    if (!this->m_indexPool) {
        this->m_indexPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Index, GxPoolUsage_Dynamic, sizeof(uint16_t) * this->m_skinData->indices.count, GxPoolHintBit_Unk1, this->m_fileNameWithoutPath);
        this->m_indexBuf = g_theGxDevicePtr->BufCreate(this->m_indexPool, sizeof(uint16_t), this->m_skinData->indices.count, 0);

        if (!this->m_indexPool || !this->m_indexBuf) {
            return 0;
        }
    }

    if (!this->m_indexBuf->m_hasData || !this->m_indexBuf->m_valid) {
        uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(this->m_indexBuf));

        if (!indices) {
            return 0;
        }

        int32_t sharedVertices = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;
        uint32_t indexStart = 0;

        for (uint32_t i = 0; i < this->m_skinData->skinSections.count; i++) {
            M2SkinSection* section = &this->m_skinSections[i];
            uint32_t start = this->m_skinData->skinSections[i].indexStart;
            uint16_t offset = sharedVertices ? 0 : static_cast<uint16_t>(-section->vertexStart);

            for (uint32_t j = 0; j < section->indexCount; j++) {
                indices[j] = offset + this->m_skinData->indices[start + j];
            }

            indices += section->indexCount;
            section->indexStart = static_cast<uint16_t>(indexStart);
            indexStart += section->indexCount;
        }

        CGxBuf* buf = this->m_indexBuf;
        g_theGxDevicePtr->BufUnlock(buf, 0);
        buf->m_hasData = 1;
    }

    g_theGxDevicePtr->PrimIndexPtr(this->m_indexBuf);

    return 1;
}

int32_t CM2Shared::SetVertices(uint32_t texCoordIndex) {
    if (!this->m_vertexPool) {
        this->m_vertexPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Vertex, GxPoolUsage_Static, sizeof(M2Vertex) * this->m_skinData->vertices.count, GxPoolHintBit_Unk1, this->m_fileNameWithoutPath);
        this->m_vertexBuf = g_theGxDevicePtr->BufCreate(this->m_vertexPool, sizeof(M2Vertex), this->m_skinData->vertices.count, 0);

        if (!this->m_vertexPool || !this->m_vertexBuf) {
            return 0;
        }
    }

    if (!CShaderEffect::s_enableShaders) {
        if (!this->m_vertexBuf->m_hasData || !this->m_vertexBuf->m_valid) {
            M2VertexPNT2* vertices = reinterpret_cast<M2VertexPNT2*>(g_theGxDevicePtr->BufLock(this->m_vertexBuf));

            if (!vertices) {
                return 0;
            }

            for (uint32_t i = 0; i < this->m_skinData->skinSections.count; i++) {
                M2SkinSection* section = &this->m_skinData->skinSections[i];
                uint32_t end = section->vertexStart + section->vertexCount;

                for (uint32_t j = section->vertexStart; j < end; j++) {
                    M2Vertex* source = &this->m_data->vertices[this->m_skinData->vertices[j]];
                    M2VertexPNT2* vertex = &vertices[j];
                    vertex->m_position = source->m_position;
                    vertex->m_normal = source->m_normal;
                    vertex->m_texcoord[0] = source->m_texcoord[texCoordIndex];
                    vertex->m_texcoord[1] = source->m_texcoord[texCoordIndex == 0];
                }
            }

            CGxBuf* buf = this->m_vertexBuf;
            g_theGxDevicePtr->BufUnlock(buf, 0);
            buf->m_hasData = 1;
        }

        GxPrimVertexPtr(this->m_vertexBuf, GxVBF_PNT2);

        return 1;
    }

    if (!this->m_vertexBuf->m_hasData || !this->m_vertexBuf->m_valid) {
        M2Vertex* vertices = reinterpret_cast<M2Vertex*>(g_theGxDevicePtr->BufLock(this->m_vertexBuf));

        if (!vertices) {
            return 0;
        }

        for (uint32_t i = 0; i < this->m_skinData->skinSections.count; i++) {
            M2SkinSection* section = &this->m_skinData->skinSections[i];
            uint32_t end = section->vertexStart + section->vertexCount;

            // The skin names a bone by its place in the section's palette, the program by its number in the model. A bone a
            // vertex has a weight for fits in a byte: M2FindBoneError refused the other files.
            for (uint32_t j = section->vertexStart; j < end; j++) {
                memcpy(&vertices[j], &this->m_data->vertices[this->m_skinData->vertices[j]], sizeof(M2Vertex));

                for (uint32_t k = 0; k < 4; k++) {
                    const uint32_t combo = section->boneComboIndex + this->m_skinData->bones[j].b[k];
                    vertices[j].m_indices.b[k] = combo < this->m_data->boneCombos.count ? static_cast<uint8_t>(this->m_data->boneCombos[combo]) : 0;
                }
            }
        }

        CGxBuf* buf = this->m_vertexBuf;
        g_theGxDevicePtr->BufUnlock(buf, 0);
        buf->m_hasData = 1;
    }

    GxPrimVertexPtr(this->m_vertexBuf, GxVBF_PBNT2);

    return 1;
}

CShaderEffect* CM2Shared::GetEffect(uint32_t textureCount, uint16_t shader, uint16_t textureCoordComboIndex) {
    uint32_t ops[2];
    ops[0] = (shader >> 4) & M2COMBINER_OP_MASK;
    ops[1] = shader & M2COMBINER_OP_MASK;

    const char* vertexShader;
    const char* pixelShader;

    if (textureCount == 1) {
        if (shader & (M2COMBINER_ENVMAP << 4)) {
            vertexShader = "Diffuse_Env";
        } else {
            vertexShader = "Diffuse_T2";

            if (!this->m_data->textureCoordCombos[textureCoordComboIndex]) {
                vertexShader = "Diffuse_T1";
            }
        }

        switch (ops[0]) {
            case M2COMBINER_OPAQUE:
                pixelShader = "Combiners_Opaque";
                break;
            case M2COMBINER_DECAL:
                pixelShader = "Combiners_Decal";
                break;
            case M2COMBINER_ADD:
                pixelShader = "Combiners_Add";
                break;
            case M2COMBINER_MOD2X:
                pixelShader = "Combiners_Mod2x";
                break;
            case M2COMBINER_FADE:
                pixelShader = "Combiners_Fade";
                break;
            default:
                pixelShader = "Combiners_Mod";
                break;
        }
    } else {
        if (shader & (M2COMBINER_ENVMAP << 4)) {
            vertexShader = (shader & M2COMBINER_ENVMAP) ? "Diffuse_Env_Env" : "Diffuse_Env_T2";
        } else {
            vertexShader = (shader & M2COMBINER_ENVMAP) ? "Diffuse_T1_Env" : "Diffuse_T1_T2";
        }

        switch (ops[0]) {
            case M2COMBINER_OPAQUE:
                switch (ops[1]) {
                    case M2COMBINER_OPAQUE:
                        pixelShader = "Combiners_Opaque_Opaque";
                        break;
                    case M2COMBINER_ADD:
                        pixelShader = "Combiners_Opaque_Add";
                        break;
                    case M2COMBINER_MOD2X:
                        pixelShader = "Combiners_Opaque_Mod2x";
                        break;
                    case M2COMBINER_MOD2X_NA:
                        pixelShader = "Combiners_Opaque_Mod2xNA";
                        break;
                    case M2COMBINER_ADD_NA:
                        pixelShader = "Combiners_Opaque_AddNA";
                        break;
                    default:
                        pixelShader = "Combiners_Opaque_Mod";
                        break;
                }
                break;
            case M2COMBINER_MOD:
                switch (ops[1]) {
                    case M2COMBINER_OPAQUE:
                        pixelShader = "Combiners_Mod_Opaque";
                        break;
                    case M2COMBINER_ADD:
                        pixelShader = "Combiners_Mod_Add";
                        break;
                    case M2COMBINER_MOD2X:
                        pixelShader = "Combiners_Mod_Mod2x";
                        break;
                    case M2COMBINER_MOD2X_NA:
                        pixelShader = "Combiners_Mod_Mod2xNA";
                        break;
                    case M2COMBINER_ADD_NA:
                        pixelShader = "Combiners_Mod_AddNA";
                        break;
                    default:
                        pixelShader = "Combiners_Mod_Mod";
                        break;
                }
                break;
            case M2COMBINER_ADD:
                if (ops[1] != M2COMBINER_MOD) {
                    return nullptr;
                }

                pixelShader = "Combiners_Add_Mod";
                break;
            case M2COMBINER_MOD2X:
                if (ops[1] == M2COMBINER_MOD) {
                    pixelShader = "Combiners_Mod_Mod2x";
                } else if (ops[1] == M2COMBINER_MOD2X) {
                    pixelShader = "Combiners_Mod2x_Mod2x";
                } else {
                    return nullptr;
                }
                break;
            default:
                return nullptr;
        }
    }

    char effectName[256];
    strcpy(effectName, vertexShader);
    strcat(effectName, pixelShader);

    CShaderEffect* effect = CShaderEffectManager::GetEffect(effectName);

    if (!effect) {
        effect = CShaderEffectManager::CreateEffect(effectName);
        effect->InitEffect(vertexShader, pixelShader);

        EGxTexOp colorOps[2];
        EGxTexOp alphaOps[2];

        for (uint32_t i = 0; i < textureCount; i++) {
            colorOps[i] = s_colorOps[ops[i]];
            alphaOps[i] = s_alphaOps[ops[i]];
        }

        effect->InitFixedFuncPass(colorOps, alphaOps, textureCount);
    }

    return effect;
}

ModelMaterials& CM2Shared::GetMaterials() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_flags & SHARED_FLAGS::FLAG_SKIN_LOADED);

    if (this->m_materials) {
        return *this->m_materials;
    }

    const M2Data& data = *this->m_data;
    const M2SkinProfile& skin = *this->m_skinData;
    std::vector<ModelBatchSurface> surfaces(skin.batches.count);
    const std::vector<uint64_t> shared = FindSharedSurfaces({ { skin.batches.Data(), skin.batches.count }, { skin.skinSections.Data(), skin.skinSections.count }, { skin.indices.Data(), skin.indices.count },
        { skin.vertices.Data(), skin.vertices.count }, { data.vertices.Data(), data.vertices.count } });
    // Past the end of a list the game reads what comes after it.
    const auto at = [](const M2Array<uint16_t>& list, uint32_t index) { return index < list.count ? list[index] : UINT16_MAX; };

    for (uint32_t i = 0; i < skin.batches.count; i++) {
        const M2Batch& batch = skin.batches[i];
        const M2Material& material = data.materials[batch.m_materialIndex];
        ModelSurface& surface = surfaces[i].surface;
        surface.shader = batch.m_shader;
        surface.textureCount = batch.m_textureCount;
        surface.secondCoordinates = batch.m_textureCount == 1 && at(data.textureCoordCombos, batch.m_textureCoordComboIndex) != 0;
        surface.blend = static_cast<M2BLEND>(material.m_blendMode);
        surface.materialFlags = material.m_flags;
        surfaces[i].shared = shared[i];

        // As CM2SceneRender::SetupTextures.
        for (uint32_t texture = 0; texture < std::min<uint32_t>(batch.m_textureCount, 2); texture++) {
            const uint32_t place = at(data.textureCombos, batch.m_textureComboIndex + texture);
            surfaces[i].textures[texture] = place < data.textures.count ? place : ModelBatchSurface::MISSING;
            surface.moves[texture] = at(data.textureTransformCombos, batch.m_textureTransformComboIndex + texture) < data.textureTransforms.count;
        }
    }

    this->m_materials = std::make_unique<ModelMaterials>(surfaces);
    return *this->m_materials;
}

void CM2Shared::DestroyBuffers() {
    if (this->m_indexBuf) {
        CGxBuf* buf = this->m_indexBuf;

        if (buf != g_theGxDevicePtr->BufStream(buf->m_pool->m_target, 0, 0)) {
            g_theGxDevicePtr->BufDestroy(buf);
        }

        this->m_indexBuf = nullptr;
    }

    if (this->m_indexPool) {
        g_theGxDevicePtr->PoolDestroy(this->m_indexPool);
        this->m_indexPool = nullptr;
    }

    if (this->m_vertexBuf) {
        CGxBuf* buf = this->m_vertexBuf;

        if (buf != g_theGxDevicePtr->BufStream(buf->m_pool->m_target, 0, 0)) {
            g_theGxDevicePtr->BufDestroy(buf);
        }

        this->m_vertexBuf = nullptr;
    }

    if (this->m_vertexPool) {
        g_theGxDevicePtr->PoolDestroy(this->m_vertexPool);
        this->m_vertexPool = nullptr;
    }
}

void CM2Shared::SubstituteSimpleShaders() {
    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_shader & M2Batch::SHADER_ID::SPECIAL) {
            continue;
        }

        M2Material* material = &this->m_data->materials[batch->m_materialIndex];

        if (!(this->m_data->flags & M2Data::FLAGS::HAS_TEXTURE_COMBINER_COMBOS)) {
            uint16_t coord = this->m_data->textureCoordCombos[batch->m_textureCoordComboIndex];
            uint16_t op = material->m_blendMode != M2BLEND_OPAQUE;

            if (coord > 2) {
                op |= M2COMBINER_ENVMAP;
            }

            batch->m_shader = op << 4;

            if (coord == 1) {
                batch->m_shader |= M2Batch::SHADER_ID::TEX_COORD_1;
            }
        } else {
            uint16_t combiner = batch->m_shader;
            uint32_t ops[2] = { M2COMBINER_OPAQUE, M2COMBINER_OPAQUE };
            batch->m_shader = 0;

            for (uint32_t j = 0; j < batch->m_textureCount; j++) {
                uint32_t op = this->m_data->textureCombinerCombos[combiner + j];

                if (j == 0 && material->m_blendMode == M2BLEND_OPAQUE) {
                    op = M2COMBINER_OPAQUE;
                }

                uint16_t coord = this->m_data->textureCoordCombos[batch->m_textureCoordComboIndex + j];
                ops[j] = op;

                if (coord > 2) {
                    ops[j] = op | M2COMBINER_ENVMAP;
                }

                if (coord == 1 && j + 1 == batch->m_textureCount) {
                    batch->m_shader |= M2Batch::SHADER_ID::TEX_COORD_1;
                }
            }

            batch->m_shader |= ops[1] | (ops[0] << 4);
        }
    }
}

template <>
int32_t M2Init<M2Texture>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Texture>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Texture) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        if (!M2Init(base, size, data, array[i].m_filename)) {
            return 0;
        }
    }

    return 1;
}

CShaderEffect* CM2Shared::GetEffect(M2Batch* batch) {
    STORM_ASSERT(batch);

    CShaderEffect* effect;

    if (!(batch->m_shader & M2Batch::SHADER_ID::SPECIAL)) {
        effect = this->GetEffect(batch->m_textureCount, batch->m_shader, batch->m_textureCoordComboIndex);
    } else {
        const char* vertexShader = nullptr;
        const char* pixelShader = nullptr;
        EGxTexOp colorOp = GxTexOp_Mod;
        EGxTexOp alphaOp = GxTexOp_Mod;

        switch (batch->m_shader & M2Batch::SHADER_ID::SPECIAL_INDEX_MASK) {
            case 0:
                return nullptr;
            case 1:
                pixelShader = "Combiners_Opaque_Mod2xNA_Alpha";
                vertexShader = "Diffuse_T1_Env";
                colorOp = GxTexOp_Mod;
                alphaOp = GxTexOp_PassThru;
                break;
            case 2:
                pixelShader = "Combiners_Opaque_AddAlpha";
                vertexShader = "Diffuse_T1_Env";
                colorOp = GxTexOp_Mod;
                alphaOp = GxTexOp_PassThru;
                break;
            case 3:
                pixelShader = "Combiners_Opaque_AddAlpha_Alpha";
                vertexShader = "Diffuse_T1_Env";
                colorOp = GxTexOp_Mod;
                alphaOp = GxTexOp_PassThru;
                break;
            default:
                break;
        }

        char effectName[256];
        strcpy(effectName, vertexShader);
        strcat(effectName, pixelShader);

        effect = CShaderEffectManager::GetEffect(effectName);

        if (effect) {
            return effect;
        }

        effect = CShaderEffectManager::CreateEffect(effectName);
        effect->InitEffect(vertexShader, pixelShader);
        effect->InitFixedFuncPass(&colorOp, &alphaOp, 1);
    }

    STORM_ASSERT(effect);

    if (!effect) {
        return this->GetEffect(batch->m_textureCount, 0x11, batch->m_textureCoordComboIndex);
    }

    return effect;
}

template <>
int32_t M2Init<M2Event>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Event>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Event) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        if (!M2Init(base, size, data, array[i].m_enabled)) {
            return 0;
        }
    }

    return 1;
}

void CM2Shared::ConvertTextureValuesToCombos() {
    uint32_t count = this->m_skinData->batches.count;

    TextureComboList combos;
    combos.m_data = static_cast<uint16_t*>(_alloca(sizeof(uint16_t) * 2 * count));
    combos.m_count = 0;

    TextureComboList transforms;
    transforms.m_data = static_cast<uint16_t*>(_alloca(sizeof(uint16_t) * 2 * count));
    transforms.m_count = 0;

    uint32_t materialIndex = 0xFFFFFFFF;

    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_materialIndex != materialIndex) {
            materialIndex = batch->m_materialIndex;

            if (batch->m_textureCount >= 2) {
                ConvertTextureComboEntry(&combos, 0, batch->m_textureComboIndex);
                ConvertTextureComboEntry(&transforms, 1, batch->m_textureTransformComboIndex);
            }
        }
    }

    materialIndex = 0xFFFFFFFF;

    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_materialIndex == materialIndex) {
            continue;
        }

        materialIndex = batch->m_materialIndex;

        if (batch->m_textureCount > 1) {
            continue;
        }

        uint16_t* combo = combos.m_data;
        uint16_t* combosEnd = combos.m_data + combos.m_count;

        while (combo != combosEnd && *combo != batch->m_textureComboIndex) {
            combo++;
        }

        if (combo == combosEnd) {
            new (&combos.m_data[combos.m_count++]) uint16_t(batch->m_textureComboIndex);
        }

        uint16_t transform = batch->m_textureTransformComboIndex ? batch->m_textureTransformComboIndex - 1 : 0xFFFF;
        uint16_t* entry = transforms.m_data;
        uint16_t* transformsEnd = transforms.m_data + transforms.m_count;

        while (entry != transformsEnd && *entry != transform) {
            entry++;
        }

        if (entry == transformsEnd) {
            new (&transforms.m_data[transforms.m_count++]) uint16_t(transform);
        }
    }

    uint32_t comboBytes = combos.m_count > this->m_data->textureCombos.count ? sizeof(uint16_t) * combos.m_count : 0;
    uint32_t transformBytes = transforms.m_count > this->m_data->textureTransformCombos.count ? sizeof(uint16_t) * transforms.m_count : 0;

    if (comboBytes || transformBytes) {
        uint32_t size = (this->m_fileSize + 15) & ~15u;
        M2Data* data = static_cast<M2Data*>(SIMD::AllocA16(size + comboBytes + transformBytes, __FILE__, __LINE__));
        memcpy(data, this->m_data, this->m_fileSize);
        SIMD::FreeA16(this->m_data);
        this->m_data = data;
        this->m_fileSize = size + comboBytes + transformBytes;
        uint8_t* tail = reinterpret_cast<uint8_t*>(data) + size;

        if (comboBytes) {
            data->textureCombos.Set(reinterpret_cast<uint16_t*>(tail));
            tail += comboBytes;
        }

        if (transformBytes) {
            data->textureTransformCombos.Set(reinterpret_cast<uint16_t*>(tail));
        }
    }

    memcpy(this->m_data->textureCombos.Data(), combos.m_data, sizeof(uint16_t) * combos.m_count);
    this->m_data->textureCombos.count = combos.m_count;

    memcpy(this->m_data->textureTransformCombos.Data(), transforms.m_data, sizeof(uint16_t) * transforms.m_count);
    this->m_data->textureTransformCombos.count = transforms.m_count;
}

void CM2Shared::AssignBatchTextureComboIndices() {
    uint32_t materialIndex = 0xFFFFFFFF;

    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_materialIndex == materialIndex) {
            continue;
        }

        materialIndex = batch->m_materialIndex;

        uint16_t transformIndex;

        if (batch->m_textureCount == 2) {
            M2Array<uint16_t>& combos = this->m_data->textureCombos;
            uint16_t first = batch->m_textureComboIndex & 0xFF;
            uint16_t second = batch->m_textureComboIndex >> 8;
            uint16_t comboIndex = 0;
            uint32_t j;

            for (j = 0; j < combos.count - 1; j++) {
                if (combos[j] == first && combos[j + 1] == second) {
                    break;
                }
            }

            if (j < combos.count - 1) {
                comboIndex = static_cast<uint16_t>(j);
            } else {
                DebugLog("Failed to fix up texture combo!\n");
            }

            batch->m_textureComboIndex = comboIndex;

            M2Array<uint16_t>& transforms = this->m_data->textureTransformCombos;
            uint16_t value = batch->m_textureTransformComboIndex;
            first = (value & 0xFF) ? (value & 0xFF) - 1 : 0xFFFF;
            second = (value >> 8) ? (value >> 8) - 1 : 0xFFFF;
            transformIndex = 0;

            for (j = 0; j < transforms.count - 1; j++) {
                if (transforms[j] == first && transforms[j + 1] == second) {
                    break;
                }
            }

            if (j < transforms.count - 1) {
                transformIndex = static_cast<uint16_t>(j);
            } else {
                DebugLog("Failed to fix up texture combo!\n");
            }
        } else {
            const uint16_t* entry = this->m_data->textureCombos.Data();
            const uint16_t* pastEntries = entry + this->m_data->textureCombos.count;

            while (entry != pastEntries && *entry != batch->m_textureComboIndex) {
                entry++;
            }

            STORM_ASSERT(entry != pastEntries);
            batch->m_textureComboIndex = static_cast<uint16_t>(entry - this->m_data->textureCombos.Data());

            uint16_t transform = batch->m_textureTransformComboIndex ? batch->m_textureTransformComboIndex - 1 : 0xFFFF;
            entry = this->m_data->textureTransformCombos.Data();
            pastEntries = entry + this->m_data->textureTransformCombos.count;

            while (entry != pastEntries && *entry != transform) {
                entry++;
            }

            STORM_ASSERT(entry != pastEntries);
            transformIndex = static_cast<uint16_t>(entry - this->m_data->textureTransformCombos.Data());
        }

        batch->m_textureTransformComboIndex = transformIndex;
    }
}

void CM2Shared::SubstituteSpecializedShaders() {
    M2SkinProfile* skinData = this->m_skinData;

    if (!skinData->indices.count) {
        return;
    }

    uint32_t layered;

    for (layered = 0; layered < skinData->batches.count; layered++) {
        if (skinData->batches[layered].m_materialLayer) {
            break;
        }
    }

    if (layered >= skinData->batches.count) {
        return;
    }

    int8_t state0 = 0;
    int8_t state1 = 0;

    this->ConvertTextureCombosToValues();

    M2Batch* base = nullptr;
    uint32_t materialIndex = 0xFFFFFFFF;
    bool sharedMaterials = false;
    bool combined = false;

    for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
        M2Batch* batch = &this->m_skinData->batches[i];

        if (batch->m_materialIndex == materialIndex) {
            sharedMaterials = true;
            continue;
        }

        uint32_t op = batch->m_shader & M2COMBINER_OP_MASK;
        M2Material* material = &this->m_data->materials[batch->m_materialIndex];
        materialIndex = batch->m_materialIndex;

        if (!batch->m_materialLayer) {
            state0 = 0;
            state1 = 0;

            if (batch->m_textureCount && material->m_blendMode == M2BLEND_OPAQUE) {
                batch->m_shader &= ~(M2COMBINER_OP_MASK << 4);
            }

            base = &this->m_skinData->batches[i];
        }

        switch (state0) {
            case 1:
                if ((material->m_blendMode == M2BLEND_ALPHA || material->m_blendMode == M2BLEND_ALPHA_KEY) && batch->m_textureCount == 1 && !((material->m_flags ^ this->m_data->materials[base->m_materialIndex].m_flags) & M2Material::FLAGS::UNLIT) && batch->m_textureComboIndex == (base->m_textureComboIndex & 0xFF) && this->m_data->textureWeightCombos[base->m_textureWeightComboIndex] == this->m_data->textureWeightCombos[batch->m_textureWeightComboIndex]) {
                    batch->m_shader = M2Batch::SHADER_ID::SPECIAL_COMBINED;
                    base->m_shader = M2Batch::SHADER_ID::SPECIAL_OPAQUE_MOD2XNA_ALPHA;
                    state0 = 3;
                    continue;
                }

                state0 = 0;
                [[fallthrough]];
            case 0:
                if (material->m_blendMode == M2BLEND_OPAQUE && batch->m_textureCount == 2 && (op == M2COMBINER_MOD2X || op == M2COMBINER_MOD2X_NA)) {
                    uint16_t* coords = &this->m_data->textureCoordCombos[batch->m_textureCoordComboIndex];

                    if (!coords[0] && coords[1] > 2) {
                        state0 = 1;
                    }
                }
                break;
            default:
                break;
        }

        switch (state1) {
            case 0:
                break;
            case 1:
                if ((material->m_blendMode == M2BLEND_ADD || material->m_blendMode == M2BLEND_MOD2X) && batch->m_textureCount == 1 && this->m_data->textureCoordCombos[batch->m_textureCoordComboIndex] > 2 && this->m_data->textureWeightCombos[base->m_textureWeightComboIndex] == this->m_data->textureWeightCombos[batch->m_textureWeightComboIndex]) {
                    batch->m_shader = M2Batch::SHADER_ID::SPECIAL_COMBINED;
                    combined = true;
                    base->m_shader = material->m_blendMode != M2BLEND_ADD ? (M2COMBINER_OPAQUE << 4) | M2COMBINER_ENVMAP | M2COMBINER_MOD2X_NA : M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA;
                    base->m_textureCount = 2;
                    state1 = 2;
                    base->m_textureComboIndex = static_cast<uint16_t>((base->m_textureComboIndex & 0xFF) | (batch->m_textureComboIndex << 8));
                    base->m_textureTransformComboIndex = static_cast<uint16_t>((base->m_textureTransformComboIndex & 0xFF) | (batch->m_textureTransformComboIndex << 8));
                    continue;
                }

                state1 = 0;
                break;
            case 2:
                if ((material->m_blendMode == M2BLEND_ALPHA || material->m_blendMode == M2BLEND_ALPHA_KEY) && batch->m_textureCount == 1 && !((material->m_flags ^ this->m_data->materials[base->m_materialIndex].m_flags) & M2Material::FLAGS::UNLIT) && (base->m_textureComboIndex & 0xFF) == (batch->m_textureComboIndex & 0xFF) && this->m_data->textureWeightCombos[base->m_textureWeightComboIndex] == this->m_data->textureWeightCombos[batch->m_textureWeightComboIndex]) {
                    batch->m_shader = M2Batch::SHADER_ID::SPECIAL_COMBINED;
                    state1 = 3;
                    base->m_shader = base->m_shader == M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA ? M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA_ALPHA : M2Batch::SHADER_ID::SPECIAL_OPAQUE_MOD2XNA_ALPHA;
                    continue;
                }

                state1 = 0;
                break;
            default:
                continue;
        }

        if (material->m_blendMode == M2BLEND_OPAQUE && batch->m_textureCount == 1 && !this->m_data->textureCoordCombos[batch->m_textureCoordComboIndex]) {
            state1 = 1;
        }
    }

    if (combined) {
        this->ConvertTextureValuesToCombos();
    }

    this->AssignBatchTextureComboIndices();

    if (sharedMaterials) {
        materialIndex = 0xFFFFFFFF;

        for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
            M2Batch* batch = &this->m_skinData->batches[i];

            if (batch->m_materialIndex == materialIndex) {
                batch->m_shader = batch[-1].m_shader;
                batch->m_textureCount = batch[-1].m_textureCount;
                batch->m_textureComboIndex = batch[-1].m_textureComboIndex;
                batch->m_textureTransformComboIndex = batch[-1].m_textureTransformComboIndex;
            } else {
                materialIndex = batch->m_materialIndex;
            }
        }
    }
}

bool CM2Shared::DrawsInGroups() const {
    const M2SkinProfile* skin = this->m_skinData;

    if (skin->indices.count * 2 > 0x10000) {
        return false;
    }

    for (uint32_t i = 0; i < skin->skinSections.count; i++) {
        if (skin->skinSections[i].boneCount * 2u > skin->boneCountMax) {
            return false;
        }
    }

    return true;
}

int32_t CM2Shared::InitializeSkinProfile() {
    M2SkinProfile* skinData = this->m_skinData;

    uint32_t size = sizeof(M2SkinSection) * skinData->skinSections.count;

    if (skinData->indices.count) {
        size += sizeof(CShaderEffect*) * skinData->batches.count;
    }

    uint8_t* memory = static_cast<uint8_t*>(SMemAlloc(size, __FILE__, __LINE__, 0));

    if (!memory) {
        return 0;
    }

    this->m_skinSections = reinterpret_cast<M2SkinSection*>(memory);

    size_t sectionsSize = 0;

    if (this->m_skinData->skinSections.count) {
        sectionsSize = sizeof(M2SkinSection) * this->m_skinData->skinSections.count;
        memcpy(memory, this->m_skinData->skinSections.Data(), sectionsSize);
    }

    if (this->m_skinData->indices.count) {
        this->m_effects = reinterpret_cast<CShaderEffect**>(&memory[sectionsSize]);
        memset(this->m_effects, 0, sizeof(CShaderEffect*) * this->m_skinData->batches.count);
    }

    this->SubstituteSimpleShaders();
    this->SubstituteSpecializedShaders();

    if (this->m_skinData->indices.count) {
        for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
            this->m_effects[i] = this->GetEffect(&this->m_skinData->batches[i]);
        }
    }

    if (!(this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS)) {
        uint32_t count = this->m_skinData->vertices.count;
        M2Vertex* vertices = new (__FILE__, __LINE__) M2Vertex[count];

        for (uint32_t i = 0; i < this->m_skinData->skinSections.count; i++) {
            M2SkinSection* section = &this->m_skinData->skinSections[i];
            uint32_t end = section->vertexStart + section->vertexCount;

            for (uint32_t j = section->vertexStart; j < end; j++) {
                vertices[j] = this->m_data->vertices[this->m_skinData->vertices[j]];

                for (uint32_t k = 0; k < section->boneInfluences; k++) {
                    vertices[j].m_indices.b[k] = static_cast<uint8_t>(this->m_data->boneCombos[section->boneComboIndex + this->m_skinData->bones[j].b[k]]);
                }
            }
        }

        for (uint32_t i = 0; i < this->m_skinData->skinSections.count; i++) {
            this->m_skinSections[i].boneComboIndex = 0;
            this->m_skinData->skinSections[i].boneComboIndex = 0;
        }

        for (uint32_t i = 0; i < this->m_data->boneCombos.count; i++) {
            this->m_data->boneCombos[i] = static_cast<uint16_t>(i);
        }

        for (uint32_t i = 0; i < this->m_skinData->vertices.count; i++) {
            this->m_skinData->vertices[i] = static_cast<uint16_t>(i);
        }

        if (this->m_skinData->vertices.count <= this->m_data->vertices.count) {
            memcpy(this->m_data->vertices.Data(), vertices, sizeof(M2Vertex) * this->m_skinData->vertices.count);
            delete[] vertices;
        } else {
            this->m_flags |= SHARED_FLAGS::FLAG_OWNS_REORDERED_VERTICES;
            uint32_t bytes = sizeof(M2Vertex) * this->m_skinData->vertices.count;
            M2Vertex* buffer = static_cast<M2Vertex*>(OsAllocNear(this->m_data, bytes));
            memcpy(buffer, vertices, bytes);
            delete[] vertices;
            this->m_data->vertices.Set(buffer);
        }

        this->m_data->vertices.count = this->m_skinData->vertices.count;
    }

    if (!(this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS)) {
        for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
            M2Batch* batches = this->m_skinData->batches.Data();

            if (batches[i].m_textureCount > 1) {
                batches[i - batches[i].m_materialLayer].m_flags |= M2Batch::FLAGS::MULTI_SAMPLE_VERTICES;
            }
        }

        for (uint32_t i = 0; i < this->m_skinData->batches.count; i++) {
            M2Batch* batches = this->m_skinData->batches.Data();
            uint16_t layer = batches[i].m_materialLayer;

            if (layer && (batches[i - layer].m_flags & M2Batch::FLAGS::MULTI_SAMPLE_VERTICES)) {
                batches[i].m_flags |= M2Batch::FLAGS::MULTI_SAMPLE_VERTICES;
            }
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2Color>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Color>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Color) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2Color* color = &array[i];

        if (!M2Init(base, size, data, color->m_color) || !M2Init(base, size, data, color->m_alpha)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2TextureWeight>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2TextureWeight>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2TextureWeight) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        if (!M2Init(base, size, data, array[i].m_weight)) {
            return 0;
        }
    }

    return 1;
}

bool CM2Shared::UseStockSkin(std::string& reason) {
    const uint32_t size = this->m_load->skinFile.size;
    uint8_t* const base = static_cast<uint8_t*>(static_cast<void*>(this->m_load->skinFile.bytes.release()));
    M2SkinProfile* const skinData = static_cast<M2SkinProfile*>(static_cast<void*>(base));
    const M2Data* const data = this->m_data;
    this->m_skinData = skinData;

    if (!M2Init(base, size, *data, skinData->vertices) || !M2Init(base, size, *data, skinData->indices) || !M2Init(base, size, *data, skinData->bones) || !M2Init(base, size, *data, skinData->skinSections) || !M2Init(base, size, *data, skinData->batches)) {
        reason = "corrupt skin profile data";
        return false;
    }

    uint32_t number;

    if (const char* error = M2FindBoneError(*data, *skinData, number)) {
        reason = std::to_string(data->bones.count) + " bones: " + error + " (" + std::to_string(number) + ")";
        return false;
    }

    if (!this->InitializeSkinProfile()) {
        reason = "failed to initialize the skin profile";
        return false;
    }

    return true;
}

int32_t CM2Shared::FinishLoadingSkinProfile() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);

    if (this->m_load->Refused()) {
        return this->Refuse(this->m_load->refusal);
    }

    const bool stockLayout = this->m_load->stockLayout;
    std::string reason;

    if (stockLayout && !this->UseStockSkin(reason)) {
        return this->Refuse(this->m_load->skinFileName + ": " + reason);
    }

    this->m_load->geometry->Finish();
    this->m_skeletonFile = std::move(this->m_load->skeletonFile);
    this->m_keysSkeletonFile = std::move(this->m_load->keysSkeletonFile);
    this->m_model = std::move(this->m_load->model);
    this->m_skin = std::move(this->m_load->skin);
    this->m_geometry = std::move(this->m_load->geometry);
    this->m_load.reset();

    const std::span<const ModelSequence> sequences = this->m_model->skeleton->sequences;
    this->m_sequenceKeys.resize(sequences.size());

    if (this->m_skeletonFile) {
        this->m_skeletonKeys = &this->m_skeletonFile->keys;
    } else {
        this->m_ownSkeletonKeys.resize(sequences.size());
    }

    for (const ModelSequence& sequence : sequences) {
        this->m_keysStates.push_back(sequence.flags & ModelSequence::F_KEYS_HELD ? ModelKeysState::Here : ModelKeysState::Apart);
    }

    this->m_billboardBoneCount = this->m_model->skeleton->drivenBones;
    this->m_loadState = ModelLoadState::Ready;

    this->m_flags |= SHARED_FLAGS::FLAG_SKIN_LOADED;

    while (this->m_callbackList) {
        CM2Model* model = this->m_callbackList;
        STORM_ASSERT(model->m_callbackPrev);
        STORM_ASSERT(*model->m_callbackPrev == m_callbackList);
        model->UnlinkFromCallbackList();
        model->InitializeLoaded();
    }

    return 1;
}

template <>
int32_t M2Init<M2CompBone>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2CompBone>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2CompBone) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2CompBone* bone = &array[i];

        if (!M2Init(base, size, data, bone->translationTrack) || !M2Init(base, size, data, bone->rotationTrack) || !M2Init(base, size, data, bone->scaleTrack)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2TextureTransform>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2TextureTransform>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2TextureTransform) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2TextureTransform* transform = &array[i];

        if (!M2Init(base, size, data, transform->m_translation) || !M2Init(base, size, data, transform->m_rotation) || !M2Init(base, size, data, transform->m_scaling)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2Attachment>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Attachment>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Attachment) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        if (!M2Init(base, size, data, array[i].animateAttached)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2Light>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Light>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Light) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2Light* light = &array[i];

        if (!M2Init(base, size, data, light->m_ambientColor) || !M2Init(base, size, data, light->m_ambientIntensity) || !M2Init(base, size, data, light->m_diffuseColor) || !M2Init(base, size, data, light->m_diffuseIntensity) || !M2Init(base, size, data, light->m_attenuationStart) || !M2Init(base, size, data, light->m_attenuationEnd) || !M2Init(base, size, data, light->m_visibility)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2Camera>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Camera>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Camera) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2Camera* camera = &array[i];

        if (!M2Init(base, size, data, camera->m_positions) || !M2Init(base, size, data, camera->m_targetPositions) || !M2Init(base, size, data, camera->m_roll)) {
            return 0;
        }
    }

    return 1;
}

template <>
int32_t M2Init<M2Ribbon>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Ribbon>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Ribbon) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        M2Ribbon* ribbon = &array[i];

        if (!M2Init(base, size, data, ribbon->m_textureIndices) || !M2Init(base, size, data, ribbon->m_materialIndices) || !M2Init(base, size, data, ribbon->m_colorTrack) || !M2Init(base, size, data, ribbon->m_alphaTrack) || !M2Init(base, size, data, ribbon->m_heightAboveTrack) || !M2Init(base, size, data, ribbon->m_heightBelowTrack) || !M2Init(base, size, data, ribbon->m_textureSlotTrack) || !M2Init(base, size, data, ribbon->m_visibilityTrack)) {
            return 0;
        }
    }

    return 1;
}

int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2Particle& particle) {
    return M2Init(base, size, data, particle.m_geometryMdl) && M2Init(base, size, data, particle.m_recursionMdl) && M2Init(base, size, data, particle.m_speedTrack) && M2Init(base, size, data, particle.m_variationTrack) && M2Init(base, size, data, particle.m_latitudeTrack) && M2Init(base, size, data, particle.m_longitudeTrack) && M2Init(base, size, data, particle.m_gravityTrack) && M2Init(base, size, data, particle.m_lifeTrack) && M2Init(base, size, data, particle.m_emissionRateTrack) && M2Init(base, size, data, particle.m_widthTrack) && M2Init(base, size, data, particle.m_lengthTrack) && M2Init(base, size, data, particle.m_zsourceTrack) && M2Init(base, size, data, particle.m_colorTrack.m_times) && M2Init(base, size, data, particle.m_colorTrack.m_values) && M2Init(base, size, data, particle.m_alphaTrack.m_times) && M2Init(base, size, data, particle.m_alphaTrack.m_values) && M2Init(base, size, data, particle.m_scaleTrack.m_times) && M2Init(base, size, data, particle.m_scaleTrack.m_values) && M2Init(base, size, data, particle.m_headCellTrack.m_times) && M2Init(base, size, data, particle.m_headCellTrack.m_values) && M2Init(base, size, data, particle.m_tailCellTrack.m_times) && M2Init(base, size, data, particle.m_tailCellTrack.m_values) && M2Init(base, size, data, particle.m_spline) && M2Init(base, size, data, particle.m_visibilityTrack);
}

template <>
int32_t M2Init<M2Particle>(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Particle>& array) {
    if (s_sequenceIndex == 0xFFFFFFFF) {
        if (array.offset > size || array.offset + sizeof(M2Particle) * array.count > size) {
            STORM_ASSERT(0);
            return 0;
        }

        array.Relocate(base);
    }

    for (uint32_t i = 0; i < array.count; i++) {
        if (!M2Init(base, size, data, array[i])) {
            return 0;
        }
    }

    return 1;
}

CM2Shared::CM2Shared(CM2Cache* cache) {
    this->m_flags &= ~SHARED_FLAGS::FLAG_INITIALIZATION_MASK;
    this->m_cache = cache;
    this->m_callbackList = nullptr;
    this->m_refCount = 1;
    this->m_asyncObject = nullptr;
    this->m_callbackListTail = &this->m_callbackList;
    this->m_freePrev = nullptr;
    this->m_freeNext = nullptr;
    this->m_freeTime = 0;
    this->m_fileNameWithoutPath = nullptr;
    this->m_previous = nullptr;
    this->m_next = nullptr;
    this->m_fileNameHash = 0;
    this->m_data = &s_noData;
    this->m_fileSize = 0;
    this->m_skinData = &s_noSkin;
    this->m_textures = nullptr;
    this->m_textureCount = 0;
    this->m_indexPool = nullptr;
    this->m_indexBuf = nullptr;
    this->m_vertexPool = nullptr;
    this->m_vertexBuf = nullptr;
    this->m_effects = nullptr;
    this->m_skinSections = nullptr;
    this->m_billboardBoneCount = 0;
    this->m_lastUsedTime = 0;
    this->m_fileName[0] = '\0';
}

int32_t M2Init(uint8_t* base, uint32_t size, M2Data& data) {
    if (reinterpret_cast<uint8_t*>(&data) < base || reinterpret_cast<uint8_t*>(&data + 1) > base + size) {
        return 0;
    }

    if (data.magic != M2Data::MAGIC) {
        return 0;
    }

    if (data.version < M2Data::VERSION || data.version > M2Data::VERSION) {
        return 0;
    }

    return M2Init(base, size, data, data.name) && M2Init(base, size, data, data.loops) && M2Init(base, size, data, data.sequences) && M2Init(base, size, data, data.sequenceIdxHashById) && M2Init(base, size, data, data.bones) && M2Init(base, size, data, data.boneIndicesById) && M2Init(base, size, data, data.vertices) && M2Init(base, size, data, data.colors) && M2Init(base, size, data, data.textures) && M2Init(base, size, data, data.textureWeights) && M2Init(base, size, data, data.textureTransforms) && M2Init(base, size, data, data.textureIndicesById) && M2Init(base, size, data, data.materials) && M2Init(base, size, data, data.boneCombos) && M2Init(base, size, data, data.textureCombos) && M2Init(base, size, data, data.textureCoordCombos) && M2Init(base, size, data, data.textureWeightCombos) && M2Init(base, size, data, data.textureTransformCombos) && M2Init(base, size, data, data.collisionIndices) && M2Init(base, size, data, data.collisionPositions) && M2Init(base, size, data, data.collisionFaceNormals) && M2Init(base, size, data, data.attachments) && M2Init(base, size, data, data.attachmentIndicesById) && M2Init(base, size, data, data.events) && M2Init(base, size, data, data.lights) && M2Init(base, size, data, data.cameras) && M2Init(base, size, data, data.cameraIndicesById) && M2Init(base, size, data, data.ribbons) && M2Init(base, size, data, data.particles) && (!(data.flags & M2Data::FLAGS::HAS_TEXTURE_COMBINER_COMBOS) || M2Init(base, size, data, data.textureCombinerCombos));
}

bool CM2Shared::UseStockKeys(uint32_t sequenceIndex, std::span<std::byte> file) {
    s_sequenceIndex = sequenceIndex;
    s_sequenceData = static_cast<uint8_t*>(static_cast<void*>(file.data()));
    s_sequenceSize = static_cast<uint32_t>(file.size());

    const int32_t result = M2Init(static_cast<uint8_t*>(static_cast<void*>(this->m_data)), this->m_fileSize, *this->m_data);

    s_sequenceIndex = 0xFFFFFFFF;
    s_sequenceData = nullptr;
    s_sequenceSize = 0;

    if (!result) {
        return false;
    }

    M2Sequence* const sequence = &this->m_data->sequences[sequenceIndex];
    sequence->flags = (sequence->flags & ~M2Sequence::FLAGS::LOAD_STATE_MASK) | M2Sequence::FLAGS::LOADED;
    return true;
}

bool CM2Shared::FinishLoadingLowPrioritySequence(CM2SequenceLoad& load) {
    JOBS_ASSERT_SERIAL();
    ModelKeysLoad& keys = *load.m_keys;

    if (load.m_asyncObject->readFailed) {
        keys.refusal = keys.fileName + ": the file could not be read";
    }

    if (keys.stockFile) {
        const std::span<std::byte> file(keys.stockFile.get(), keys.size);
        this->m_stockKeysFiles.push_back(std::move(keys.stockFile));

        for (const ModelKeysLoad::Part& part : keys.parts) {
            if (keys.refusal.empty() && !this->UseStockKeys(part.sequence, file)) {
                keys.refusal = keys.fileName + ": corrupt model sequence data";
            }
        }
    }

    if (!keys.refusal.empty()) {
        CGxDevice::Log("Model keys refused: %s", keys.refusal.c_str());
    }

    for (ModelKeysLoad::Part& part : keys.parts) {
        STORM_ASSERT(this->m_keysStates[part.sequence] == ModelKeysState::Loading);

        if (!keys.refusal.empty()) {
            this->m_keysStates[part.sequence] = ModelKeysState::Refused;
            continue;
        }

        this->m_keysStates[part.sequence] = ModelKeysState::Here;
        this->m_sequenceKeys[part.sequence] = std::move(part.model);

        // Another model may have brought those of a skeleton they share meanwhile: they stay where they are.
        if (std::unique_ptr<const ModelSequenceKeys>& place = (*this->m_skeletonKeys)[part.sequence]; !place) {
            place = std::move(part.skeleton);
        }
    }

    return keys.refusal.empty();
}

/** Lets go of the read of a file, which may have failed: the load then says so, whatever was made of the bytes. */
static void EndRead(CAsyncObject*& object, ModelFileLoad& load, const std::string& fileName) {
    if (object->readFailed) {
        load.refusal = fileName + ": the file could not be read";
    }

    AsyncFileReadDestroyObject(object);
    object = nullptr;
}

void CM2Shared::SkinProfileLoadedCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    EndRead(shared->m_asyncObject, *shared->m_load, shared->m_load->skinFileName);

    // The models it initializes may let go of the file.
    shared->AddRef();
    shared->FinishLoadingSkinProfile();
    shared->Release();
}

bool CM2Shared::Read(SFileImpl* file, ModelFileBytes& bytes, void (*parse)(void*), void (*loaded)(void*), uint8_t priority, bool urgent) {
    STORM_ASSERT(!this->m_asyncObject);

    if (!bytes.Make(SFileGetFileSize(file, nullptr))) {
        return false;
    }

    CAsyncObject* const object = AsyncFileReadAllocObject();

    if (!object) {
        return false;
    }

    object->file = file;
    object->buffer = bytes.bytes.get();
    object->size = bytes.size;
    object->userArg = this;
    object->userPostloadCallback = loaded;
    object->userPostUnloadCallback = &CM2Shared::LoadFailedCallback;
    object->userParseCallback = parse;
    object->userParseArg = this->m_load.get();
    object->priority = priority;
    this->m_asyncObject = object;
    AsyncFileReadObject(object, urgent);

    return true;
}

int32_t CM2Shared::Refuse(const std::string& reason) {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);
    CGxDevice::Log("Model refused: %s", reason.c_str());
    // The models stay, and ask on: they find nothing.
    this->FreeStockData();
    this->m_flags &= ~SHARED_FLAGS::FLAG_MODEL_LOADED;
    this->m_load.reset();
    this->m_loadState = ModelLoadState::Refused;

    return 0;
}

int32_t CM2Shared::LoadSkinProfile() {
    const std::string& fileName = this->m_load->skinFileName;
    SFileImpl* file;

    if (!SFile::OpenEx(nullptr, fileName.c_str(), (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) >> 2, &file)) {
        return this->Refuse(this->m_fileName + std::string(": its skin is not there: ") + fileName);
    }

    if (!SFileGetFileSize(file, nullptr) || !this->Read(file, this->m_load->skinFile, &ModelFileLoad::ReadSkinFile, &CM2Shared::SkinProfileLoadedCallback, 125, true)) {
        SFileCloseFile(file);
        return this->Refuse(fileName + ": the file is empty, or there is no memory for it");
    }

    return 1;
}

/// How many bones a draw of the programs of the original may name.
static uint32_t GetNamedBones(const CM2Cache& cache) {
    uint32_t maxBones = 256;

    if (cache.m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS) {
        uint32_t constants = g_theGxDevicePtr->Caps().m_shaderConstants[0];
        uint32_t bones = (constants > 0xC0 ? constants - 64 : constants - 32) / 3;

        if (bones < maxBones) {
            maxBones = bones;
        }
    }

    return maxBones;
}

const char* CM2Shared::TextureName(const ModelData& model, uint32_t texture, char (&buffer)[260]) {
    const ModelFile& file = model.textures[texture].file;
    const char* const name = model.Name(file);

    if (*name || !file.id) {
        return name;
    }

    WorldFileNames::Find(file.id, "blp", buffer, sizeof(buffer));
    return buffer;
}

void CM2Shared::CreateTextures() {
    const ModelData& model = *this->m_load->model;
    this->m_textureCount = static_cast<uint32_t>(model.textures.size());
    this->m_textures = static_cast<HTEXTURE*>(SMemAlloc(sizeof(HTEXTURE) * this->m_textureCount, __FILE__, __LINE__, 8));

    for (uint32_t i = 0; i < this->m_textureCount; i++) {
        char buffer[260];
        const char* const name = TextureName(model, i, buffer);

        if (*name) {
            CGxTexFlags texFlags;
            texFlags.m_filter = GxTex_LinearMipLinear;
            texFlags.m_wrapU = 1;
            texFlags.m_wrapV = 1;

            uint32_t flags = (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) ? 2 : 0;

            if (this->m_flags & SHARED_FLAGS::FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL) {
                flags |= 0x30;
            }

            this->m_textures[i] = TextureCreate(name, texFlags, &GetGlobalStatusObj(), flags);
        } else {
            static const uint32_t white = 0xFFFFFFFF;
            this->m_textures[i] = TextureCreateSolid(*reinterpret_cast<const CImVector*>(&white));
        }
    }
}

bool CM2Shared::UseStockModel(std::string& reason) {
    this->m_fileSize = this->m_load->stockModel.size;
    this->m_data = static_cast<M2Data*>(static_cast<void*>(this->m_load->stockModel.bytes.release()));

    if (!M2Init(static_cast<uint8_t*>(static_cast<void*>(this->m_data)), this->m_fileSize, *this->m_data)) {
        reason = "corrupt model data";
        return false;
    }

    for (uint32_t i = 0; i < this->m_data->materials.count; i++) {
        M2Material* material = &this->m_data->materials[i];

        if (material->m_blendMode >= M2BLEND_MOD) {
            material->m_flags |= M2Material::FLAGS::UNLIT;
        }
    }

    return true;
}

int32_t CM2Shared::FinishLoading() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);

    if (this->m_load->Refused()) {
        return this->Refuse(this->m_load->refusal);
    }

    std::string reason;

    if (this->m_load->stockLayout && !this->UseStockModel(reason)) {
        return this->Refuse(this->m_fileName + std::string(": ") + reason);
    }

    if (!this->LoadSkinProfile()) {
        return 0;
    }

    this->CreateTextures();

    this->m_flags |= SHARED_FLAGS::FLAG_MODEL_LOADED;

    return 1;
}

void CM2Shared::LoadSucceededCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    EndRead(shared->m_asyncObject, *shared->m_load, shared->m_fileName);
    shared->FinishLoading();
}

CM2SequenceLoad::CM2SequenceLoad() {
    this->m_asyncObject = nullptr;
    this->m_shared = nullptr;
    this->m_sequenceIndex = 0;
}

CM2SequenceLoad::~CM2SequenceLoad() {
    this->m_playbacks.Clear();

    if (this->m_asyncObject) {
        AsyncFileReadDestroyObject(this->m_asyncObject);
    }
}

int32_t CM2Shared::Load(SFileImpl* file, int32_t flags, CAaBox* boundingBox) {
    this->m_flags = (this->m_flags & ~SHARED_FLAGS::FLAG_DIRECT_ACCESS) | (flags ? SHARED_FLAGS::FLAG_DIRECT_ACCESS : SHARED_FLAGS::FLAG_NONE);

    if (boundingBox) {
        this->m_boundingBox = *boundingBox;
    }

    this->m_load = std::make_unique<ModelFileLoad>(this->m_fileName, GetNamedBones(*this->m_cache));

    if (!SFileGetFileSize(file, nullptr)) {
        SFileCloseFile(file);
        this->Refuse(this->m_fileName + std::string(": the file is empty"));
        return 1;
    }

    return this->Read(file, this->m_load->modelFile, &ModelFileLoad::ReadModelFile, &CM2Shared::LoadSucceededCallback, 126, false);
}

void CM2Shared::CancelAllDeferredSequences() {
    for (CM2SequenceLoad* load = this->m_sequenceLoads.Head(); !this->m_sequenceLoads.IsEnd(load); load = this->m_sequenceLoads.RawNext(load)) {
        if (load->m_asyncObject && !AsyncFile::Cancel(load->m_asyncObject, FreeCancelledKeys)) {
            // A thread still parses the file: what it works on goes at the end of that read.
            load->m_keys.release();
        }

        load->m_asyncObject = nullptr;
    }

    this->m_sequenceLoads.Clear();
}

CM2Shared::~CM2Shared() {
    STORM_ASSERT(!m_freePrev);
    STORM_ASSERT(!m_freeNext);

    this->CancelAllDeferredSequences();

    if (this->m_asyncObject && !AsyncFile::Cancel(this->m_asyncObject, FreeCancelledLoad)) {
        // A thread still parses the file: the load goes at the end of that read.
        this->m_load.release();
    }

    if (this->m_cache) {
        if (this->m_previous) {
            *this->m_previous = this->m_next;
        }

        if (this->m_next) {
            this->m_next->m_previous = this->m_previous;
        }

        this->m_previous = nullptr;
        this->m_next = nullptr;
        this->m_updateLink.Unlink();
    }

    if (this->m_textures) {
        for (uint32_t i = 0; i < this->m_textureCount; i++) {
            if (this->m_textures[i]) {
                HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[i]));
            }
        }

        SMemFree(this->m_textures, __FILE__, __LINE__, 0);
    }

    this->DestroyBuffers();

    if (this->m_skinSections) {
        SMemFree(this->m_skinSections, __FILE__, __LINE__, 0);
    }

    this->FreeStockData();
}

void CM2Shared::FreeStockData() {
    if (this->m_skinData != &s_noSkin) {
        SIMD::FreeA16(this->m_skinData);
        this->m_skinData = &s_noSkin;
    }

    if (this->m_flags & SHARED_FLAGS::FLAG_OWNS_REORDERED_VERTICES) {
        OsFreeNear(this->m_data->vertices.Data());
        this->m_flags &= ~SHARED_FLAGS::FLAG_OWNS_REORDERED_VERTICES;
    }

    if (this->m_data != &s_noData) {
        SIMD::FreeA16(this->m_data);
        this->m_data = &s_noData;
    }
}

void CM2Shared::LowPrioritySequenceLoadedCallback(void* param) {
    CM2SequenceLoad* load = static_cast<CM2SequenceLoad*>(param);
    CM2Shared* shared = load->m_shared;

    STORM_ASSERT(shared);

    // The models it moves may let go of the file.
    shared->AddRef();
    shared->m_flags |= SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK;

    if (!shared->FinishLoadingLowPrioritySequence(*load)) {
        // What plays goes on.
        load->m_playbacks.Clear();
    }

    CM2SequencePlayBack* playback = load->m_playbacks.Head();

    while (!load->m_playbacks.IsEnd(playback)) {
        CM2SequencePlayBack* next = load->m_playbacks.RawNext(playback);

        if (playback->m_flags & CM2SequencePlayBack::FLAGS::CANCELED) {
            load->m_playbacks.DeleteNode(playback);
            playback = next;
            continue;
        }

        CM2Model* model = playback->m_model;

        if (model->OnSequenceInterrupted(shared->m_data->bones[playback->m_boneIndex].boneId, playback->m_boneIndex)) {
            uint16_t boneIndex = playback->m_boneIndex;
            M2ModelBone* bone = &model->m_bones[boneIndex];

            if (playback->m_flags & CM2SequencePlayBack::FLAGS::PRIMARY) {
                M2Sequence* sequence = &shared->m_data->sequences[load->m_sequenceIndex];
                bone->sequenceId = sequence->id;
                bone->variationIndex = sequence->variationIndex;
                model->SetPrimaryBoneSequence(load->m_sequenceIndex, playback->m_boneIndex, playback->m_fallback, playback->m_time, playback->m_speed, playback->m_flags & CM2SequencePlayBack::FLAGS::BLEND);
                bone->sequence.m_pickRandomVariation = playback->m_flags & CM2SequencePlayBack::FLAGS::PICK_RANDOM_VARIATION;
            } else {
                model->SetSecondaryBoneSequence(load->m_sequenceIndex, boneIndex, playback->m_fallback, playback->m_time, playback->m_speed);
                bone->secondarySequence.m_pickRandomVariation = playback->m_flags & CM2SequencePlayBack::FLAGS::PICK_RANDOM_VARIATION;
            }

            playback->m_model = nullptr;
        }

        playback = next;
    }

    load->~CM2SequenceLoad();
    SMemFree(load, typeid(CM2SequenceLoad).name(), SLOG_OBJECT, 0);
    shared->m_flags &= ~SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK;
    shared->Release();
}

void CM2Shared::LowPrioritySequenceFailedCallback(void* param) {
    CM2SequenceLoad* load = static_cast<CM2SequenceLoad*>(param);
    load->~CM2SequenceLoad();
    SMemFree(load, typeid(CM2SequenceLoad).name(), SLOG_OBJECT, 0);
}

ModelKeysState CM2Shared::GetKeysState(uint32_t sequence) const {
    if (sequence >= this->m_keysStates.size()) {
        return ModelKeysState::Refused;
    }

    if (this->m_keysStates[sequence] == ModelKeysState::Apart && this->GetSkeletonKeys(sequence) && !this->HasLateKeys(sequence)) {
        // Another model has brought those of the skeleton they share, and this one has none of its own.
        return ModelKeysState::Here;
    }

    return this->m_keysStates[sequence];
}

bool CM2Shared::HasLateKeys(uint32_t sequence) const {
    return sequence < this->m_model->lateKeys.size() && !this->m_model->lateKeys[sequence].empty();
}

bool CM2Shared::FindKeysFile(uint32_t index, std::string& fileName) const {
    const SkeletonData& skeleton = *this->m_model->skeleton;

    while (skeleton.sequences[index].flags & ModelSequence::F_ALIAS) {
        index = skeleton.sequences[index].aliasNext;
    }

    const ModelSequence& sequence = skeleton.sequences[index];
    std::span<const SkeletonData::KeysFile> files = this->m_model->keysFiles.empty() ? skeleton.keysFiles : this->m_model->keysFiles;

    if (files.empty() && this->m_keysSkeletonFile && this->m_keysSkeletonFile->data) {
        files = this->m_keysSkeletonFile->data->keysFiles;
    }

    char name[260];

    if (files.empty()) {
        const std::string_view model = this->m_fileName;
        snprintf(name, sizeof(name), "%04d-%02d.anim", sequence.id, sequence.variation);
        fileName = std::string(model.substr(0, model.rfind('.'))) + name;
        return true;
    }

    for (const SkeletonData::KeysFile& file : files) {
        if (file.id == sequence.id && file.variation == sequence.variation && file.file) {
            WorldFileNames::Find(file.file, "anim", name, sizeof(name));
            fileName = name;
            return true;
        }
    }

    return false;
}

CM2SequenceLoad* CM2Shared::LoadLowPrioritySequence(uint16_t sequenceIndex) {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Ready);
    STORM_ASSERT(this->GetKeysState(sequenceIndex) == ModelKeysState::Apart);

    std::string fileName;

    if (!this->FindKeysFile(sequenceIndex, fileName)) {
        DebugLog("Model2: %s names no file for the keys of its sequence %d\n", this->m_fileName, sequenceIndex);
        return nullptr;
    }

    SFileImpl* file;

    if (!SFile::OpenEx(nullptr, fileName.c_str(), (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) >> 2, &file)) {
        DebugLog("Model2: File not found: %s\n", fileName.c_str());
        return nullptr;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);

    if (!size) {
        DebugLog("Model2: Empty file: %s\n", fileName.c_str());
        SFileCloseFile(file);
        return nullptr;
    }

    std::unique_ptr<ModelKeysLoad> keys = std::make_unique<ModelKeysLoad>(std::move(fileName), this->m_model, this->m_skeletonFile);
    // The original's structures point into the file.
    std::byte* const bytes = keys->Make(size, this->m_data != &s_noData ? this->m_data : nullptr);
    CAsyncObject* const object = bytes ? AsyncFileReadAllocObject() : nullptr;

    if (!object) {
        SFileCloseFile(file);
        return nullptr;
    }

    const SkeletonData& skeleton = *this->m_model->skeleton;
    uint16_t index = sequenceIndex;

    do {
        if (this->GetKeysState(index) == ModelKeysState::Apart) {
            ModelKeysLoad::Part& part = keys->parts.emplace_back();
            part.sequence = index;
            part.wantsModel = this->HasLateKeys(index);
            part.wantsSkeleton = !this->GetSkeletonKeys(index) && index < skeleton.lateKeys.size() && !skeleton.lateKeys[index].empty();
            this->m_keysStates[index] = ModelKeysState::Loading;

            if (index < this->m_data->sequences.count) {
                this->m_data->sequences[index].flags |= M2Sequence::FLAGS::LOAD_PENDING;
            }
        }

        index = skeleton.sequences[index].aliasNext;
    } while (index != sequenceIndex);

    CM2SequenceLoad* const load = this->m_sequenceLoads.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    load->m_sequenceIndex = sequenceIndex;
    load->m_shared = this;
    load->m_asyncObject = object;
    load->m_keys = std::move(keys);

    object->file = file;
    object->buffer = bytes;
    object->size = size;
    object->userArg = load;
    object->userPostloadCallback = &CM2Shared::LowPrioritySequenceLoadedCallback;
    object->userPostUnloadCallback = &CM2Shared::LowPrioritySequenceFailedCallback;
    object->userParseCallback = &ModelKeysLoad::Read;
    object->userParseArg = load->m_keys.get();
    object->isRead = 0;
    object->isProcessed = 0;
    object->priority = 125;
    AsyncFileReadObject(object, 0);

    return load;
}

const ModelData& CM2Shared::Model() const {
    static const SkeletonData noSkeleton;
    static const ModelData none = [] {
        ModelData model;
        model.skeleton = &noSkeleton;
        return model;
    }();

    if (this->m_model) {
        return *this->m_model;
    }

    // Between the file of the model and that of its skin.
    return this->m_load && (this->m_flags & SHARED_FLAGS::FLAG_MODEL_LOADED) ? *this->m_load->model : none;
}

std::span<const HTEXTURE> CM2Shared::GetTextures() const {
    return this->m_loadState == ModelLoadState::Ready ? std::span<const HTEXTURE>(this->m_textures, this->m_textureCount) : std::span<const HTEXTURE>();
}

void CM2Shared::Release() {
    STORM_ASSERT((int) m_refCount > 0);

    if (this->m_refCount-- != 1) {
        return;
    }

    if (this->m_cache && this->m_previous) {
        this->m_freeTime = OsGetAsyncTimeMs();
        this->m_freePrev = this->m_cache->m_freeTail;
        this->m_freeNext = nullptr;
        *this->m_cache->m_freeTail = this;
        this->m_cache->m_freeTail = &this->m_freeNext;
    } else {
        delete this;
    }
}

void M2HeapSort(int32_t (*compare)(uint32_t, uint32_t, const void*), uint32_t* array, uint32_t count, const void* param) {
    if (count <= 1) {
        return;
    }

    // Puts a value in the heap of the first items, from a place that is free.
    auto sink = [=](uint32_t parent, uint32_t size, uint32_t value) {
        for (uint32_t child = 2 * parent + 1; child < size; child = 2 * child + 1) {
            if (child + 1 < size && compare(array[child + 1], array[child], param) > 0) {
                child++;
            }

            if (compare(array[child], value, param) <= 0) {
                break;
            }

            array[parent] = array[child];
            parent = child;
        }

        array[parent] = value;
    };

    for (uint32_t i = count >> 1; i;) {
        i--;
        sink(i, count, array[i]);
    }

    for (uint32_t i = count - 1; i; i--) {
        const uint32_t value = array[i];
        array[i] = array[0];
        sink(0, i, value);
    }
}
