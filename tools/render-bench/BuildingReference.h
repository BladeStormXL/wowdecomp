#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "engine/math/c4vector.h"
#include "tools/render-bench/Image.h"

/**
 * The surfaces of the newer buildings computed on the processor, to compare with those no program of the game draws. It knows
 * the numbers of the files and the table of what each means, and nothing of our programs: an error in one of the two shows.
 */

struct ReferenceVertex {
    C3Vector position;
    /// Of length 1.
    C3Vector normal;
    /// The first color: a light made in advance, and how much of the light comes from outside.
    C4Vector light;
    /// How much of the first texture is over the second: the alpha of the second color.
    float layer = 1.0f;
    C2Vector texcoords[4];
    /// Of the first three layers of number 23, then of its tint.
    C4Vector weights;
};

/** A square one, with one level: the picture has to show it larger than it is. Without texels it is missing. */
struct ReferenceTexture {
    std::span<const CImVector> texels;
    uint32_t size = 0;
    /// Whether it repeats past its edges, or holds the color of the edge.
    bool wrapU = true;
    bool wrapV = true;
};

struct ReferenceSurface {
    /// The number the file gives.
    uint32_t shader = 0;
    /// In the order of the file.
    ReferenceTexture textures[9];
    /// Of number 23.
    C3Vector tint;
    float opacity = 1.0f;
    /// Whether it is mixed with what is behind it.
    bool blended = false;
};

/** A lamp as the file has it. */
struct ReferenceLamp {
    bool spot = false;
    C3Vector position;
    C3Vector color;
    float start = 0.0f;
    float end = 0.0f;
    float strength = 1.0f;
    /// Of a spot: the turns around x, y and z of one that shines up, the two angles from side to side, and how fast it fades.
    C3Vector turns;
    float inner = 0.0f;
    float outer = 0.0f;
    float falloff = 1.0f;
};

struct ReferenceLight {
    /// Only the first color of the vertices, without lamps nor what the surface gives.
    bool unlit = false;
    std::span<const ReferenceLamp> lamps;
    C3Vector sunDirection;
    C3Vector sunColor;
    C3Vector ambient;
    /// Where nothing comes from outside.
    C3Vector ambientInside;
    /// Whether the light goes from inside to outside by ReferenceVertex::light. Else all is outside.
    bool between = false;
    /// What the surface gives by itself.
    C3Vector emissive;
    /// All of it is behind something, for a light of this direction.
    bool shadowed = false;
    /// The part of it that comes from inside too, but not from one unit over this plane on, and less and less up to there.
    bool shadowedInside = false;
    C4Vector cutoff;
    C3Vector shadowDirection;
    float fogStart = 0.0f;
    float fogEnd = 0.0f;
    float fogDensity = 0.0f;
    C3Vector fogColor;
    C3Vector fogColorInside;
};

struct ReferencePicture {
    Image image;
    /// For each pixel, whether the surface is there and no edge of a triangle is near: the others are not computed.
    std::vector<bool> known;
};

/**
 * Draws triangles that do not hide one another and are all in front of the camera.
 *
 * @param clear  the color behind
 */
ReferencePicture DrawReference(const ReferenceSurface& surface, const ReferenceLight& light, std::span<const ReferenceVertex> vertices, std::span<const uint16_t> indices, const C44Matrix& view, const C44Matrix& projection,
    const CImVector& clear, uint32_t width, uint32_t height);
