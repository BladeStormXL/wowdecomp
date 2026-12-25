#include "engine/graphics/shader-effects/ShadowRecords.h"

#include <algorithm>
#include <iterator>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C44Matrix.h"

namespace {

/// Of a map in CShadowCache::s_shadowMatrices.
constexpr uint32_t ROWS = 3;
/// In ShadowGpu::fitted, after the number of maps.
constexpr uint32_t FITTED_SOFT = 8;
constexpr uint32_t FITTED_MIX = 16;
/// How wide a soft edge is across the light, in yards, from a tenth of the shadow to nine tenths, whatever the map, its size and
/// the distance.
constexpr float SOFT_EDGE = 0.22f;
/// That of a straight edge read in a disc of radius 1.
constexpr float DISC_EDGE = 1.374f;

/**
 * The client has all of a shadow from the space of the camera. Each row, plane or direction there gives a number for a point:
 * this is the one that gives the same number for the point before the view moves it.
 */
C4Vector BeforeView(const C4Vector& row, const C44Matrix& view) {
    C4Vector moved;
    moved.x = view.a0 * row.x + view.a1 * row.y + view.a2 * row.z;
    moved.y = view.b0 * row.x + view.b1 * row.y + view.b2 * row.z;
    moved.z = view.c0 * row.x + view.c1 * row.y + view.c2 * row.z;
    moved.w = view.d0 * row.x + view.d1 * row.y + view.d2 * row.z + row.w;
    return moved;
}

uint32_t MapWord(WorldRenderer& renderer, HTEXTURE map) {
    return renderer.TextureWord(map ? TextureGetGxTex(map, 1, nullptr) : nullptr);
}

/**
 * The matrix that gives a place in one map from its place in another.
 *
 * @param to, from  three rows of four numbers each, for a point and 1
 */
void Between(const float* to, const float* from, float* between) {
    double inverse[3][3];

    for (uint32_t i = 0; i < 3; i++) {
        for (uint32_t j = 0; j < 3; j++) {
            // The cofactor of the entry across the diagonal: the rows and columns go round.
            const auto at = [&](uint32_t row, uint32_t column) { return static_cast<double>(from[row % 3 * 4 + column % 3]); };
            inverse[i][j] = at(j + 1, i + 1) * at(j + 2, i + 2) - at(j + 1, i + 2) * at(j + 2, i + 1);
        }
    }

    const double determinant = from[0] * inverse[0][0] + from[1] * inverse[1][0] + from[2] * inverse[2][0];

    for (uint32_t row = 0; row < 3; row++) {
        double last = to[row * 4 + 3];

        for (uint32_t column = 0; column < 3; column++) {
            double sum = 0.0;

            for (uint32_t i = 0; i < 3 && determinant != 0.0; i++) {
                sum += to[row * 4 + i] * inverse[i][column] / determinant;
            }

            between[row * 4 + column] = static_cast<float>(sum);
            last -= sum * from[column * 4 + 3];
        }

        between[row * 4 + 3] = static_cast<float>(last);
    }
}

/// The texture of a map of the outside, the one that is whole.
HTEXTURE OutsideMap(uint32_t map) {
    if (!map) {
        return CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering];
    }

    const CShadowBand& band = CShadowCache::s_extShadowBands[map - 1];
    return band.m_textures[band.m_current];
}

} // namespace

