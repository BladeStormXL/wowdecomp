#pragma once

#include <array>
#include <cstdint>
#include "game/world/terrain/FogHeights.h"
#include "game/world/terrain/GroundFogs.h"

/** What the fogs of a view do to what stands at one place. */
struct SeenFog {
    /// What is left of its own colour, from 0 for nothing to 1.
    float left = 1.0f;
    /// By how much `left` changes for each yard farther on the same way, at the same height: 0 or less.
    float change = 0.0f;
    /// What the fogs lay over it by the rest.
    ModernPrograms::Vector3 colour;
};

/** A fog by the depth alone: nothing of it up to `start`, a straight line from there, and only the colour is seen from `end` on. */
struct FogLine {
    float start = 0.0f;
    float end = 0.0f;
    ModernPrograms::Vector3 colour;
};

/**
 * The fogs of a view worked out on the processor, for what is drawn by programs that know only a fog by the depth, or none: far ground,
 * particles, ribbons. It follows the rule the programs of the newer client have for a list of fogs, so that a place here and the ground
 * beside it go into the fog alike:
 *
 * - what is left falls with the distance to the eye by the density of a fog, and is held under a line that ends at the end of the fog;
 * - over the plane of a fog the second density and the low colours take the place of the first ones, by the curve of the height;
 * - the near colour becomes the far one with the distance, and that of the sun shows around the sun;
 * - the fogs are added by their shares, all with the colours of the first.
 *
 * The end fog and the slack of the height are left out: MakeGroundFogs gives neither.
 *
 * Nothing in it changes once it is made: any thread may ask.
 */
class SeenFogs {
    public:
    /// None: everything is seen.
    SeenFogs() = default;
    /**
     * @param sunDirection  the way the light of the sun travels, of length 1. Zero: no sun
     */
    SeenFogs(const GroundFogList& list, const ModernPrograms::Vector3& sunDirection);

    /**
     * @param fromEye  from the eye to the place, with the axes of the world
     * @param height   of the place in the world
     */
    SeenFog At(const ModernPrograms::Vector3& fromEye, float height) const;
    /**
     * The line that does to what is seen around a place what the fogs do there.
     *
     * A place beside the view stands for what can be seen of it at its depth, so it has the fogs of the edge of the view there, and one
     * behind the eye those of the eye. Nothing jumps while the view turns.
     *
     * @param fromEye    from the eye to the place, with the axes of the world
     * @param eyeHeight  of the eye in the world
     * @param depth      of the place along the view, under 0 behind the eye
     * @param corner     how many yards from the eye the corner of the view is at a depth of one yard, 1 or more
     */
    FogLine LineAt(const ModernPrograms::Vector3& fromEye, float eyeHeight, float depth, float corner) const;
    /// Whether one of them hides anything at all.
    bool Hides() const { return this->m_hides; }
    /// The heights at which they change.
    const FogHeights& Heights() const { return this->m_heights; }

    private:
    std::array<ModernPrograms::GroundFog, ModernPrograms::GROUND_MIXED_FOGS> m_fogs;
    uint32_t m_count = 0;
    bool m_hides = false;
    /// The band of each, in their order.
    FogHeights m_heights;
    ModernPrograms::Vector3 m_toSun;
};
