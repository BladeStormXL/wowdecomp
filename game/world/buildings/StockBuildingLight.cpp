#include "game/world/buildings/StockBuildingLight.h"
#include <algorithm>
#include <span>

namespace {

/// The first colour of a vertex that has no light of its own, outside.
const CImVector BARE_OUTSIDE(0, 0, 0, 0xFF);

/// What CMapObj::AttenTransVerts brings a colour to at a door: twice this is the whole light.
constexpr int32_t FADED = 127;

bool IsUnified(const BuildingRoot& root) {
    return root.flags & BuildingRoot::UNIFIED_RENDER;
}

bool IsLitAsOutside(const BuildingGroup& group) {
    return group.flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK;
}

/// The vertices of the batches between inside and outside are the first ones.
size_t CountBetween(const BuildingGroup& group) {
    return group.transBatchCount ? std::min(size_t{ group.batches[group.transBatchCount - 1].vertexEnd } + 1, group.positions.size()) : 0;
}

/**
 * A vertex between inside and outside of a unified root. The game brings its colour to a full light where it is outside and adds that to the
 * light of the day; here the fade takes the colour away instead, as in the newer client.
 */
CImVector BetweenAdded(const CImVector& color, bool isFaded) {
    const auto part = [&](uint8_t value) { return static_cast<uint8_t>(isFaded ? std::max(value - FADED * color.a / 255, 0) : value); };
    return CImVector(part(color.b), part(color.g), part(color.r), color.a);
}

/// Without UNIFIED_RENDER the colour is the light of the part inside, and multiplies that of the day outside, where it is plain by the fade.
CImVector BetweenMultiplied(const CImVector& color) {
    const auto part = [&](uint8_t value) { return static_cast<uint8_t>(value * (255 - color.a) / 255); };
    return CImVector(part(color.b), part(color.g), part(color.r), color.a);
}

} // namespace

StockBuildingLight::Colors StockBuildingLight::ColorsOf(const BuildingRoot& root, const BuildingGroup& group) {
    if (group.colors.empty()) {
        if (!IsUnified(root) || IsLitAsOutside(group)) {
            return Colors::Outside;
        }

        return group.transBatchCount ? Colors::OfVertices : Colors::Room;
    }

    const bool isBare = !IsUnified(root) && !group.transBatchCount && !group.intBatchCount;
    return isBare ? Colors::Outside : Colors::OfVertices;
}

std::vector<CImVector> StockBuildingLight::MakeColors(const BuildingRoot& root, const BuildingGroup& group) {
    const size_t count = group.positions.size();
    const size_t between = CountBetween(group);
    const uint8_t rest = IsUnified(root) && IsLitAsOutside(group) ? 0xFF : 0;
    std::vector<CImVector> colors(count, CImVector(0, 0, 0, rest));

    if (group.colors.empty()) {
        // The whole of a batch between the two has the light of outside then.
        std::fill_n(colors.begin(), between, BARE_OUTSIDE);
        return colors;
    }

    const bool isFaded = !(root.flags & BuildingRoot::NO_VERTEX_ATTENUATION);

    for (size_t i = 0; i < count; i++) {
        const CImVector& color = group.colors[i];

        if (i < between) {
            colors[i] = IsUnified(root) ? BetweenAdded(color, isFaded) : BetweenMultiplied(color);
        } else {
            colors[i] = CImVector(color.b, color.g, color.r, rest);
        }
    }

    // In no stock file does a room draw a vertex of the range of an outside batch, so none loses its light here (the buildings of render-bench
    // count them). Rooms share some with the batches between, at the doors, where the light goes to that of outside in both.
    if (!IsUnified(root)) {
        const size_t first = size_t{ group.transBatchCount } + group.intBatchCount;

        for (const BuildingBatch& batch : group.batches.subspan(std::min(first, group.batches.size()))) {
            for (size_t i = std::max(size_t{ batch.vertexStart }, between); batch.count && i <= batch.vertexEnd && i < count; i++) {
                colors[i] = BARE_OUTSIDE;
            }
        }
    }

    return colors;
}

uint32_t StockBuildingLight::DrawnBatches(const BuildingRoot& root, const BuildingGroup& group) {
    const uint32_t all = static_cast<uint32_t>(group.batches.size());
    return group.colors.empty() && !IsUnified(root) ? std::min<uint32_t>(group.extBatchCount, all) : all;
}

StockBuildingLight::BatchLight StockBuildingLight::LightOf(const BuildingRoot& root, const BuildingGroup& group, uint32_t batch, bool hasRoomFog) {
    const uint32_t flags = root.materials[group.batches[batch].material].flags;
    const bool isUnlit = flags & BuildingMaterial::F_UNLIT;
    const bool isWindow = flags & BuildingMaterial::F_WINDOW;
    const bool isUnified = IsUnified(root);
    BatchLight to;
    BuildingScene::GroupLight& light = to.light;
    light.room = isUnified ? root.ambientColor : CImVector();
    to.use.isFogged = !(flags & BuildingMaterial::F_UNFOGGED);

    if (!isUnified && group.colors.empty()) {
        light.isLitAsOutside = true;
        to.use.isUnlit = isUnlit;
        return to;
    }

    if (batch < group.transBatchCount) {
        light.isBetween = true;
        // Without UNIFIED_RENDER the game does not hear that flag here.
        light.isUnlit = isUnified && isUnlit;
        light.isWindow = isWindow && !light.isUnlit;
        // The two passes together cover what is behind, whatever the material says.
        to.use.isSolid = true;
        return to;
    }

    if (isUnified) {
        // Nor does it hear F_UNFOGGED in a unified root but between inside and outside.
        to.use.isFogged = true;

        if (IsLitAsOutside(group)) {
            light.isLitAsOutside = true;
            to.use.isUnlit = isUnlit;
            return to;
        }

        light.isWindow = isWindow;
        light.hasRoomFog = hasRoomFog;
        return to;
    }

    light.hasRoomFog = hasRoomFog;

    if (batch < uint32_t{ group.transBatchCount } + group.intBatchCount) {
        // The colours are all the light it has: neither the windows nor what glows are heard.
        to.use.hasGlow = false;
        return to;
    }

    light.isWindow = isWindow;
    light.isLitAsOutside = !isWindow;
    return to;
}
