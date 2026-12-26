#pragma once

// What the programs of all that stands on the ground, the buildings and the models, read alike: where they find their local
// lights and the shadow of the sun, and the blocks that serve both as they are. Nothing here knows a graphics device.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernPrograms {

/// Where the opaque and the cut out batches find their local lights. Those of models that write no depth do as the blended
/// ones do.
enum class LightSource : uint8_t {
    /// In two pictures of the size of the screen, Frame::light0 and light1, which a pass before made for all things at once.
    Screen,
    /// They add them up from the lists LightCells describes, as blended batches always do. For a caller without that pass.
    /// These programs read no mask: no occlusion, and the shadow of the sun from its maps, or none.
    Cells,
};

/// What the caller has to give, which is no quality: the defaults are the full picture.
struct SceneWays {
    LightSource lights = LightSource::Screen;
    /// The batches that read no mask, the blended ones and all with LightSource::Cells, read the shadow of the sun from its
    /// maps (SunShadows): one read of five points, where a mask may be softer. Where the vertices give any share of
    /// the light of a room there is none, so in the doorways too. Off, for a caller that has no such maps, they have no
    /// shadow of the sun.
    bool shadowMaps = false;

    bool operator==(const SceneWays&) const = default;
};

/// What is the same for all that stands on the ground in a picture: one serves the buildings and the models.
struct SceneFrame {
    /// The one of the ground serves as it is. What stands on it reads the mask, light0, light1 and the fog grid from it, and
    /// its two samplers: the one that repeats for their materials, the one that clamps for the pictures of the passes.
    Frame frame;
    /// Slots in the shared image array: flat pictures. The first is 0 in all four numbers; the second is, in red, green and
    /// blue, the value whose double is 1, and 0 in alpha: 0.5, or 0.73 (0.5 to the power 1 / 2.2) with Light::linear, for the
    /// programs bring the pictures to linear light before they double them.
    uint32_t black = 0;
    uint32_t grey = 0;
    /// Two more, for the textures that a model lacks: 1 in all four numbers, and grey again with an alpha whose double is 1,
    /// which is 0.5, or 0.218 (0.5 to the power 2.2) with Light::linear.
    uint32_t white = 0;
    uint32_t greyTwice = 0;
    /// A flat picture of three dimensions, black. Read with the lightCells of a quality by the batches that add their
    /// lights up from the lists.
    uint32_t blackVolume = 0;
    /// Slots in the shared sampler array, for the materials that do not repeat: clamped along the first axis only, along
    /// the second only, and along both. They filter as Frame::layerSampler does, anisotropy included: the sampler of the
    /// passes, Frame::clampSampler, blurs a clamped floor that goes away from the eye.
    uint32_t clampUSampler = 0;
    uint32_t clampVSampler = 0;
    uint32_t clampBothSampler = 0;
    /// With SceneWays::shadowMaps: the slot of the maps, a picture of layers that holds depths, and of a sampler that clamps and
    /// compares: 1 where the depth given is less than or equal to the one held. Not read otherwise.
    uint32_t shadowMaps = 0;
    uint32_t shadowSampler = 0;
    /// The distance of the last slice of the fog grid. Above 0.
    float fogGridFar = 1000.0f;
    /// How strong the baked light is, that of the vertex colours and that of the picture of shader 21.
    /// Buildings alone have one.
    float bakedLight = 1.0f;
    /// The fogs that some groups alone take: no batch mixes one that its light or its state does not name. They come after those
    /// of Frame::fogs in the block, MAX_FOGS in all, and the rest is left out. Their weights are kept as they are.
    std::span<const Fog> groupFogs;
    /// Read by the soft edges of models alone. Slots of a picture of the size of the screen, red the depth of the opaque things
    /// along the view, in the units of view space, and of a sampler that clamps and takes the nearest texel.
    uint32_t viewDepth = 0;
    uint32_t nearestSampler = 0;
};

/// The lists of the local lights by cell. The view is cut in tiles, and in depth in slices that grow with the distance:
/// slice s starts at nearest * (farthest / nearest) ^ (s / slices).
///
/// The programs read two buffers of set 1 (Layout.h). At binding 22 a storage buffer, the lamps, LAMP_BYTES each. At
/// binding 23 a texel buffer of whole numbers of 32 bits without a sign (R32_UINT), the cells, LIGHT_CELL_WORDS numbers
/// each: how many lamps reach the cell, then their places in the first buffer. The programs take LAMPS_IN_A_CELL of
/// them at most, and do not check that a place is in the buffer: the caller does.
/// The cell of a tile is column + across * (row + down * slice), the rows counted from the bottom of the screen.
/// What is nearer than nearest is in the first slice; past farthest there is none, so no lamp lights anything there.
struct LightCells {
    float nearest = 1.0f;
    float farthest = 800.0f;
    uint32_t across = 16;
    uint32_t down = 9;
    uint32_t slices = 24;
};

