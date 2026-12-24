#include "engine/graphics/device/BuildingFormulas.h"

#include <algorithm>
#include "engine/graphics/device/WorldRenderer.h"

namespace {

constexpr uint32_t NOTHING_REFLECTED = UINT32_MAX;
/// Its first texture is what it reflects, then come four layers and their heights. A file may leave most of them out.
constexpr uint32_t SHADER_LAYERS_HEIGHTS = 23;

struct NumberedFormula {
    uint32_t shader;
    uint32_t formula;
    uint32_t flags;
    /// How many textures it reads, the first ones of the file.
    uint32_t textures;
    /// The one that is reflected.
    uint32_t reflected = NOTHING_REFLECTED;
};

/// The numbers that are not one layer with the alpha of its texture. The game's programs of 1 and 2 give a color to what shines and
/// then do not use it: they draw what the one of 4 draws.
constexpr NumberedFormula NUMBERED[] = {
    { 1, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 },
    { 2, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 },
    { 3, GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID, 2, 1 },
    { 4, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 },
    { 5, GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID | GXVK_MATERIAL_METAL, 2, 1 },
    { 6, GXVK_FORMULA_BUILDING_TWO_LAYERS, 0, 2 },
    { 7, GXVK_FORMULA_BUILDING_LAYERS_REFLECTION, 0, 3, 2 },
    { 9, GXVK_FORMULA_BUILDING_GLOW, 0, 2 },
    { 11, GXVK_FORMULA_BUILDING_LAYERS_SPHERE, 0, 3, 1 },
    { 12, GXVK_FORMULA_BUILDING_GLOW_SPHERE, 0, 3, 1 },
    { 13, GXVK_FORMULA_BUILDING_TWO_LAYERS, GXVK_MATERIAL_SOLID, 2 },
    { 15, GXVK_FORMULA_BUILDING_LAYERS_GLOW, 0, 2 },
    { 18, GXVK_FORMULA_BUILDING_LAYERS_TINTED, 0, 3 },
    { 19, GXVK_FORMULA_BUILDING_LAYERS_DOUBLED, 0, 2 },
    { 20, GXVK_FORMULA_BUILDING_LAYERS_TINTED, GXVK_MATERIAL_BACK_BY_THIRD, 3 },
    { 21, GXVK_FORMULA_BUILDING_BAKED, 0, 2 },
    { SHADER_LAYERS_HEIGHTS, GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS, GXVK_MATERIAL_SOLID, 9, 0 },
};

NumberedFormula FindNumber(uint32_t shader) {
    for (const NumberedFormula& numbered : NUMBERED) {
        if (numbered.shader == shader) {
            return numbered;
        }
    }

    return { shader, GXVK_FORMULA_BUILDING_ONE_LAYER, 0, 1 };
}

} // namespace

uint32_t BuildingTextureCount(uint32_t shader) {
    return FindNumber(shader).textures;
}

uint32_t SetBuildingMaterial(GxVk::MaterialGpu& record, const BuildingSurface& material) {
    const auto texture = [&](uint32_t i) { return i < material.textures.size() ? material.textures[i] : 0; };
    NumberedFormula found = FindNumber(material.shader);

    // The record has the first layer at the front in any case: what stands in for a formula reads it there.
    const bool layersAfter = material.shader == SHADER_LAYERS_HEIGHTS;
    const uint32_t needed = layersAfter ? 1 : found.textures;
    bool complete = true;

    for (uint32_t i = 0; i < needed; i++) {
        complete &= (texture(layersAfter + i) & GXVK_TEXTURE_NUMBER_MASK) != 0;
    }

    if (!complete) {
        found = { material.shader, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 };
    }

    for (uint32_t i = 0; i < found.textures; i++) {
        const uint32_t ofFile = layersAfter ? (i + 1) % BuildingTextureCount(material.shader) : i;
        const bool reflected = ofFile == found.reflected;
        record.textures[i] = WrapTextureWord(texture(ofFile), reflected || material.wrapU, reflected || material.wrapV);
    }

    if (found.formula == GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS) {
        const uint8_t tint[] = { material.tint.r, material.tint.g, material.tint.b };
        std::ranges::transform(tint, record.colors[0], [](uint8_t channel) { return static_cast<float>(channel) / 255.0f; });
    }

    record.flags |= found.flags;
    return found.formula;
}
