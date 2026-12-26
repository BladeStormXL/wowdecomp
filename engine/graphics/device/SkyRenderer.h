#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Sky.h"

class CGxTex;

/** The shape of the sky, the same for all pictures: the meshes are made again when it changes. */
struct SkyMeshes {
    ModernPrograms::SkyShape shape;
    /// As for MakeSkyDome.
    std::array<float, ModernPrograms::SKY_DOME_HEIGHTS> domeHeights = {};
    /// As for MakeSkyClouds: none for a sky without clouds.
    std::span<const float> cloudHeights;
};

/** The sky of a view. It is read during the call alone. */
struct SkyPicture {
    ModernPrograms::SkySettings settings;
    /// All but the slots of the pictures of the planets, which the renderer has from `planets`.
    ModernPrograms::SkyInputs inputs;
    ModernPrograms::SkyPlan plan;
    /// With the clip space of the game: the renderer turns it for its device.
    ModernPrograms::SkyView view;
    SkyMeshes meshes;
    /// Of the vertices of the dome under its top, ring after ring from the highest, each from the second axis toward the first and
    /// SkyShape::domeSegments long. The rings that are not there, or all, have the colours of the light, the same all around.
    std::span<const ModernPrograms::Vector3> ringColours;
    /// One layer each, in the order of the inputs.
    std::array<CGxTex*, ModernPrograms::MAX_SKY_PLANETS> planets = {};
    CGxTex* clouds = nullptr;
    /// As for FillSkyCloudVertices: one for each height of the clouds, and how far their picture has moved.
    std::span<const ModernPrograms::SkyCloudRing> cloudRings;
    ModernPrograms::Vector2 cloudDrift;
};

/**
 * Draws the parts of a sky that are no models with the programs of the player's files (modern-programs/Sky.h): the dome, the band of fog,
 * the clouds, the sun and the moons. The models of the plan go through ModelRenderer, in their place among these steps.
 *
 * It never waits: a sky with a part that is not ready yet is left to the caller as a whole. On the main thread, outside of jobs.
 */
class SkyRenderer {
    public:
    /// Whether the player's files have the programs of a sky: those of the dome, which no sky does without. False until they are ready.
    virtual bool HasPrograms() = 0;
    /**
     * Makes the steps of a view ready, before any of them is drawn. It asks for what is missing.
     *
     * @return whether all steps that are no models can be drawn
     */
    virtual bool Prepare(const SkyPicture& picture) = 0;
    /// Draws a step of the last Prepare that said yes, which is no model, in the viewport and the scissor of now.
    virtual void Draw(uint32_t step) = 0;

    protected:
    ~SkyRenderer() = default;
};
