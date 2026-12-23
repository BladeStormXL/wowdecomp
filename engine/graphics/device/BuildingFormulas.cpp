#include "engine/graphics/device/BuildingFormulas.h"

#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/world-programs/Formulas.h"

namespace {

constexpr uint32_t NOTHING_REFLECTED = UINT32_MAX;

struct NumberedFormula {
    uint32_t shader;
    uint32_t formula;
    uint32_t flags;
    /// How many textures it reads, the first ones of the file.
    uint32_t textures;
    /// The one that is reflected.
    uint32_t reflected = NOTHING_REFLECTED;
};

/// The numbers that are not one layer with the alpha of its texture.
constexpr NumberedFormula NUMBERED[] = {
    { 3, GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID, 2, 1 },
    { 4, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 },
    { 5, GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID | GXVK_MATERIAL_METAL, 2, 1 },
    { 6, GXVK_FORMULA_BUILDING_TWO_LAYERS, 0, 2 },
    { 7, GXVK_FORMULA_BUILDING_LAYERS_REFLECTION, 0, 3, 2 },
    { 13, GXVK_FORMULA_BUILDING_TWO_LAYERS, GXVK_MATERIAL_SOLID, 2 },
    { 21, GXVK_FORMULA_BUILDING_BAKED, 0, 2 },
};

/// Its first texture is what it reflects, and the layers come after it.
constexpr uint32_t SHADER_LAYERS_AFTER_REFLECTION = 23;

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
    return FindNumber(shader).textures + (shader == SHADER_LAYERS_AFTER_REFLECTION);
}

uint32_t SetBuildingMaterial(GxVk::MaterialGpu& record, const BuildingSurface& material) {
    const auto texture = [&](uint32_t i) { return i < material.textures.size() ? material.textures[i] : 0; };
    NumberedFormula found = FindNumber(material.shader);

    // Until its layers are drawn, the first of them stands for it.
    const bool layersAfter = material.shader == SHADER_LAYERS_AFTER_REFLECTION;
    bool complete = !layersAfter;

    for (uint32_t i = 0; i < found.textures; i++) {
        complete &= (texture(i) & GXVK_TEXTURE_NUMBER_MASK) != 0;
    }

    if (!complete) {
        found = { material.shader, GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID, 1 };
    }

    for (uint32_t i = 0; i < found.textures; i++) {
        const bool reflected = i == found.reflected;
        record.textures[i] = WrapTextureWord(texture(layersAfter ? i + 1 : i), reflected || material.wrapU, reflected || material.wrapV);
    }

    record.flags |= found.flags;
    return found.formula;
}
