#ifndef ENGINE_SOURCE_MODEL2_M2BONEERROR_H
#define ENGINE_SOURCE_MODEL2_M2BONEERROR_H

#include <cstdint>
#include "engine/models/M2Data.h"

/**
 * Looks for the bones a model cannot be drawn with, once, when its skin is loaded: the draws do not look again.
 *
 * A vertex names its bones with a byte each. A model can have more than 256 of them, as a few of the game do, when no
 * vertex has a weight on one past the first 256. A section whose vertices name none follows the first of its palette.
 *
 * @param number  receives the number of the bone, palette or vertex that is at fault
 * @return what is wrong with the file, null when nothing is
 */
inline const char* M2FindBoneError(const M2Data& data, const M2SkinProfile& skin, uint32_t& number) {
    constexpr uint32_t NAMED_BONES = 256;

    for (uint32_t i = 0; i < skin.skinSections.count; i++) {
        const M2SkinSection& section = skin.skinSections[i];

        if (!section.boneInfluences) {
            number = section.boneComboIndex;

            if (number >= data.boneCombos.count) {
                return "a section has its palette past the end of the palettes";
            }

            number = data.boneCombos[number];

            if (number >= data.bones.count) {
                return "a section follows a bone the model does not have";
            }
        } else if (data.bones.count > NAMED_BONES) {
            const uint32_t end = section.vertexStart + section.vertexCount;
            number = end;

            if (end > skin.vertices.count || end > skin.bones.count) {
                return "a section has vertices past the end of the skin";
            }

            for (uint32_t j = section.vertexStart; j < end; j++) {
                number = skin.vertices[j];

                if (number >= data.vertices.count) {
                    return "the skin has a vertex the model does not have";
                }

                const ubyte4& weights = data.vertices[number].m_weights;

                for (uint32_t k = 0; k < 4; k++) {
                    const uint32_t combo = section.boneComboIndex + skin.bones[j].b[k];

                    if (weights.b[k] && combo < data.boneCombos.count && data.boneCombos[combo] >= NAMED_BONES) {
                        number = data.boneCombos[combo];
                        return "a vertex has a weight on a bone past the first 256";
                    }
                }
            }
        }
    }

    return nullptr;
}

#endif
