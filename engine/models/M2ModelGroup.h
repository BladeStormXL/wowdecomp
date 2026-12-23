#ifndef ENGINE_SOURCE_MODEL2_M2MODELGROUP_H
#define ENGINE_SOURCE_MODEL2_M2MODELGROUP_H

#include <cstdint>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/M2Model.h"

/**
 * Draws a skin section once for each model of a group, in the group's order: they share the model file, the buffers and the
 * shaders set, and each has its bones.
 *
 * @param model  gives the model of a number, 0 to count - 1
 */
template <class F>
void DrawModelGroup(CGxBatch& batch, const M2SkinSection* section, uint32_t count, F&& model) {
    // A larger group takes several draws.
    constexpr uint32_t MODELS = 256;
    uint32_t firstBones[MODELS];

    for (uint32_t done = 0; done < count; done += MODELS) {
        const uint32_t models = count - done < MODELS ? count - done : MODELS;
        uint64_t generation = 0;
        uint32_t placed = 0;

        while (placed < models) {
            CM2Model* current = model(done + placed);

            if (!current->PlaceBones(section, firstBones[placed])) {
                return;
            }

            // The buffer was full and this model is in a new one: those before it have to follow.
            if (placed && current->m_bonePlace.generation != generation) {
                placed = 0;
                continue;
            }

            generation = current->m_bonePlace.generation;
            placed++;
        }

        g_theGxDevicePtr->DrawBones(&batch, firstBones, models);
    }
}

#endif
