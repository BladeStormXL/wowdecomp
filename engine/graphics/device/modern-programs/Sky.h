#pragma once

// The sky of a picture: what is drawn and in which order, the meshes no file holds, the programs, and what these programs
// read. Nothing here knows a graphics device or opens a file: the caller gives what the tables and the map say, owns the
// memory, the pictures and the draws.
//
// By how often things change:
//
//     kept        the places and the indices of the dome, of the band of fog and of the clouds: the same for every map
//     a frame     the plan, the colours of the meshes, the vertices of the sun and the moons, the pixel blocks
//     a view      the vertex blocks, and the frame of the sky boxes
//
// So a mirrored view shares all but its vertex blocks with the main one. Every function is pure: the same input gives the
// same output, nothing is kept between two calls, and several threads may call at once on different memory.
//
// The sky boxes, the stars and a model of the sun and the moons are models: Model.h draws their batches, with the frame,
// the quality, the material and the state made here.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

/**
 * What a player may do without. The defaults are the full picture, and every other value only lowers it. What is off is
 * neither planned nor filled: it costs nothing.
 *
 * skyCloudLOD is the name of a setting of the game, and what it should govern here is a guess: the program of the clouds has
 * no level, so 1 to 3 draw the same today. The other names are of this library.
 */
struct SkySettings {
    /// Off: nothing is drawn, and the picture is cleared to SkyPlan::plain.
    bool sky = true;
    /// The dome alone, without the glow of the sun and without dither: one draw.
    bool domeOnly = false;
    /// The sky boxes, and with them the band of fog over the horizon. Not the model of the sun and the moons of a row.
    bool skyBoxes = true;
    /// 0: no clouds.
    uint32_t skyCloudLOD = 3;
    /// The sun and the moons, and the model that holds them where a row names one, whether that row has a box or not.
    bool planets = true;
    bool stars = true;
    /// The colour of the sun mixed into the dome around it.
    bool sunGlow = true;
    /// The fine noise that hides the steps of the colours.
    bool dither = true;

    bool operator==(const SkySettings&) const = default;
};

// ---------------------------------------------------------------------------------------------------------------
// What the caller gives
// ---------------------------------------------------------------------------------------------------------------

/// When the sky is drawn.
enum class SkyOrder : uint8_t {
    /// Before everything, on the cleared picture, with no depth test. The fog over the screen then covers it with its last
    /// slice.
    BeforeWorld,
    /// After the solid things, where no depth was written: the same picture, and fewer pixels shaded. Before the fog over
    /// the screen that fog covers it as it does a sky drawn first; after it the sky takes no fog but its own.
    AfterWorld,
};

/// How a draw of the sky meets the depth.
enum class SkyDepth : uint8_t {
    /// No test, no write.
    None,
    /// Drawn where the depth is still the cleared one, no write: the vertices are just before SkyView::clearedDepth, so
    /// the test is "less or equal" for a depth cleared to 1 and "greater or equal" for one cleared to 0.
    WhereCleared,
};

/// The six colours of the dome, from the top down. The top has the first, then a ring each, and the horizon and all that
/// is under it the last, the fog.
struct SkyColours {
    Vector3 top;
    Vector3 middle;
    Vector3 upperBand;
    Vector3 lowerBand;
    Vector3 smog;
    Vector3 fog;
};

/**
 * The light of the sky of a frame, blended to one set by the caller as the light of the frame is. Every colour is in the
 * space of the picture: with linear, a linear one. Where a program raises a colour itself, the fillers undo it first.
 */
