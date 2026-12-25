#pragma once

// Which programs a batch of a model takes, and what these programs read: the constant blocks, the two records of a draw and
// the vertices. Nothing here knows a graphics device: the caller owns the memory, the addresses and the slots.
//
// The frame, the local lights by cells and the maps of the sun are those of Scene.h, filled once for the buildings and the
// models. Particles, ribbons, and the cards of flames and mists that particles make are not batches: other programs draw them.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The quality
// ---------------------------------------------------------------------------------------------------------------

/**
 * What a player may do without, with the names and the meaning of BuildingQuality where both have the thing. The defaults are
 * the full picture. What is off is neutral: the thing is missing from the picture and nothing else moves. The same
 * quality goes to the choice of the programs and to the filling.
 */
struct ModelQuality {
    /// The shadow of the sun, red in Frame::shadowMask, and the occlusion of the corners, green there. With both off the
    /// program reads no mask. With one, the caller leaves 1 in the other's colour. As for buildings, blended batches and those
    /// that find their lights by cells read no mask: they have the maps of the sun, or no shadow (SceneWays).
    bool shadows = true;
    bool occlusion = true;
    /// The local lights.
    bool localLights = true;
    /// Blended batches, and those that write no depth, add up the local lights themselves, from the lists of LightCells.
    /// Without, or for a caller that has no such lists, they take no local light, and no shadow of the sun.
    bool lightCells = true;
    /// The light of the sky, of the horizon and of the ground, each on what faces it. Without, a cheaper program that lights
    /// all sides alike and draws another picture, not a cheap version of the same one (BuildingQuality::fullLight).
    bool fullLight = true;
    /// The fogs of the frame. Without, a cheaper program that has none.
    bool fogs = true;
    /// The grid of lit fog, Frame::fogGrid, on the batches that no pass puts it over: the blended ones and those that write no
    /// depth. Without, the grid is not read.
    bool fogGrid = true;
    /// The surroundings mirrored by metal and glass, as a second layer. Without, the first layer alone where that is
    /// the same picture less the mirror, else a flat picture. A mirror whose alpha makes that of a batch stays, and so
    /// does one that is the first layer: they are the thing itself.
    bool reflections = true;
    /// The second and third layers. Without, the first layer alone, a cheaper program. They stay where they make the
    /// alpha of a batch that is not opaque, and in the shaders that fade from one picture to another, those of tabards
    /// and 34 to 36 of the pixel numbers.
    bool layers = true;
    /// Blended batches fade out where they come near what is behind them (ModelMaterial::softEdge). Without, a cheaper
    /// program that does not read SceneFrame::viewDepth, and a hard line there.
    bool softEdges = true;

    bool operator==(const ModelQuality&) const = default;
};

// ---------------------------------------------------------------------------------------------------------------
// What the caller gives
// ---------------------------------------------------------------------------------------------------------------

/// How a batch is put over what is behind it: the numbers of the files. The factors are those of the colour, of what the
/// program gives then of what is there. From Blended on: drawn after the opaque ones, without writing depth.
enum class ModelBlend : uint8_t {
    Opaque = 0,
    /// Nothing is drawn where the alpha is under 128 / 255. No blending.
    CutOut = 1,
    /// By the alpha: alpha, 1 - alpha.
    Blended = 2,
    /// Added, whatever the alpha is, which therefore fades nothing: 1, 1.
    AddedWhole = 3,
    /// Added times the alpha: alpha, 1.
    Added = 4,
    /// It multiplies what is behind: the colour that is there, 0. White changes nothing.
    Multiplied = 5,
    /// It multiplies twice: the colour that is there, the colour of the program. 0.5 changes nothing.
    MultipliedTwice = 6,
    /// Its colour holds its alpha already: 1, 1 - alpha. ModelState::alpha alone does not fade what it adds: the caller
    /// multiplies ModelState::colour by it. The fog takes from it as from an added batch, times its alpha, which is a guess.
    AddedOver = 7,
};