ShadowNumbers AddShadowRecords(WorldRenderer& renderer, const C44Matrix& view) {
    const uint32_t rule = CShadowCache::GetShadowValue();

    if (!rule) {
        return {};
    }

    const bool fitted = rule != GXVK_SHADOW_NEAR && CShadowCache::IsFitted();
    GxVk::ShadowGpu outside = {};
    outside.rule = fitted ? GXVK_SHADOW_FITTED : rule;
    outside.texelSize = 1.0f / static_cast<float>(CShadowCache::s_shadowSize);

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS * ROWS; i++) {
        const C4Vector row = BeforeView(CShadowCache::s_shadowMatrices[i], view);
        std::copy_n(&row.x, 4, &outside.toMap[i / ROWS][4 * (i % ROWS)]);
    }

    const C4Vector direction = BeforeView(CShadowCache::s_sunDirViewSpace, view);
    std::copy_n(&direction.x, std::size(outside.mapDirection), outside.mapDirection);

    GxVk::ShadowGpu inside = outside;
    inside.rule = GXVK_SHADOW_NEAR;
    inside.maps[0] = MapWord(renderer, CShadowCache::s_intDynShadow);
    const C4Vector cutoff = BeforeView(CShadowCache::s_cutoffPlane, view);
    std::copy_n(&cutoff.x, std::size(inside.cutoff), inside.cutoff);

    if (fitted) {
        // It has a square of its own.
        for (uint32_t i = 0; i < ROWS; i++) {
            const C4Vector row = BeforeView(CShadowCache::s_intShadowMatrix[i], view);
            std::copy_n(&row.x, 4, &inside.toMap[0][4 * i]);
        }

        Between(inside.toMap[0], outside.toMap[0], inside.toMap[1]);
        inside.fitted = 1;
    }

    outside.maps[0] = MapWord(renderer, OutsideMap(0));

    if (fitted) {
        const ShadowFit& fit = CShadowCache::s_fit;
        outside.fitted = CShadowCache::s_mapCount | (fit.soft ? FITTED_SOFT : 0) | (fit.blend ? FITTED_MIX : 0);
        std::copy(std::begin(CShadowCache::s_splits), std::end(CShadowCache::s_splits), outside.cutoff);

        outside.softRadius = SOFT_EDGE / DISC_EDGE;
    }

    if (rule == GXVK_SHADOW_NEAR) {
        std::copy(std::begin(inside.cutoff), std::end(inside.cutoff), outside.cutoff);
    } else {
        // The maps hold the buildings too, whose shadow falls at any height: nothing is cut.
        for (uint32_t i = 1; i < CShadowCache::NUM_MAPS; i++) {
            outside.maps[i] = MapWord(renderer, OutsideMap(i));
        }
    }

    return { renderer.AddShadow(outside), renderer.AddShadow(inside) };
}

bool HasSunMaps() {
    // Maps without a depth format hold distances, which nothing compares.
    return CShadowCache::GetShadowValue() && CShaderEffect::s_usePcfFiltering;
}

BuildingSunMaps FindSunMaps(const C44Matrix& view) {
    const uint32_t rule = CShadowCache::GetShadowValue();
    BuildingSunMaps sun;

    if (!HasSunMaps()) {
        return sun;
    }

    static_assert(CShadowCache::NUM_MAPS == BuildingSunMaps::MOST);
    const bool fitted = rule != GXVK_SHADOW_NEAR && CShadowCache::IsFitted();
    sun.count = rule == GXVK_SHADOW_NEAR ? 1 : fitted ? CShadowCache::s_mapCount : CShadowCache::NUM_MAPS;
    sun.isFirstForMoving = rule == GXVK_SHADOW_BANDS && !fitted;
    sun.isWhole = fitted;

    if (fitted) {
        std::copy_n(std::begin(CShadowCache::s_splits), sun.count, sun.farthest.begin());
    }

    for (uint32_t map = 0; map < sun.count; map++) {
        const HTEXTURE texture = OutsideMap(map);
        sun.textures[map] = texture ? TextureGetGxTex(texture, 1, nullptr) : nullptr;

        for (uint32_t row = 0; row < ROWS; row++) {
            const C4Vector numbers = BeforeView(CShadowCache::s_shadowMatrices[map * ROWS + row], view);

            for (uint32_t i = 0; i < 4; i++) {
                sun.toMap[map].m[i * 4 + row] = (&numbers.x)[i];
            }
        }
    }

    return sun;
}