struct SkyLight {
    SkyColours colours;
    /// The colour of the band of fog over the horizon, which a sky box may ask for. Which colour of the tables it is rests
    /// on names alone.
    Vector3 bandColour;
    /// Toward the sun, in the world's axes. Zero: no glow, and the clouds take no sun.
    Vector3 towardSun;
    /// The cosine of the angle from the sun at which its glow starts: 1 or more, none.
    float glowStart = 1.0f;
    Vector3 glowColour;
    /// How much of the glow colour is mixed in next to the sun, over the horizon and under it.
    float glowStrength = 0.0f;
    float glowStrengthBelow = 0.0f;
    /// Multiplies the picture of the clouds; the alpha is their density, 0 for none.
    Vector3 cloudColour = { 1.0f, 1.0f, 1.0f };
    float cloudDensity = 0.0f;
    /// What the sun adds on the thin parts of the clouds that face it.
    Vector3 cloudSunColour;
    float cloudSunStrength = 0.0f;
    /// How much of the stars is seen: 0 by day.
    float stars = 0.0f;
    /// As Light::linear.
    bool linear = false;
    /// The strength of the dither, in the units of the colours. 0: none.
    float dither = 0.0f;
};

/// The flags of the row of a sky box.
constexpr uint32_t SKY_BOX_FULL_DAY = 0x1;
constexpr uint32_t SKY_BOX_WITH_DOME = 0x2;
constexpr uint32_t SKY_BOX_FOG_BAND = 0x4;

/// One sky box of the frame: the row of a light, and how much that light weighs. Between two lights there are two; two
/// lights that name the same row are one box here, with the sum of their weights: the caller merges them.
struct SkyBox {
    uint32_t flags = 0;
    /// 0 to 1. A box that weighs nothing is not drawn.
    float weight = 0.0f;
    /// The row names a model, and it can be drawn.
    bool model = false;
    /// The same for the model of the sun and the moons of the row, which may have one without a box. It takes the place of
    /// the sun and the moons made here by its weight: they keep the rest.
    bool celestialModel = false;
};

constexpr uint32_t MAX_SKY_BOXES = 4;
constexpr uint32_t MAX_SKY_PLANETS = 3;
/// A sun or a moon in layers reads this many pictures.
constexpr uint32_t SKY_PLANET_PICTURES = 8;

/**
 * The sun or a moon: a square that faces the eye.
 *
 * In layers, the eight pictures are, in order: the body; a mask whose red is the share of the plain colour; a second and a
 * third body, each mixed in by its alpha times the alpha of a mask, pictures 4 and 7; and one put over all, picture 5, by its
 * alpha times that of picture 6. The masks 4, 7 and 6 move by the three transforms, in that order. What the tables give for
 * each of them is not known.
 */
struct SkyPlanet {
    /// Toward it, in the world's axes; not zero.
    Vector3 toward = { 0.0f, 0.0f, 1.0f };
    /// The side of the square, as seen from a distance of 1.
    float size = 0.1f;
    /// In the space of the picture, as those of SkyLight. In linear light the program raises its pictures as it does this
    /// colour: they are given as they are stored, not as pictures the card brings to linear itself.
    Vector3 colour = { 1.0f, 1.0f, 1.0f };
    float alpha = 1.0f;
    /// The height over the horizon, at a distance of 1, from which a corner of the square is whole; under it, the corner fades
    /// down to nothing on the horizon, and the square between its corners. More than 0, to 1. The default is chosen: about three degrees.
    float fadeHeight = 0.05f;
    bool layered = false;
    /// Slots in the shared image array: the first alone without layers.
    std::array<uint32_t, SKY_PLANET_PICTURES> pictures = {};
    std::array<ModelTextureTransform, 3> transforms;
};