/// The files of the two games number their shaders alike but do not mean the same by them.
enum class ModelNumbering : uint8_t {
    /// The files of the newer game.
    Newer,
    /// Those of 3.3.5, which name a blend, a combiner for each texture and its coordinates: the number is made from them.
    Stock,
};

constexpr uint32_t MODEL_MAX_PICTURES = 4;
/// For a texture that a file does not name or that cannot be read: the filling puts the flat picture that changes nothing. In
/// place of the first one the batch adds nothing, multiplies by nothing or is not seen; one that hides what is behind it is
/// grey.
constexpr uint32_t MODEL_NO_PICTURE = UINT32_MAX;
/// For a transform that moves no texture of a batch (ModelMovedPictures).
constexpr uint32_t MODEL_NOT_MOVED = MODEL_MAX_PICTURES;

/// Where a surface that turns its edge to the eye starts and ends to fade. With c the cosine between the normal and the way to
/// the eye, without its sign, clamp((c - none) / (whole - none), 0, 1) ^ power multiplies the alpha, twice for pixel numbers
/// 33 and 36. With whole under none the edge stays and the middle fades.
///
/// Read by the shaders 0x8013, 0x8015, 0x8019 and 0x8021 to 0x8023 alone. Newer files hold these three numbers, in this
/// order, in a record that names its material. These here fade with c itself.
struct ModelEdgeFade {
    float whole = 1.0f;
    float none = 0.0f;
    float power = 1.0f;
};

/// The fade of a material that no record names. Deduced, not read: no file says it, but nearly all records hold this pair,
/// so it is taken for the one of a material nobody tuned.
constexpr float MODEL_UNTUNED_DEPTH_RATE = 0.6666667f;
constexpr float MODEL_UNTUNED_DEPTH_POWER = 1.5f;

/// How a blended surface goes away near what is behind it: clamp((depth behind - depth of the surface) * rate, 0, 1) ^ power
/// multiplies the alpha, both depths along the view. The rate is one over the yards after which the surface is whole.
struct ModelDepthFade {
    float rate = MODEL_UNTUNED_DEPTH_RATE;
    float power = MODEL_UNTUNED_DEPTH_POWER;
};

/**
 * What the file of a model says of a batch.
 */
struct ModelMaterial {
    /// The number of the shader in the batch, and how many textures it names: both choose the programs. Shader 0x801C comes
    /// with six, of which its programs read three: the first ones are taken. The programs of 0x8022 and 0x8023 are a guess,
    /// made from what their batches hold.
    uint16_t shader = 0;
    ModelNumbering numbering = ModelNumbering::Newer;
    uint8_t textureCount = 1;
    ModelBlend blend = ModelBlend::Opaque;
    /// The flags of the material: 0x1 no light. In 3.3.5 every blend from Multiplied on is drawn without light, whatever the
    /// file says; the filling does what is given here. Its blends end at MultipliedTwice, so no light on AddedOver is a guess.
    bool unlit = false;
    /// 0x2: none of the fogs of the frame or of the group. It is so in 3.3.5; for the newer files it is a
    /// guess. The grid of lit fog stays: a pass puts it over all that writes a depth whatever its flags, so the batches that
    /// read it themselves do as well.
    bool unfogged = false;
    /// 0x1000: the edge fades where it comes near what is behind it. Blended batches alone. The records of
    /// the files that say how it fades name materials with this flag and no other.
    bool softEdge = false;
    /// How, read with softEdge alone.
    ModelDepthFade depthFade;
    /// False with 0x8 or 0x10, a batch that does not write its depth. The passes over the screen do not know where it is, so
    /// it reads the grid of lit fog itself, and finds its lights and its shadow as blended ones do. Drawn after the pass that
    /// puts the grid over the picture: before it, it would have the grid twice, the second time from what is behind it.
    bool writesDepth = true;
    /// Slots in the shared image array, in the order of the batch. ModelPictureCount says how many are read; those from
    /// textureCount on count as missing, whatever is here.
    std::array<uint32_t, MODEL_MAX_PICTURES> pictures = { MODEL_NO_PICTURE, MODEL_NO_PICTURE, MODEL_NO_PICTURE, MODEL_NO_PICTURE };
    /// Of each texture: whether it is clamped along its first and its second axis. The files say the contrary: 0x1 and 0x2 of a
    /// texture repeat.
    std::array<bool, MODEL_MAX_PICTURES> clampU = {};
    std::array<bool, MODEL_MAX_PICTURES> clampV = {};
    /// What the record of the file says. Without one the filling takes DefaultEdgeFade.
    std::optional<ModelEdgeFade> edgeFade;
    /// The colours of a tabard, pixel numbers 30 to 32: the ground, what multiplies the border, the second texture, and what
    /// multiplies the emblem, the third. White shows the textures as they are.
    std::array<Vector3, 3> tabard = { Vector3{ 1.0f, 1.0f, 1.0f }, Vector3{ 1.0f, 1.0f, 1.0f }, Vector3{ 1.0f, 1.0f, 1.0f } };
    /// Pixel number 35 multiplies its three textures by this, colour and alpha. What gives it is not known: white and whole.
    Vector3 constantColour = { 1.0f, 1.0f, 1.0f };
    float constantAlpha = 1.0f;
};

