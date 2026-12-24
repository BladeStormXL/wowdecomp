#pragma once

#include <cstdint>
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"

/**
 * The ambient colour inside a group of a newer building: the group's own, else that of the whole building for the doodad set that is
 * shown, else the first one the building has, else the colour of its root.
 *
 * It is one function so that the walls of a room and what stands in it can ask the same thing.
 *
 * @param doodadSet  the set the placed building shows
 */
inline CImVector BuildingAmbient(const BuildingRoot& root, const BuildingGroup& group, uint32_t doodadSet) {
    if (group.hasAmbientColor) {
        return group.ambientColor;
    }

    for (const BuildingAmbientVolume& ambient : root.globalAmbients) {
        if (ambient.doodadSet == doodadSet) {
            return ambient.color1;
        }
    }

    if (!root.globalAmbients.empty()) {
        return root.globalAmbients.front().color1;
    }

    return root.ambients.empty() ? root.ambientColor : root.ambients.front().color1;
}