/// What the caller has for the sky of a frame.
struct SkyInputs {
    SkyLight light;
    std::array<SkyBox, MAX_SKY_BOXES> boxes;
    uint32_t boxCount = 0;
    std::array<SkyPlanet, MAX_SKY_PLANETS> planets;
    uint32_t planetCount = 0;
    /// There is a picture of clouds to draw.
    bool cloudPicture = false;
    /// There is a model of stars to draw.
    bool starModel = false;
    SkyOrder order = SkyOrder::BeforeWorld;
    /// The weight from which a sky box hides what is behind it. Chosen: a whole one alone.
    float wholeBox = 1.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The plan
// ---------------------------------------------------------------------------------------------------------------

enum class SkyPart : uint8_t {
    Dome,
    /// A model: its batches go through Model.h.
    Stars,
    Planet,
    Clouds,
    /// A model, SkyStep::index of SkyInputs::boxes.
    Box,
    /// The model of the sun and the moons of that box.
    CelestialBox,
    FogBand,
};

/// How a step is put over what is there. The factors are those of the colour, of the step then of what is there.
enum class SkyBlend : uint8_t {
    /// It replaces what is there.
    None,
    /// alpha, 1 - alpha.
    Alpha,
    /// As each batch of the model says, with ModelState::alpha multiplied by SkyStep::alpha.
    OfBatches,
};

struct SkyStep {
    SkyPart part = SkyPart::Dome;
    /// Of SkyInputs::boxes or planets.
    uint8_t index = 0;
    SkyBlend blend = SkyBlend::None;
    /// Of the whole step, 0 to 1: in the colours of its vertices for the meshes made here, for the caller to give its models.
    float alpha = 1.0f;
    /// Empty for a model.
    ProgramPair programs;

    bool operator==(const SkyStep&) const = default;
};

constexpr uint32_t MAX_SKY_STEPS = 4 + MAX_SKY_PLANETS + 2 * MAX_SKY_BOXES;

/**
 * The sky of a frame, in the order of its draws. No step writes depth, normals or anything but the colours: the passes
 * that follow find the depth as it was cleared.
 */
struct SkyPlan {
    /// False: no step; the picture is cleared to plain and that is the sky.
    bool drawn = false;
    /// The colour of the horizon. What the picture is cleared to in any case.
    Vector3 plain;
    SkyDepth depth = SkyDepth::None;
    std::array<SkyStep, MAX_SKY_STEPS> steps;
    uint32_t stepCount = 0;