/// How a set of coordinates moves: two rows, x and y multiply the coordinates and move is added.
struct ModelTextureTransform {
    Vector2 rowU = { 1.0f, 0.0f };
    Vector2 rowV = { 0.0f, 1.0f };
    Vector2 move;
};

/**
 * What a frame gives a batch: the values of its animations. All copies of a draw share it.
 */
struct ModelState {
    /// Multiplies the textures, 0 to 1. For what adds light of its own see ModelPlacement::highlight.
    Vector3 colour = { 1.0f, 1.0f, 1.0f };
    /// The opacity of the whole batch: that of the model, of the colour and of the weight of the first texture, multiplied. It
    /// shows through the blending, so nowhere on an opaque or a cut out batch, on AddedWhole and on the two that multiply.
    float alpha = 1.0f;
    /// The weights of the textures: that the programs mean these by the numbers they read here is a guess. The first is in
    /// the opacity above already, and pixel number 24 alone takes it a second time. Numbers 20 and 23 take the second; 15,
    /// 25, 26 and 28 those of the second or the third. In 26 and 28 they lead from the first picture to the second and from
    /// there to the third.
    std::array<float, 3> weights = { 1.0f, 1.0f, 1.0f };
    /// The first moves the first set of coordinates, the second the second. The programs have no more, so which texture of the
    /// batch gives its own to which depends on the shader: ModelMovedPictures.
    std::array<ModelTextureTransform, 2> transforms;
    /// How much of the pixels is drawn, in a fine noise: a way to fade a batch that is not blended.
    /// 1: all of them. A pass that writes the depth of the batch before its colours does not leave the same holes.
    float drawnShare = 1.0f;
    /// The batch stands in a room: with SceneWays::shadowMaps its sun has no shadow. The programs that read the mask take
    /// what it holds, but the files' own programs that write depth and normals read this from the same block, and leave 1
    /// less it in the alpha of the normals.
    bool inRoom = false;
    /// As in BuildingLight: which fogs, the strongest first, their number, 0 for the first ones of the frame, and how much of
    /// them.
    std::array<uint32_t, MIXED_FOGS> fogs = {};
    uint32_t fogCount = 0;
    float fogShare = 1.0f;
};

/// Three rows of four: what gives number i of a place is row i multiplied with (place, 1).
struct ModelBone {
    std::array<float, 12> rows = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
};

/**
 * Where a copy of a model stands and what lights it.
 *
 * It turns, moves, and may scale by the same number on the three axes: the programs bring the normals back to unit length
 * themselves. The bones may do the same. Neither may scale by 0, which leaves no normal to bring back and gives colours that
 * are no numbers: a very small scale hides a model as well.
 */
