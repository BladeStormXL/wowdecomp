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
/// As FITTED_MIX_FROM and FITTED_PLAIN_TEXELS of the programs.
constexpr float MIX_FROM = 0.78f;
constexpr float PLAIN_TEXELS = 1.41421356f;
/// The radius of the disc of a soft edge near the camera, in texels of the first map.
constexpr float SOFT_NEAR_TEXELS = 2.0f;
/// And the most it grows by, in yards for each yard of distance: about four pixels of a screen 1080 high. A map coarser than
/// that is read plainly, and its edge is then wider than that of the map before it.
constexpr float MOST_SOFT_BY_DISTANCE = 0.004f;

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

    outside.maps[0] = MapWord(renderer, OutsideMap(0));

    if (fitted) {
        const ShadowFit& fit = CShadowCache::s_fit;
        outside.fitted = CShadowCache::s_mapCount | (fit.soft ? FITTED_SOFT : 0) | (fit.blend ? FITTED_MIX : 0);
        std::copy(std::begin(CShadowCache::s_splits), std::end(CShadowCache::s_splits), outside.cutoff);

        // The disc of a soft edge grows with the distance, so that it is as wide on the screen everywhere: as much as the
        // coarsest map asks for where it starts to be read, which is where its texels are the largest on the screen.
        const float texels = 2.0f / static_cast<float>(CShadowCache::s_shadowSize);
        outside.softLeast = SOFT_NEAR_TEXELS * texels * CShadowCache::s_extDynShadow.m_radius;

        for (uint32_t i = 1; i < CShadowCache::s_mapCount; i++) {
            const float start = CShadowCache::s_splits[i - 1] * MIX_FROM;
            outside.softByDistance = std::max(outside.softByDistance, PLAIN_TEXELS * texels * CShadowCache::s_extShadowBands[i - 1].m_radius / start);
        }

        outside.softByDistance = std::min(outside.softByDistance, MOST_SOFT_BY_DISTANCE);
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
