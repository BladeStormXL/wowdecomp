#pragma once

// The batches of a newer model that are laid on what is behind them: cracks, pools and stains whose file is one flat sheet. The sheet
// itself is not drawn. A box around it is, and each pixel of the box takes the place that the depth of the screen holds there, looks
// where this place falls in the box, and draws the point of the sheet over or under it, or nothing outside. Nothing here
// knows a graphics device: the caller owns the memory, the addresses and the slots.
//
// Three things are apart:
//
//     kept        the shape of a sheet (MakeDecalShape), once for each batch of a file
//     each frame  the state of the batch, its place, and the three blocks filled from them
//     each draw   two records
//
// One box a draw: these programs take no number of a copy.
//
// How it is drawn, the same for every choice. None of it is said by the programs, it follows from what they do:
//
//     the mesh        DecalBoxVertices and DecalBoxIndices, a box of 1 around 0, the same for all
//     faces           those turned away from the eye alone: every pixel of the box comes once, and they are still there with the eye
//                     inside the box, where the others are behind it
//     depth           neither tested nor written: what is behind the box or in front of it is cut by the program. The depth
//                     buffer may be bound to nothing. A caller that wants the test keeps what is behind the depth held: the
//                     back faces with greater or equal
//     blending        by ModelMaterial::blend, as the other batches of a model
//     when            after every solid thing and the sky, before the copy of the scene the water takes and before the fog
//                     over the screen, so that both have it. After that fog with DecalState::afterScreenFog. Never between what writes
//                     SceneFrame::viewDepth and the solid things that are not in it
//
// The program finds the depth of its own pixel by the number of the pixel and not by the clip space, and the way to it by what the
// vertices give at this pixel. So a viewport moved by a part of a pixel changes nothing, as long as the depth was drawn with the same.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The sheet and its box
// ---------------------------------------------------------------------------------------------------------------

/// A vertex of the sheet as the file has it, in the space of the model.
struct DecalVertex {
    Vector3 place;
    Vector3 normal;
    /// The two sets of the file; 0 for the second in a file that lacks it.
    std::array<Vector2, 2> coordinates;
};

/// How a set of coordinates lies on the sheet: x and y of the box and 1, each multiplied with a number and added.
struct DecalCoordinates {
    std::array<float, 3> u = {};
    std::array<float, 3> v = {};
};

/**
 * A flat sheet and the box around it, kept with the batch. Its axes are those of the first set of coordinates: x is where the first
 * number grows, z is the side the normals of the file look to.
 */
struct DecalShape {
    /// From the box to the model. The middle of the sheet is at 0, the box is not scaled: it is as large as the sheet.
    Matrix toModel;
    /// Of the sheet. z is what it bulges, nearly 0: DecalState::reach gives the box its height.
    Vector3 size;
    std::array<DecalCoordinates, 2> coordinates;
};

/**
 * The shape of the vertices of a batch.
 *
 * @return false for what is no flat sheet with coordinates laid evenly over it: a sheet that bends, a line, a picture that is not
 *         turned, moved and stretched as one piece. The box cannot stand for it, and the batch keeps the drawing it has
 */
bool MakeDecalShape(std::span<const DecalVertex> vertices, DecalShape& shape);

/// How far the box goes over the sheet and under it, in yards of the world. A guess: the programs take any height and the files
/// have none. It is what the older client takes for its own batches laid on the ground.
constexpr float DECAL_REACH = 2.0f;

/// What a caller says of a decal beyond the state of the batch.
struct DecalState {
    /// Over the sheet and under it. The decal is whole on the sheet and fades toward both ends: with t = (distance / reach)^3, held to
    /// 1, by 1 - t^2 (3 - 2 t). It is at 0.96 half way and at 0.48 at eight tenths. Held above 0.
    float reach = DECAL_REACH;
    /// Faces that turn away from the front of the sheet lose it: by clamp((cosine - 0.7) / 0.3, 0, 1), so nothing at 45 degrees.
    /// Without, the picture is drawn out along the walls that stand in the box. The programs have both, and nothing says
    /// which one a file asks for: off changes nothing.
    bool cutByNormal = false;
    /// Drawn after the fog over the screen (ScreenFog.h): the batch reads the grid of lit fog itself. Without, that pass puts the
    /// fog over the decal and what it lies on together.
    bool afterScreenFog = false;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// What decides the programs of a decal.
struct DecalKind {
    /// As in ModelMaterial.
    uint16_t shader = 0;
    uint8_t textureCount = 1;
    ModelBlend blend = ModelBlend::Opaque;
    /// ModelMaterial::unlit. Such a decal has the programs of the full light always: those of the simple one draw it black.
    bool unlit = false;
    /// Read: shadows and occlusion together, and fullLight. The others count in the filling alone. softEdges means nothing here: a decal lies
    /// on what is behind it.
    ModelQuality quality;
    /// The lights and the shadow of a decal are those of the surface it lies on, so it finds them in the pictures of the screen, blended or
    /// not. With LightSource::Cells it has no lamp and no shadow: these programs know no lists. shadowMaps is not read.
    SceneWays ways;
    /// The setting projectedTextures of the game, on. Off: such a batch is not drawn at all, as the older client does with its own
    /// projected batches. That it is so for these is a guess.
    bool projectedTextures = true;