struct ModelPlacement {
    /// From the space of the model to ground space (Frame), so with the place minus Frame::origin.
    Matrix toGround;
    /// The same of the frame before, from this frame's origin too. For the passes that write motion: no block written here
    /// has it.
    Matrix previousToGround;
    /// The bones of this copy lead to view space already, so toGround is not read. Off: they lead to the space of the model.
    /// Bones in any other space work as well, with what leads from there to ground space in toGround.
    bool bonesToView = false;
    /// What lights this copy in place of Frame::light: the colours of a room, or of what the game lights otherwise. All
    /// of it counts but linear, which is that of the frame. Null: the light of the frame.
    /// Its highlightColour is the one of the shine of pixel number 34, whatever its strength: black, none.
    const Light* light = nullptr;
    /// A light the copy gives itself, as when the player points at it: added to the ambient colours, so the textures show in it.
    /// An unlit material takes none.
    Vector3 highlight;
};

/// How the vertices reach their place.
enum class ModelVertices : uint8_t {
    /// By the placement alone. One copy a draw: the programs without bones give all copies the place of the first.
    ///
    /// Right for a frame where every bone that the vertices of the batch name moves nothing, in the space of the model: so always
    /// for a model without bones, and for one whose bones have no animation and no flag that turns them to the eye. A bone
    /// that faces the camera moves with it, even in a model at rest: never Still. Nor is a batch whose section names no
    /// bones and follows one, unless that one moves nothing or is part of ModelPlacement::toGround. The bones of a block
    /// are not read here, so batches of the same model may share it whatever each of them takes. With bonesToView the
    /// placement holds nothing, and the model would stand at the eye.
    Still,
    /// Each by its first bone, whole. Also for several copies of a model without bones: all vertices name bone 0 then.
    /// For a section that names no bones and follows one, every vertex has to name that one: the weights are not read, the
    /// bone is.
    OneBone,
    /// Each by its four bones and their weights. The weights are not brought to a sum of 1. All four bones are read, even those
    /// of weight 0.
    FourBones,
    /// They are in view space already, with their normals, which are of length 1: this program alone does not bring them back to
    /// it. One copy a draw, and its placement is not read.
    InView,
};

/// An edge of light on a model, by its brightness and by how much it turns away from the eye. No file asks for one: it is for
/// what the game puts on a model. The colours replace those of the batch.
struct ModelGlow {
    /// The colours where the picture is dark, of the brightness middleAt, and bright.
    Vector3 dark;
    Vector3 middle;
    Vector3 bright;
    float middleAt = 0.5f;
    /// Of the edge, and the power of its fall toward the middle.
    Vector3 edge;
    float edgePower = 1.0f;
    /// How much of all this is mixed in: 0 none.
    float share = 0.0f;
    /// The alpha is multiplied by the brightness.
    bool alphaByBrightness = false;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// What decides the programs of a batch.
struct ModelKind {
    /// As in the material.
    uint16_t shader = 0;
    ModelNumbering numbering = ModelNumbering::Newer;
    uint8_t textureCount = 1;
    ModelBlend blend = ModelBlend::Opaque;
    bool unfogged = false;
    bool softEdge = false;
    /// Without: the programs of blended batches for the lights and the shadow.
    bool writesDepth = true;
    ModelVertices vertices = ModelVertices::OneBone;
    /// With a ModelGlow: another program, which reads its block. Pixel numbers 33 and 36 have none, and are drawn without the
    /// glow.
    bool glow = false;
    ModelQuality quality;
    SceneWays ways;
    /// The pass that writes depth and normals before the colours (Passes.h), and the one that writes how far each pixel moved.
    /// The programs read the blocks of the colours of the same batch, with the same ModelVertices: its two records serve as
    /// they are. A CutOut batch takes the pixel container of its colours, chosen with the same quality, and the vertices of
    /// its colours: the blocks name the shader by its place in that container, and another one cuts elsewhere or not at all.
    /// The others take one pair of their own, which reads no texture and its own vertices, whatever the shader: the place,
    /// the weights and the bones if it has them, the normal and the first coordinates. ListModelVertexInputs gives them for
    /// the kind with prepass set, and they are often not those of the colours.
    ///
    /// A batch with ModelState::drawnShare under 1 stays out of the prepass: the programs of the opaque ones do not leave its
    /// holes. It writes its depth with its colours.
    bool prepass = false;
    bool motion = false;

