#pragma once

// What the programs read of a picture, the same for the ground and for what stands on it: the view, the light, the
// fogs, and the slots of what the other passes give. Nothing here knows a graphics device.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Program.h"

namespace ModernPrograms {

struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;
};

/// A place, a direction or a colour (red, green, blue from 0 to 1), in the world's axes unless said otherwise.
struct Vector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

/**
 * Sixteen numbers in the order of the engine's 4 by 4 matrix, so that one can be copied over the other: a point is a
 * row to the left of it, and the last four numbers move it.
 *
 *     out[i] = x * m[0 + i] + y * m[4 + i] + z * m[8 + i] + m[12 + i]
 */
struct Matrix {
    std::array<float, 16> m = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
};

/// A frame holds this many fogs; a pixel mixes the first MIXED_FOGS of them.
constexpr uint32_t MAX_FOGS = 12;
constexpr uint32_t MIXED_FOGS = 4;

/**
 * One fog of a place. The defaults draw no fog.
 *
 * It has two mixtures, one on the plane and under it, one over it. For a place at some height,
 *
 *     h    = clamp((height of the place - height) * heightRange, 0, 1)
 *     over = 1 - clamp(heightCurve(1 - h), 0, 1)
 *
 * and with the default curve, over is h: 0 on the plane and under it, 1 from the thickness of the band over it. Where
 * over is 0 the fog has density, nearColour, farColour and endCurve; where it is 1 it has heightDensity,
 * lowNearColour, lowFarColour and endLowCurve. Between them it mixes the colours, and what each density lets through.
 * So, against their names, the low colours and the low curve are those of the high places.
 */
struct Fog {
    /// The share of this fog at the place. The shares of the mixed fogs are brought to a sum of 1.
    float weight = 1.0f;
    float start = 0.0f;
    /// The distance at which nothing is seen through this fog, whatever its densities, while endShare is 1: from
    /// 0.3 of it on, what is seen is held under a straight line that falls to 0 there. 0 or less is taken as the
    /// default.
    float end = 1.0e6f;
    /// On the plane and under it.
    float density = 0.0f;
    float offset = 0.0f;
    /// The world height of the fog's plane, as the tables give it: never made relative to the origin by the caller.
    float height = 0.0f;
    /// 1 / thickness of the band over the plane, the same in every space. With 0 it is the same fog at all heights.
    float heightRange = 0.0f;
    /// Over the plane, from the thickness of the band on.
    float heightDensity = 0.0f;
    float heightSlack = 0.0f;
    Vector3 nearColour;
    Vector3 farColour;
    Vector3 lowNearColour;
    Vector3 lowFarColour;
    float colourStart = 0.0f;
    /// The distance over which the near colour becomes the far one. 0 is taken as the default.
    float colourDistance = 1.0f;
    /// The cosine at which the sun's cone starts. Kept under 1.
    float sunCone = 0.0f;
    Vector3 sunColour;
    float sunStrength = 0.0f;
    /// A cubic of c = 1 - h, with h as above: x c^3 + y c^2 + z c + w.
    std::array<float, 4> heightCurve = { 0.0f, 0.0f, 1.0f, 0.0f };
    std::array<float, 4> endCurve = {};
    std::array<float, 4> endLowCurve = {};
    /// The two distances of the end fog. Equal ones are taken as the defaults.
    float endFar = 1.0f;
    float endNear = 0.0f;
    /// 1 = no end fog, 0 = the end fog alone.
    float endShare = 1.0f;
    /// The fog of older maps in place of all the above but weight, the colours and the sun: what is seen through it is
    /// a straight line from 1 at start to 0 at end, raised to olderPower. It is the same at all heights, so its low
    /// colours do not show in it; near still becomes far by colourStart and colourDistance: give both the same colour
    /// for a fog of one. Where it is the first of several fogs the others take their colours from it, the low ones
    /// too. Without an end above 0 and past start, or without a power above 0, it draws nothing, and neither does one
    /// whose end or power is infinite.
    bool older = false;
    float olderPower = 1.0f;
};

