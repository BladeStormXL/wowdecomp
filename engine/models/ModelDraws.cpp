#include "engine/models/ModelDraws.h"
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/models/M2Model.h"
#include "engine/models/ModelBatchSurfaces.h"
#include "engine/models/ModelFormulas.h"
#include "engine/models/Types.h"

namespace {

constexpr EGxTexOp ALPHA_OPS[8] = { GxTexOp_PassThru, GxTexOp_Mod, GxTexOp_PassThru, GxTexOp_Add, GxTexOp_Mod2x, GxTexOp_PassThru, GxTexOp_PassThru, GxTexOp_PassThru };
constexpr EGxTexOp COLOR_OPS[8] = { GxTexOp_Mod, GxTexOp_Mod, GxTexOp_Decal, GxTexOp_Add, GxTexOp_Mod2x, GxTexOp_Fade, GxTexOp_Mod2x, GxTexOp_Add };

/// @param made  set to whether nothing had asked for it before
CShaderEffect* FindOrMake(const char* vertexShader, const char* pixelShader, bool& made) {
    const std::string name = std::string(vertexShader) + pixelShader;
    CShaderEffect* effect = CShaderEffectManager::GetEffect(name.c_str());
    made = !effect;

    if (made) {
        effect = CShaderEffectManager::CreateEffect(name.c_str());
        effect->InitEffect(vertexShader, pixelShader);
    }

    return effect;
}

/// The programs of an effect without a number.
CShaderEffect* GetCombinedEffect(uint32_t textureCount, uint16_t shader, bool secondCoordinates) {
    uint32_t ops[2];
    ops[0] = (shader >> 4) & M2COMBINER_OP_MASK;
    ops[1] = shader & M2COMBINER_OP_MASK;

    const char* vertexShader;
    const char* pixelShader;

    if (textureCount == 1) {
        if (shader & (M2COMBINER_ENVMAP << 4)) {
            vertexShader = "Diffuse_Env";
        } else {
            vertexShader = secondCoordinates ? "Diffuse_T2" : "Diffuse_T1";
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

    bool made;
    CShaderEffect* const effect = FindOrMake(vertexShader, pixelShader, made);

    if (made) {
        EGxTexOp colorOps[2];
        EGxTexOp alphaOps[2];

        for (uint32_t i = 0; i < textureCount; i++) {
            colorOps[i] = COLOR_OPS[ops[i]];
            alphaOps[i] = ALPHA_OPS[ops[i]];
        }

        effect->InitFixedFuncPass(colorOps, alphaOps, textureCount);
    }

    return effect;
}

/// The programs of an effect that has a number: both textures are read, the second one laid by the environment.
CShaderEffect* GetNumberedEffect(uint32_t number) {
    static constexpr const char* PIXELS[] = { nullptr, "Combiners_Opaque_Mod2xNA_Alpha", "Combiners_Opaque_AddAlpha", "Combiners_Opaque_AddAlpha_Alpha" };

    if (!number || number >= std::size(PIXELS)) {
        return nullptr;
    }

    bool made;
    CShaderEffect* const effect = FindOrMake("Diffuse_T1_Env", PIXELS[number], made);

    if (made) {
        EGxTexOp colorOp = GxTexOp_Mod;
        EGxTexOp alphaOp = GxTexOp_PassThru;
        effect->InitFixedFuncPass(&colorOp, &alphaOp, 1);
    }

    return effect;
}

} // namespace

const ModelFileMaterial& ModelDraws::RibbonMaterial(const ModelData& model, const ModelRibbon& ribbon) {
    static constexpr ModelFileMaterial PLAIN;
    return !ribbon.materials.empty() && ribbon.materials[0] < model.materials.size() ? model.materials[ribbon.materials[0]] : PLAIN;
}

CShaderEffect* GetModelEffect(uint32_t textureCount, uint16_t effect, bool secondCoordinates) {
    if (effect & ModelBatch::EFFECT_BY_NUMBER) {
        return GetNumberedEffect(effect & ~ModelBatch::EFFECT_BY_NUMBER);
    }

    if (CShaderEffect* const combined = GetCombinedEffect(textureCount, effect, secondCoordinates)) {
        return combined;
    }

    // The game draws a pair it has no program for as one that multiplies.
    return GetCombinedEffect(textureCount, M2COMBINER_MOD << 4 | M2COMBINER_MOD, secondCoordinates);
}

std::unique_ptr<const ModelDraws> MakeModelDraws(const ModelData& model, const ModelSkin& skin, const char* name) {
    JOBS_ASSERT_SERIAL();
    auto draws = std::make_unique<ModelDraws>();
    draws->drawn = FindDrawnBatches(model, skin);
    draws->effects.reserve(draws->drawn.batches.size());
    draws->leftOut.reserve(draws->drawn.batches.size());
    draws->numbers.assign(skin.batches.size(), ModelDraws::NONE);
    std::string leftOut;
    std::string groupsOnly;
    uint32_t groupsOnlyCount = 0;
    // One entry for each kind of batch, however many have it.
    const auto add = [](std::string& list, const char* text) {
        if (list.find(text) == std::string::npos) {
            list += list.empty() ? "" : "; ";
            list += text;
        }
    };

    for (uint32_t i = 0; i < draws->drawn.batches.size(); i++) {
        const ModelBatch& batch = draws->drawn.batches[i].batch;
        const std::span<const ModelTextureStage> stages = draws->drawn.Stages(batch);
        draws->numbers[draws->drawn.batches[i].place] = i;

        if (batch.flags & ModelBatch::F_STOCK_EFFECT) {
            draws->effects.push_back(GetModelEffect(batch.stageCount, batch.effect, stages.size() == 1 && stages[0].coordinates));
            draws->leftOut.push_back(false);
            continue;
        }

        const ModelSurface surface = MakeBatchSurface(model, draws->drawn, batch);
        const std::optional<StockEffect> effect = FindStockEffect(surface);
        GxVk::MaterialGpu material = {};
        draws->effects.push_back(effect ? GetModelEffect(effect->textureCount, effect->effect, effect->effect & ModelBatch::EFFECT_SECOND_COORDINATES) : nullptr);
        // The formulas are for what hides what is behind it.
        draws->leftOut.push_back(!SetModelMaterial(material, surface) || (!draws->effects.back() && CM2Model::IsBatchTransparent(model, batch, 1.0f)));

        // One that only a formula draws is seen in a group alone: not while its model fades or stands outside the groups.
        if (draws->leftOut.back() || !draws->effects.back()) {
            char text[64];
            snprintf(text, sizeof(text), "%u textures, effect 0x%04X, blend %u", batch.stageCount, batch.effect, static_cast<uint32_t>(surface.blend));
            add(draws->leftOut.back() ? leftOut : groupsOnly, text);
            groupsOnlyCount += !draws->leftOut.back();
        }
    }

    if (name && !leftOut.empty()) {
        CGxDevice::Log("Model: %s: %u of %u batches have no program of the game, and are drawn only where the programs of the player's files draw the model: %s", name, static_cast<uint32_t>(std::ranges::count(draws->leftOut, true)), static_cast<uint32_t>(draws->leftOut.size()), leftOut.c_str());
    }

    if (name && !groupsOnly.empty()) {
        CGxDevice::Log("Model: %s: %u of %u batches are drawn by the programs of the game in groups only, not while the model fades: %s", name, groupsOnlyCount, static_cast<uint32_t>(draws->leftOut.size()), groupsOnly.c_str());
    }

    draws->emitters = model.emitters;

    // Only a stock skin says how many bones a draw may name.
    if (skin.boneCountMax) {
        draws->ribbons = model.ribbons;
    }

    return draws;
}