    bool operator==(const ModelKind&) const = default;
};

/// The kind of a batch of a material.
ModelKind MakeModelKind(const ModelMaterial& material, ModelVertices vertices, const ModelQuality& quality, const SceneWays& ways);

enum class ModelChoice : uint8_t {
    Chosen,
    /// A number past the last shader of the files.
    Shader,
    /// No texture.
    Textures,
    /// A blend past the last one of the files.
    Blend,
    /// Stock files: the number 0x8000, which marks a batch that another one draws with its own. Nothing is drawn for it.
    Merged,
    /// Stock files: a way to combine that no newer shader has. One texture that is a decal, added, doubled or faded; two
    /// where the second is added whole on a batch that is not opaque, or that go by Add_Mod or Mod2x_Mod2x.
    StockCombiner,
    /// Blended batches, and those that write no depth, are not in the prepass.
    UnwrittenPrepass,
    /// Not written yet.
    Motion,
};

/**
 * The programs of a kind of batch. Nothing is opened, printed or kept: the same kind gives the same programs.
 *
 * @return other than Chosen for a kind that cannot be drawn with these programs; @p programs is then empty, and the
 *         batch keeps the drawing it has
 */
ModelChoice ChooseModelPrograms(const ModelKind& kind, ProgramPair& programs);

/// The number of the combiner of a kind, 0 to 36, as the comments here call it: "pixel number". 37 for one that is refused.
/// It is that of the file, before the quality is counted in.
uint32_t ModelPixelNumber(const ModelKind& kind);

/// How many textures the programs of a kind read; 0 for one ChooseModelPrograms refuses. More than
/// ModelMaterial::textureCount when the batch names too few for its shader: the ones after belong to other batches, so
/// MODEL_NO_PICTURE stands for them.
uint32_t ModelPictureCount(const ModelKind& kind);

/// Whether the programs of a kind take the light from the light block and not from each copy. Pixel numbers 33 and 36 do: all
/// the copies of their draw have the light of the first, and they need a block of FillModelLight when that is not the light
/// of the frame.
bool ModelLightIsOfDraw(const ModelKind& kind);

/**
 * Which textures of the batch, by their place in it, are laid by each of ModelState::transforms: the first one of each. No other
 * texture moves by a transform of its own: those laid by the same set move with it, those that mirror the surroundings do not move.
 *
 * It is not always the first texture and the second. A lone texture on the second set moves by the second transform, one after a
 * mirror by the first, and in shaders 0x8014 and 0x8018 the third, in 0x8016 the fourth, by the second.
 *
 * @return MODEL_NOT_MOVED where a transform moves no texture that the batch names, and for a refused kind
 */
std::array<uint32_t, 2> ModelMovedPictures(const ModelKind& kind);

// ---------------------------------------------------------------------------------------------------------------
// The vertices
// ---------------------------------------------------------------------------------------------------------------

/// What a vertex holds.
enum class ModelVertexData : uint8_t {
    /// Three numbers, in the space of the model; in view space with ModelVertices::InView.
    Place,
    /// Four numbers from 0 to 1.
    Weights,
    /// Four whole numbers without a sign: bytes will do. The bones as FillModelPlaces is given them. The caller checks that
    /// each is under the bones of a copy, all four with FourBones: the program reads through an address and knows no end.
    Bones,
    /// Three numbers, not 0, in the space of the place; of length 1 with ModelVertices::InView.
    Normal,
    /// Four numbers. Only the vertex program of shader 0x801F reads it, in place of the normal: the files have none, so 1 in all
    /// four.
    Colour,
    /// Two numbers each. The files have two sets: 0 stands for the third, which shaders 0x801E and 0x801F read, and for the
    /// second in a file that lacks it.
    Coordinates1,
    Coordinates2,
    Coordinates3,
};

constexpr uint32_t MODEL_MAX_VERTEX_INPUTS = 7;

/**
 * What the vertex program of a kind reads at each location, from location 0 on. The locations move with the bones and with the
 * shader, so a caller makes its vertex layout from this. The program names all of them, even where it does nothing with one.
 *
 * With ModelKind::prepass, those of the program of the prepass.
 *
 * @return how many; 0 for a kind that ChooseModelPrograms refuses
 */
uint32_t ListModelVertexInputs(const ModelKind& kind, std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS>& inputs);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// The rules are those of Scene.h. By how often the blocks change:
//
//     a frame      scene, light, and the six of Scene.h: extra light, projection, screen, cells, shadows, lamps
//     a draw       surface, places
//     a material   material, edge fade
//     a glow       glow
//
// The batches of a model that have the same colour and the same transforms share the block of the places, bones included. Those
// that agree on what FillModelSurface reads share that of the surface.

/// The programs read 4096 rows of 16 bytes at most from a block, which bounds the copies of a draw by their lights and by
/// their matrices: a copy has its placement and its bones, one bone when it has none.
constexpr uint32_t MODEL_MAX_COPIES = 508;
constexpr uint32_t MODEL_MAX_MATRICES = 1360;

constexpr size_t MODEL_SCENE_BYTES = SCENE_BYTES;
constexpr size_t MODEL_LIGHT_BYTES = LIGHT_BYTES;
constexpr size_t MODEL_SURFACE_START_BYTES = 448;
constexpr size_t MODEL_COPY_LIGHT_BYTES = 128;
constexpr size_t MODEL_PLACES_START_BYTES = 240;
constexpr size_t MODEL_MATRIX_BYTES = 48;
constexpr size_t MODEL_MATERIAL_BYTES = 16;
constexpr size_t MODEL_EDGE_FADE_BYTES = 16;
constexpr size_t MODEL_GLOW_BYTES = 112;

/// The size of the surface block of @p copies copies.
constexpr size_t ModelSurfaceBytes(size_t copies) {
    return MODEL_SURFACE_START_BYTES + copies * MODEL_COPY_LIGHT_BYTES;
}

/// The matrices of a copy with @p bones bones.
constexpr size_t ModelCopyMatrices(size_t bones) {
    return 1 + (bones ? bones : 1);
}

/// The size of the block of the places of @p copies copies with @p bones bones each.
constexpr size_t ModelPlacesBytes(size_t copies, size_t bones) {
    return MODEL_PLACES_START_BYTES + copies * ModelCopyMatrices(bones) * MODEL_MATRIX_BYTES;
}

/// Where the bones of copy @p i start in that block, @p bones times a ModelBone.
constexpr size_t ModelBonesAt(size_t i, size_t bones) {
    return ModelPlacesBytes(i, bones) + MODEL_MATRIX_BYTES;
}

/// Pixel stage, a block for the frame: the fogs, in view space, and the switches of the picture. It is that of the buildings
/// with a white and a grey fog more, for what multiplies the picture; it serves the buildings as well.
bool FillModelScene(const SceneFrame& frame, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the light of a copy. For a copy without a light and a highlight of its own it has the
/// bytes of the ground's, and that one serves all batches but those of ModelLightIsOfDraw whose copy has its own.
bool FillModelLight(const SceneFrame& frame, const ModelPlacement& copy, std::span<std::byte> to);

/**
 * Pixel stage, a block for each draw: how the alpha is used, the fogs, the weights of the textures, and the light of each copy.
 *
 * What multiplies the picture leads to white, or to the grey that changes nothing, so that it fades away in the fog:
 * by the fogs of the list where the frame or the state has some, and the grid of lit fog is not read then; by the grid else.
 *
 * @param copies  1 to MODEL_MAX_COPIES; ModelSurfaceBytes(count) are written
 * @return false also when there are none or too many
 */
bool FillModelSurface(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const ModelQuality& quality, std::span<const ModelPlacement> copies, std::span<std::byte> to);

/**
 * Vertex stage, a block for each draw: the colour, the transforms of the coordinates, and for each copy its placement to
 * view space and its bones. The program takes copy number instance - first instance.
 *
 * @param bonesOfCopy  how many bones a copy has. 0: one that moves nothing is written, and the vertices of ModelVertices::OneBone
 *                     name bone 0
 * @param bones        those of the first copy, then of the next: bonesOfCopy times the copies
 * @param to           ModelPlacesBytes(copies, bonesOfCopy) are written
 * @return false also when there is no copy, when the bones are not as many as said, or with more than MODEL_MAX_MATRICES
 *         matrices in all
 */
bool FillModelPlaces(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, uint32_t bonesOfCopy, std::span<const ModelBone> bones, std::span<std::byte> to);

/**
 * The same without the bones, for a caller that writes them itself, from several threads if it likes: those of copy i go to
 * ModelBonesAt(i, bonesOfCopy), one ModelBone after the other. This writes what is around them, never a byte of theirs, so it may
 * run before, after or during. What the two write is what the form with the bones writes. Each byte is written once and none is
 * read back, as mapped memory wants it.
 *
 * @param bonesOfCopy  0: nobody has a bone to write, so the one that moves nothing is written here
 * @param to           the whole block, ModelPlacesBytes(copies, bonesOfCopy), bones included
 */
bool FillModelPlacesWithoutBones(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, uint32_t bonesOfCopy, std::span<std::byte> to);

// The bones apart. A vertex program translated with TranslateOptions::bonesApart does not read the bones in the block of the places:
// it reads those of the whole frame, which the caller wrote once for each model, and for each copy of the draw the number of
// its first bone among them. The block of the places then has no bone at all, and one matrix a copy.
//
//     the bones of the frame   a ModelBone each, 48 bytes, at an address that is a multiple of 16: for all the draws of the frame
//     the first bones          a 32-bit number a copy, in the order of the copies, at a multiple of 4: for a draw
//
// Bone b of copy c is ModelBone number first[c] + b of the frame. The space of the bones is still told by
// ModelPlacement::bonesToView. A program without bones, ModelVertices::Still and InView, reads neither and takes either block of
// the places. One with bones always needs a first bone: a model that has none names one that moves nothing.
//
// What the caller answers for, since nothing checks it on the card:
//
//   - a program whose Translation::readsBonesApart is true gets both addresses, neither 0, and one whose
//     readsPreviousBonesApart is true the two of the frame before as well. The filling cannot know which program a record is
//     for: it only refuses one address of a pair without the other, and those of the frame before without this frame's;
//   - first[c] + b is inside the bones of the frame for every copy and each of the four bones of every vertex: a program reads
//     all the bones it has, also those whose weight is 0;
//   - every program that reads the block of the places of a draw is translated the same way, the one of the prepass
//     included: a block without bones given to a program that looks for them there draws anything;
//   - for a program that writes motion the block of the places of the frame before has one matrix a copy as well, and no
//     bone. No function here fills that block, with or without the option;
//   - the programs that draw one copy alone and count none, which ChooseModelPrograms never gives, are translated too, but
//     no filling here fits their block.

constexpr size_t MODEL_FIRST_BONE_BYTES = 4;

/// The size of the block of the places of @p copies copies whose bones are apart.
constexpr size_t ModelPlacesApartBytes(size_t copies) {
    return MODEL_PLACES_START_BYTES + copies * MODEL_MATRIX_BYTES;
}

/// The size of the first bones of @p copies copies.
constexpr size_t ModelFirstBonesBytes(size_t copies) {
    return copies * MODEL_FIRST_BONE_BYTES;
}

/**
 * Vertex stage, a block for each draw, for programs that read the bones apart: what FillModelPlaces writes but the bones.
 *
 * @param copies  1 to MODEL_MAX_COPIES
 * @param to      ModelPlacesApartBytes(copies) are written
 */
bool FillModelPlacesApart(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, std::span<std::byte> to);

/**
 * The first bones of the copies of a draw.
 *
 * @param firstBones  for each copy the number of its first bone among those of the frame, 1 to MODEL_MAX_COPIES of them
 * @param to          ModelFirstBonesBytes(copies) are written
 */
bool FillModelFirstBones(std::span<const uint32_t> firstBones, std::span<std::byte> to);

/// Pixel stage, a block for each material: the number of its combiner. Nothing to draw with for a refused one, but it is written.
bool FillModelMaterial(const ModelMaterial& material, const ModelQuality& quality, std::span<std::byte> to);

/// The fade of a batch without a record, which most files made before there were any have. Shader 0x8021, the domes of
/// mist: 0.72, 0.385 and 1.22, the numbers of the records nobody tuned. Tuned ones are steps of an eighteenth, these are
/// not, and many files hold them alike. A surface seen at more than about 67 degrees from its normal does not show at all,
/// so the outline of a dome is a slope and not a line. That the newer clients give these numbers is deduced from the files,
/// not known. For the other shaders nothing is known: the fade with the cosine stays.
ModelEdgeFade DefaultEdgeFade(uint16_t shader);

/// Vertex stage, a block for each material.
bool FillModelEdgeFade(const ModelMaterial& material, std::span<std::byte> to);

/// Pixel stage. Read with ModelKind::glow only.
bool FillModelGlow(const ModelGlow& glow, std::span<std::byte> to);

/// Where the caller has put the blocks of the pixel stage: addresses the graphics card reads, multiples of 16.
struct ModelPixelBlocks {
    uint64_t surface = 0;
    uint64_t material = 0;
    /// The same as unread without ModelKind::glow.
    uint64_t glow = 0;
    uint64_t cells = 0;
    uint64_t scene = 0;
    uint64_t screen = 0;
    uint64_t extraLight = 0;
    uint64_t light = 0;
    /// The same as unread without SceneWays::shadowMaps.
    uint64_t shadows = 0;
    /// Given to the registers these programs do not read.
    uint64_t unread = 0;
};

/// The same for the vertex stage: multiples of 16 as well.
struct ModelVertexBlocks {
    uint64_t places = 0;
    uint64_t edgeFade = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
    /// For programs that read the bones apart: the bones of the frame, a multiple of 16, and the first bones of the draw, a
    /// multiple of 4. Both or none. 0: the record is what it was before these existed. Both are needed, and neither 0,
    /// whenever the program of the draw has Translation::readsBonesApart.
    uint64_t bones = 0;
    uint64_t firstBones = 0;
    /// The same of the frame before, for the programs that write motion: the bones that frame had, and the first bones its
    /// copies had among them, in the order of this frame's copies. Both or none, and never without those of this frame.
    /// Needed whenever the program has Translation::readsPreviousBonesApart.
    uint64_t previousBones = 0;
    uint64_t previousFirstBones = 0;
};

/**
 * The record of a batch's draw for the pixel stage, RECORD_BYTES long (Layout.h): the addresses of its blocks and the
 * slots of its pictures and samplers.
 */
bool FillModelPixelRecord(const SceneFrame& frame, const ModelMaterial& material, const ModelQuality& quality, const ModelPixelBlocks& blocks, std::span<std::byte> to);

/// The record of a batch's draw for the vertex stage, RECORD_BYTES long.
///
/// @return false also for bones or first bones at an address that is no such multiple, or given one without the other, or for
///         those of the frame before without those of this frame
bool FillModelVertexRecord(const SceneFrame& frame, const ModelVertexBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