/**
 * The light of a place, blended to one set. There is no "off" for the ambient colours: black ones give a black
 * picture, so the defaults are white.
 */
struct Light {
    /// The way the sunlight travels, unit length, in the world's axes. Zero: no sun.
    Vector3 sunDirection;
    Vector3 sunColour;
    Vector3 skyAmbient = { 1.0f, 1.0f, 1.0f };
    Vector3 horizonAmbient = { 1.0f, 1.0f, 1.0f };
    Vector3 groundAmbient = { 1.0f, 1.0f, 1.0f };
    Vector3 highlightColour;
    float highlightStrength = 0.0f;
    /// The light is added up in linear space.
    bool linear = false;
};

/**
 * What is the same for all draws of a picture, whatever they draw.
 *
 * The ground and what stands on it share a space, ground space: the world, with its axes, moved so that Frame::origin is
 * at 0. The matrices start from it. Far from the middle of the world a matrix that starts from the world would hold the
 * place of the eye rounded, and what is drawn would move by that rounding.
 *
 * The origin, the places of what is drawn and the heights of the fogs are given as world places. They are only used as
 * differences with the origin, never put through a matrix. One thing needs the origin itself: a layer of a building that
 * lies on the world, as those of the ground do. Directions are the same in both spaces.
 */
struct Frame {
    /// Ground space to view, where x is right, y is up and z is forward: the view matrix made from the eye minus the
    /// origin, a subtraction the caller makes before the matrix. It turns and moves, it does not scale.
    Matrix groundToView;
    /// From view space on: it does not depend on the origin.
    Matrix viewToClip;
    /// The same two of the frame before, for the passes that write motion: no block written here reads them yet. The
    /// programs take a place back from today's view space and put it through these, so the first one starts from the
    /// ground space of this frame too: it is made from the eye of the frame before minus the origin of this one.
    Matrix previousGroundToView;
    Matrix previousViewToClip;
    uint32_t width = 0;
    uint32_t height = 0;
    /// A world place: what all places of ground space are relative to. Only its difference with the place
    /// of what is drawn and with a fog's height is used, and where it falls between two repeats of a layer on the world.
    Vector3 origin;
    Light light;
    /// At most MAX_FOGS. Empty: the height fog is switched off.
    ///
    /// Where a pixel mixes several, the five colours (near, far, low near, low far, sun) are those of the first fog
    /// for all of them; every other value is each fog's own. The caller puts the strongest fog first, or gives the
    /// first one the blended colours.
    std::span<const Fog> fogs;
    /// Slots in the shared image array. A pass that is off has a flat picture there: white for the mask, black for
    /// the two lights and the reflection, zeros for the fog grid.
    uint32_t shadowMask = 0;
    uint32_t light0 = 0;
    uint32_t light1 = 0;
    uint32_t reflection = 0;
    uint32_t fogGrid = 0;
    /// Slots in the shared sampler array: one that repeats, for the layers, and one that clamps.
    uint32_t layerSampler = 0;
    uint32_t clampSampler = 0;
};

/// One program: the file it is in, without folder or extension, and its entry there. No file is opened for it.
struct ProgramName {
    std::string_view container;
    uint32_t entry = 0;
    Stage stage = Stage::Unknown;

    bool operator==(const ProgramName&) const = default;
};

/// The two programs of a draw.
struct ProgramPair {
    ProgramName vertex;
    ProgramName pixel;

    bool operator==(const ProgramPair&) const = default;
};

/// The sizes of the blocks that are laid the same for all draws of a picture.
constexpr size_t SCENE_BYTES = 2880;
constexpr size_t EXTRA_LIGHT_BYTES = 32;
constexpr size_t LIGHT_BYTES = 176;
constexpr size_t PROJECTION_BYTES = 256;

} // namespace ModernPrograms