constexpr uint32_t LIGHT_CELL_WORDS = 33;
constexpr uint32_t LAMPS_IN_A_CELL = LIGHT_CELL_WORDS - 1;

/// A local light: on all sides, or in a cone.
struct Lamp {
    /// In ground space, so minus Frame::origin.
    Vector3 place;
    /// In linear light, times its strength.
    Vector3 colour;
    /// The whole colour up to the first distance, nothing from the second on.
    float start = 0.0f;
    float end = 1.0f;
    /// The rest is for a cone. The two distances above are counted along its axis then.
    bool cone = false;
    /// The way it shines, in ground space, of length 1.
    Vector3 direction = { 0.0f, 0.0f, -1.0f };
    /// From the axis, in radians, a quarter of a turn at most, as the programs light nothing behind the lamp: the whole
    /// colour up to the first angle, nothing from the second on.
    float innerAngle = 0.0f;
    float outerAngle = 0.0f;
    /// The power of the fall between the two angles: 1 falls evenly with the cosine.
    float edgePower = 1.0f;
    /// Who carries it is not lit by it: the ball around all of them, in ground space. With a reach of 0 it lights all there is. The
    /// programs know no such lamp: the caller has what is not lit read lists and a picture without it.
    Vector3 bearerPlace;
    float bearerReach = 0.0f;
};

/// How many maps of the sun there may be.
constexpr uint32_t MAX_SHADOW_MAPS = 4;

/// The maps of the sun, each a layer of SceneFrame::shadowMaps, the nearest first.
struct SunShadows {
    struct Map {
        /// From ground space to the map: -1 to 1 across and down it, and in z the depth it holds, 0 to 1.
        Matrix toMap;
        /// The distance along the view up to which it is read; the last one is read beyond as well, where it fades out.
        float farthest = 0.0f;
        /// From view space to the map, for the view of this frame, and whether it is given. With it toMap is not read: the
        /// numbers go to the programs as they are, where toMap goes through the place of the eye in ground space first and
        /// loses what that place has of rounding. PlanSunMaps (SunMaps.h) gives it.
        Matrix viewToMap;
        bool fromView = false;
    };

    std::array<Map, MAX_SHADOW_MAPS> maps;
    /// 0: no shadow.
    uint32_t count = 0;
    /// How many texels a map is wide, and high. Above 0. The points read are one texel apart.
    float size = 1.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As for the ground (Ground.h): every function writes one block, builds it apart, copies it over once and never reads the
// memory it was given. It keeps nothing, so several threads may fill different memory at the same time. It returns
// false, with nothing written, when the memory is smaller than the block. Memory that a frame in flight may still read
// must not be written. Each of these is made once a frame, and one serves the buildings and the models.

constexpr size_t SCREEN_BYTES = 32;
constexpr size_t LIGHT_CELLS_BYTES = 48;
constexpr size_t LAMP_BYTES = 192;
constexpr size_t SUN_SHADOWS_BYTES = 2288;

/// The number in the fogs of a light or of a state of fog @p i of SceneFrame::groupFogs. It moves when the fogs of the frame
/// become more or fewer. For one that has none, a number the filling takes as the last fog.
uint32_t GroupFog(const SceneFrame& frame, uint32_t i);

/// Pixel stage: a second light from a direction. Nothing gives one, so it is dark.
bool FillExtraLight(const SceneFrame& frame, std::span<std::byte> to);

/// Vertex stage: from view space to the screen. The bytes of the ground's: one block serves it as well.
bool FillProjection(const SceneFrame& frame, std::span<std::byte> to);

/// Pixel stage: the size of the screen.
bool FillScreen(const SceneFrame& frame, std::span<std::byte> to);

/// Pixel stage: how the view is cut in cells. Read by the batches that find their lights by cells.
///
/// @param lights  false when there is no light: the programs then read neither list. The same without a nearest above 0 and
///                a farthest above it
bool FillLightCells(const LightCells& cells, bool lights, std::span<std::byte> to);

/// A light of the list of lamps, LAMP_BYTES each, one after the other in the buffer the programs bind (Layout.h).
bool FillLamp(const SceneFrame& frame, const Lamp& lamp, std::span<std::byte> to);

/// Pixel stage: the maps of the sun. Read with SceneWays::shadowMaps only.
bool FillSunShadows(const SceneFrame& frame, const SunShadows& shadows, std::span<std::byte> to);

} // namespace ModernPrograms
