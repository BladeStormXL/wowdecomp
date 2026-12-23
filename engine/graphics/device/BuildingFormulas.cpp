#include "engine/graphics/device/BuildingFormulas.h"

#include "engine/graphics/device/world-programs/Formulas.h"

namespace {

struct NumberedFormula {
    uint32_t shader;
    BuildingFormula formula;
    /// How many textures it reads, the first ones of the file.
    uint32_t textures;
};

constexpr BuildingFormula SOLID_LAYER = { GXVK_FORMULA_BUILDING_ONE_LAYER, GXVK_MATERIAL_SOLID };

/// The numbers that are not one layer with the alpha of its texture.
constexpr NumberedFormula NUMBERED[] = {
    { 3, { GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID }, 2 },
    { 4, SOLID_LAYER, 1 },
    { 5, { GXVK_FORMULA_BUILDING_REFLECTION, GXVK_MATERIAL_SOLID | GXVK_MATERIAL_METAL }, 2 },
    { 6, { GXVK_FORMULA_BUILDING_TWO_LAYERS, 0 }, 2 },
    { 7, { GXVK_FORMULA_BUILDING_LAYERS_REFLECTION, 0 }, 3 },
    { 13, { GXVK_FORMULA_BUILDING_TWO_LAYERS, GXVK_MATERIAL_SOLID }, 2 },
    { 21, { GXVK_FORMULA_BUILDING_BAKED, 0 }, 2 },
};

} // namespace

BuildingFormula FindBuildingFormula(uint32_t shader, uint32_t textures) {
    for (const NumberedFormula& numbered : NUMBERED) {
        if (numbered.shader == shader) {
            const uint32_t needed = (1u << numbered.textures) - 1;
            return (textures & needed) == needed ? numbered.formula : SOLID_LAYER;
        }
    }

    return { GXVK_FORMULA_BUILDING_ONE_LAYER, 0 };
}