    bool operator==(const SkyPlan& other) const {
        return this->drawn == other.drawn && this->plain.x == other.plain.x && this->plain.y == other.plain.y && this->plain.z == other.plain.z && this->depth == other.depth
            && this->steps == other.steps && this->stepCount == other.stepCount;
    }
};

/**
 * What is drawn for these settings and this frame, into @p plan, all of which is written.
 *
 * The dome, the stars, the sun, the moons and the clouds are left out when a sky box of SkyInputs::wholeBox or more does not ask
 * for the dome (SKY_BOX_WITH_DOME). Boxes are drawn in the order given, each faded by its weight; the band of fog comes last,
 * faded by the weights of the boxes that ask for it. The alpha of the step of a planet is its own times what the models of
 * the sun and the moons leave it.
 */
void PlanSky(const SkySettings& settings, const SkyInputs& inputs, SkyPlan& plan);

/// The two programs of a part that is no model; empty ones for a model.
ProgramPair SkyPrograms(SkyPart part, bool layered);

// ---------------------------------------------------------------------------------------------------------------
// The meshes
// ---------------------------------------------------------------------------------------------------------------
//
// A vertex of the dome, of the band and of the clouds has two streams: its place, kept, three floats; and what a frame gives
// it, four floats of colour, then for the clouds two of coordinates. The programs read the place at location 0, the colour
// at 1 and the coordinates at 2. All are lists of triangles, drawn from both sides.
//
// The places are those of a sphere of radius 1 whose centre is under the eye: a height on the sphere is told in half turns
// from its top, 0, to its bottom, 1. The heights of the dome and of the clouds are the caller's. Each is one ring of
// vertices, evenly around from the world's y toward its x, and the top and the bottom one vertex. The vertices are in the
// order of the heights, and the triangles too: from each height to the next, around as the vertices are.

/// The most vertices around a ring.
constexpr uint32_t SKY_MOST_SEGMENTS = 64;
constexpr float SKY_HIGHEST_EYE = 0.9f;

/**
 * The sphere, and how fine the meshes are: the same for all that is made and filled for a sky. The defaults are plain numbers
 * chosen here: rings that look round, and a horizon at a third of the way from the top to the bottom.
 */
struct SkyShape {
    /// Vertices around the dome and the band, and around the clouds: 3 to SKY_MOST_SEGMENTS.
    uint32_t domeSegments = 32;
    uint32_t cloudSegments = 32;
    /// How far the eye is over the centre of the sphere, 0 to SKY_HIGHEST_EYE: the higher, the flatter the sky over it.
    float eye = 0.5f;
};

/// What the caller chooses for a height of the clouds.
struct SkyCloudRing {
    /// How much of the clouds is seen there, 0 to 1.
    float alpha = 1.0f;
    /// How far from its middle the picture is read there, in repeats of it: with 0 at the top and 0.5 at the last height the
    /// whole picture is seen, once. The way from one to the other is how the picture bends over the sky.
    float reach = 0.0f;
};

/// The height of the horizon on the sphere: where it is as high as the eye.
float SkyHorizon(const SkyShape& shape);

/// The rings of the dome: as many as SkyColours has colours between the top and the bottom.
constexpr uint32_t SKY_DOME_RINGS = 5;
/// Its heights: the top, the rings and the bottom.
constexpr uint32_t SKY_DOME_HEIGHTS = SKY_DOME_RINGS + 2;

constexpr uint32_t SkyDomeVertices(const SkyShape& shape) {
    return 2 + SKY_DOME_RINGS * shape.domeSegments;
}

constexpr uint32_t SkyDomeIndices(const SkyShape& shape) {
    return 3 * (2 * shape.domeSegments + 2 * (SKY_DOME_RINGS - 1) * shape.domeSegments);
}

constexpr uint32_t SkyBandVertices(const SkyShape& shape) {
    return 1 + 2 * shape.domeSegments;
}

constexpr uint32_t SkyBandIndices(const SkyShape& shape) {
    return 3 * 3 * shape.domeSegments;
}

/// How high the band of fog ends, for a horizon at a distance of 1: a guess.
constexpr float SKY_BAND_TOP = 0.1f;

/// The most heights the clouds have.
constexpr uint32_t SKY_MOST_CLOUD_ROWS = 32;

/// The vertices and the indices of clouds of so many heights, 2 to SKY_MOST_CLOUD_ROWS.
constexpr uint32_t SkyCloudVertices(const SkyShape& shape, uint32_t rows) {
    return 1 + (rows - 1) * shape.cloudSegments;
}

constexpr uint32_t SkyCloudIndices(const SkyShape& shape, uint32_t rows) {
    return 3 * (shape.cloudSegments + 2 * (rows - 2) * shape.cloudSegments);
}

constexpr uint32_t SKY_PLANET_VERTICES = 4;
constexpr std::array<uint16_t, 6> SKY_PLANET_INDICES = { 0, 1, 2, 1, 3, 2 };

constexpr size_t SKY_COLOUR_BYTES = 16;
constexpr size_t SKY_CLOUD_VERTEX_BYTES = 24;
constexpr size_t SKY_PLANET_VERTEX_BYTES = 36;

/**
 * The places and the indices of the dome.
 *
 * @param heights  SKY_DOME_HEIGHTS of them, each greater than the one before: 0, the rings, 1. FillSkyDomeColours gives the ring
 *                 before the bottom the colour of the fog, so it belongs on the horizon, at SkyHorizon
 * @return false, with nothing written, for other heights, for a shape out of its bounds and for memory that is too small
 */
bool MakeSkyDome(const SkyShape& shape, std::span<const float> heights, std::span<Vector3> places, std::span<uint16_t> indices);

/// The colours of the dome for a frame, SKY_COLOUR_BYTES a vertex.
bool FillSkyDomeColours(const SkyShape& shape, const SkyLight& light, std::span<std::byte> to);

/// The band of fog: a ring on the horizon, one over it, and the bottom.
bool MakeSkyBand(const SkyShape& shape, std::span<Vector3> places, std::span<uint16_t> indices);

/// Its colours: whole on the horizon and under it, nothing at its top. @p alpha is that of its step.
bool FillSkyBandColours(const SkyShape& shape, const SkyLight& light, float alpha, std::span<std::byte> to);

/**
 * The cap of the clouds, from the top down.
 *
 * @param heights  2 to SKY_MOST_CLOUD_ROWS of them, each greater than the one before and all under 1: 0, then the rings. The
 *                 last belongs on the horizon, at SkyHorizon, or past it
 * @return false, with nothing written, for other heights, for a shape out of its bounds and for memory under
 *         SkyCloudVertices and SkyCloudIndices of them
 */
bool MakeSkyClouds(const SkyShape& shape, std::span<const float> heights, std::span<Vector3> places, std::span<uint16_t> indices);

/**
 * What a frame gives the vertices of the clouds, SKY_CLOUD_VERTEX_BYTES each: the colour, and where the picture is read. The
 * programs move no picture, so the drift is in the coordinates. The picture is read around its middle, on a circle for each
 * height.
 *
 * @param rings  one for each height given to MakeSkyClouds
 * @param drift  how far the picture has moved, in repeats of it, along its two axes: speed times time, which the caller keeps
 *               in doubles and brings back to one repeat
 * @return false, with nothing written, for rings that are too few or too many, for an alpha not from 0 to 1, for a
 *         reach that is not finite, for a shape out of its bounds and for memory under SkyCloudVertices of them
 */
bool FillSkyCloudVertices(const SkyShape& shape, const SkyLight& light, std::span<const SkyCloudRing> rings, Vector2 drift, std::span<std::byte> to);

/**
 * The four vertices of a sun or a moon, SKY_PLANET_VERTEX_BYTES each: place, colour, coordinates, at locations 0, 1 and 2.
 * It fades out from SkyPlanet::fadeHeight down to the horizon.
 *
 * @param alpha   that of its step, which holds SkyPlanet::alpha already
 * @param linear  SkyLight::linear
 * @return false, with nothing written, for a SkyPlanet::fadeHeight out of its bounds and for memory that is too small
 */
bool FillSkyPlanetVertices(const SkyPlanet& planet, float alpha, bool linear, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The blocks and the records
// ---------------------------------------------------------------------------------------------------------------

/// What a view gives.
struct SkyView {
    /// As in Frame. Where it moves is not read: the sky is around the eye.
    Matrix groundToView;
    Matrix viewToClip;
    /// The size of the dome, of the clouds and of the distance of the sun. Any size gives the same picture: every vertex of
    /// the sky is put at one depth, so neither end of the view cuts it. Not 0.
    float scale = 100.0f;
    /// SkyPlan::depth. It changes the test of the draws, not what is filled here.
    SkyDepth depth = SkyDepth::None;
    /// What the depth is cleared to, 1 or 0. The sky lies just before it in both orders.
    float clearedDepth = 1.0f;
    /// The same as SkyLight::linear of the frame, or the dome is mixed in one space and shaded in the other.
    bool linear = false;
};

constexpr size_t SKY_VIEW_BYTES = 144;
constexpr size_t SKY_PLANET_VIEW_BYTES = 256;
constexpr size_t SKY_DOME_PIXEL_BYTES = 96;
constexpr size_t SKY_CLOUD_PIXEL_BYTES = 80;
constexpr size_t SKY_PLANET_PIXEL_BYTES = 16;
/// A block of zeros this long is read by the programs of the clouds and of the planets.
constexpr size_t SKY_ZERO_BYTES = 144;

/// Vertex stage, a block for each view: serves the dome, the band and the clouds.
bool FillSkyView(const SkyView& view, std::span<std::byte> to);

/// Vertex stage, a block for each planet of each view. Without layers the block of FillSkyView serves as well.
bool FillSkyPlanetView(const SkyView& view, const SkyPlanet& planet, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the glow of the sun and the dither of the dome and of the band.
bool FillSkyDomePixel(const SkySettings& settings, const SkyLight& light, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the sun on the clouds, and their dither.
bool FillSkyCloudPixel(const SkySettings& settings, const SkyLight& light, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the planets.
bool FillSkyPlanetPixel(const SkyLight& light, std::span<std::byte> to);

/// Slots in the shared arrays.
struct SkySlots {
    /// A flat black picture, for what is not read.
    uint32_t black = 0;
    /// The pattern of the dither, 128 by 128, read texel by texel. The black one with SkyLight::dither at 0.
    uint32_t dither = 0;
    uint32_t clouds = 0;
    /// One that repeats, for the clouds, and one that clamps, for the planets.
    uint32_t repeatSampler = 0;
    uint32_t clampSampler = 0;
};

/// Where the caller has put the blocks: addresses the graphics card reads, multiples of 16.
struct SkyBlocks {
    uint64_t view = 0;
    uint64_t domePixel = 0;
    uint64_t cloudPixel = 0;
    uint64_t planetPixel = 0;
    /// SKY_ZERO_BYTES of zeros, also given to the registers these programs do not read.
    uint64_t zeros = 0;
};

/// The record of a step that is no model, for the pixel stage. False for a model.
///
/// @param planet  for a planet, its pictures; null otherwise
bool FillSkyPixelRecord(SkyPart part, const SkySlots& slots, const SkyBlocks& blocks, const SkyPlanet* planet, std::span<std::byte> to);

/// The same for the vertex stage.
///
/// @param view  SkyBlocks::view, or for a planet in layers the address of its own block
bool FillSkyVertexRecord(SkyPart part, uint64_t view, uint64_t zeros, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The models of the sky
// ---------------------------------------------------------------------------------------------------------------

/**
 * The frame the batches of a model of the sky are filled with, in place of that of the picture: around the eye, without a
 * fog, and flat just before the cleared depth, whatever its size. The model's own placement, turned as the row says and never moved, goes to
 * ModelPlacement as for any model. FillProjection of this frame gives the vertex block of these batches.
 */
SceneFrame MakeSkyBoxFrame(const SceneFrame& frame, const SkyView& view);

/// The quality of these batches: that of the player's models, without what a sky cannot have: no shadow, no occlusion, no
/// local light, no fog, no fog grid, no soft edge.
ModelQuality SkyBoxQuality(const ModelQuality& player);

/// The material of a batch of a model of the sky: never fogged, and blended where a fade must show on a batch that hides
/// what is behind it. No batch of the sky writes depth, whatever writesDepth says: the plan's depth mode wins.
ModelMaterial MakeSkyBoxMaterial(const ModelMaterial& material, float alpha);

/**
 * Its state: it takes no fog, and it fades by the alpha of its step as its blend allows. What is blended or added by its
 * alpha fades by it; what is added whole by its colour; ModelBlend::AddedOver by both. What multiplies is drawn on that
 * share of its pixels (ModelState::drawnShare), which is a guess.
 *
 * @param blend  of the material MakeSkyBoxMaterial gave
 */
ModelState MakeSkyBoxState(const ModelState& state, ModelBlend blend, float alpha);

/**
 * Where the animation of a sky box stands. A box of a full day (SKY_BOX_FULL_DAY) follows the hour: its place is the share
 * of the day times the length of its animation. Any other runs with the seconds of the game, over and over.
 *
 * @param dayShare  0 at midnight to 1 at the next
 * @param seconds   since any start, in doubles
 * @param length    of the animation, in milliseconds; 0: it does not move
 * @return milliseconds into the animation
 */
double SkyBoxTime(uint32_t flags, double dayShare, double seconds, uint32_t length);

/**
 * The order of the batches of a model of the sky: by their priority plane, rising, then as the file has them.
 *
 * @param order  as many numbers as there are planes
 */
bool OrderSkyBoxBatches(std::span<const int8_t> planes, std::span<uint32_t> order);

} // namespace ModernPrograms