    bool operator==(const DecalKind&) const = default;
};

DecalKind MakeDecalKind(const ModelMaterial& material, const ModelQuality& quality, const SceneWays& ways);

enum class DecalChoice : uint8_t {
    Chosen,
    /// The setting is off: draw nothing for this batch.
    Off,
    /// A shader these programs cannot do. They multiply their textures, once or twice, and know neither a mirror of the surroundings, nor
    /// a layer that is added, nor an edge that fades by the eye. The batch keeps the drawing it has.
    Shader,
    /// No texture, or a blend past the last one.
    Refused,
};

/// The programs of a kind. @p programs is empty for any other answer than Chosen.
DecalChoice ChooseDecalPrograms(const DecalKind& kind, ProgramPair& programs);

// ---------------------------------------------------------------------------------------------------------------
// The mesh
// ---------------------------------------------------------------------------------------------------------------

/// Location 0 and location 1 of the vertex program, three numbers each.
struct DecalBoxVertex {
    float place[3];
    /// The front of the sheet for all of them.
    float normal[3];
};

constexpr size_t DECAL_BOX_VERTEX_BYTES = 24;
static_assert(sizeof(DecalBoxVertex) == DECAL_BOX_VERTEX_BYTES);
constexpr uint32_t DECAL_BOX_VERTICES = 8;
constexpr uint32_t DECAL_BOX_INDICES = 36;

/// From -0.5 to 0.5 along each axis.
std::span<const DecalBoxVertex, DECAL_BOX_VERTICES> DecalBoxVertices();

/// Seen from outside the box, in the axes of the world, the three corners of a triangle turn against the clock.
std::span<const uint16_t, DECAL_BOX_INDICES> DecalBoxIndices();

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As in Model.h: every function writes one block or record, copies it over once and never reads the memory it was given. It returns
// false, with nothing written, when the memory is too small or when what is said below is not so.
//
// The placement is that of the model, with ModelPlacement::toGround. A sheet that follows a bone has that bone put before it by the
// caller: the bones are not read here, so bonesToView is refused. So is a placement with a scale of 0, which has no way back.

constexpr size_t DECAL_SURFACE_BYTES = ModelSurfaceBytes(1);
constexpr size_t DECAL_SHEET_BYTES = 624;
constexpr size_t DECAL_BOX_BYTES = 288;

/// Pixel stage, register 0: how the alpha is used, the fogs, the light. That of a batch of a model, but for the fog grid (afterScreenFog).
bool FillDecalSurface(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const DecalState& decal, const ModelQuality& quality, const ModelPlacement& copy, std::span<std::byte> to);

/// Pixel stage, register 1: the way from view space into the box, and how the textures lie on the sheet.
bool FillDecalSheet(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const DecalState& decal, const DecalShape& shape, const ModelPlacement& copy, std::span<std::byte> to);

/// Vertex stage, register 0: the box in view space, and the colour of the batch.
bool FillDecalBox(const SceneFrame& frame, const ModelState& state, const DecalState& decal, const DecalShape& shape, const ModelPlacement& copy, std::span<std::byte> to);

/// The addresses of the blocks, multiples of 16. The last five are those of the other batches of the models.
struct DecalBlocks {
    uint64_t surface = 0;
    uint64_t sheet = 0;
    uint64_t box = 0;
    uint64_t scene = 0;
    uint64_t screen = 0;
    uint64_t extraLight = 0;
    /// FillModelLight. For a copy with a light or a highlight of its own, a block of its own.
    uint64_t light = 0;
    uint64_t projection = 0;
    /// Given to the registers these programs do not read.
    uint64_t unread = 0;
};

/**
 * The record of the pixel stage, RECORD_BYTES. SceneFrame::viewDepth and SceneFrame::nearestSampler are read by every decal.
 *
 * @param normals  the slot of Picture::Normals (Passes.h), read by every decal as well: the light needs the side the surface looks to,
 *                 and its alpha says how much of it stands in a room, in place of ModelState::inRoom
 */
bool FillDecalPixelRecord(const SceneFrame& frame, const ModelMaterial& material, const DecalKind& kind, uint32_t normals, const DecalBlocks& blocks, std::span<std::byte> to);

bool FillDecalVertexRecord(const SceneFrame& frame, const DecalBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
