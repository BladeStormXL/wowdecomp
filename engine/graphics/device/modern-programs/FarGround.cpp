#include "engine/graphics/device/modern-programs/FarGround.h"

#include "engine/graphics/device/modern-programs/FrameBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// The file of the colours and that of the pass before them, the same name for both stages.
constexpr std::string_view FAR_CONTAINER = "terrainlow";
constexpr std::string_view FAR_PREPASS_CONTAINER = "prepassterrainlow";

/// An entry of the pixel file of the colours is a sum of these steps.
constexpr uint32_t PIXEL_STEP_SHADOW_MASK = 2;
constexpr uint32_t PIXEL_STEP_LAMPS = 4;
/// Both pictures at the same place, and no vertex colours: in the vertex file it is another step.
constexpr uint32_t PIXEL_STEP_PICTURES_ALONE = 8;
constexpr uint32_t VERTEX_STEP_PICTURES_ALONE = 4;

/// The pass before the colours: depth and normals, no motion and no clip plane.
constexpr uint32_t PREPASS_ENTRY_PLAIN = 0;

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

/// Vertex stage, registers 2 and 1: the corner has a register of its own.
struct PlaceBlock {
    /// The four rows of the matrix from a vertex to view space. The prepass reads the last one: 0, 0, 0, 1.
    Row toView[4];
    /// x and y: from the place in the tile to that in a picture; z and w: added to it. The first is read by the prepass, the
    /// second by the colours.
    Row prepassPicture;
    Row colourPicture;
    /// x and y: taken from a vertex before the two rows above. The vertices start at the corner already.
    Row corner;
};

static_assert(sizeof(PlaceBlock) == FAR_GROUND_PLACE_BYTES);
static_assert(offsetof(PlaceBlock, prepassPicture) == 4 * ROW_BYTES);
static_assert(offsetof(PlaceBlock, colourPicture) == 5 * ROW_BYTES);

/// Pixel stage of the colours, register 1.
struct ScreenScaleBlock {
    /// x and y: 1 / the size of the screen, for the two lights, then for the shadow mask.
    Row light;
    Row mask;
};

static_assert(sizeof(ScreenScaleBlock) == FAR_GROUND_SCREEN_BYTES);

/// Pixel stage of the prepass, register 1.
struct TurnBlock {
    Row toView[3];
};

static_assert(sizeof(TurnBlock) == FAR_GROUND_TURN_BYTES);

/// The registers of the blocks.
constexpr uint32_t VERTEX_CORNER_REGISTER = 1;
constexpr uint32_t VERTEX_PLACE_REGISTER = 2;
constexpr uint32_t PIXEL_SCREEN_OR_TURN_REGISTER = 1;
constexpr uint32_t PIXEL_FOG_CHOICE_REGISTER = 3;

/// The registers of the pictures.
constexpr uint32_t COLOURS_IMAGE = 0;
constexpr uint32_t NORMALS_IMAGE = 1;
constexpr uint32_t LIGHT1_IMAGE = 13;

/// A place of the tile's space in view space, by the matrix alone: the corner goes into its last row. Summed in double: far from
/// the origin the products nearly cancel.
Matrix TileToView(const Frame& frame, const FarGroundTile& tile) {
    const Matrix toGround = FarGroundToGround(frame, tile);
    Matrix matrix = frame.groundToView;

    for (uint32_t i = 0; i < MATRIX_SIDE - 1; i++) {
        double move = At(frame.groundToView, MATRIX_MOVE_ROW, i);

        for (uint32_t axis = 0; axis < MATRIX_SIDE - 1; axis++) {
            move += static_cast<double>(At(toGround, MATRIX_MOVE_ROW, axis)) * static_cast<double>(At(frame.groundToView, axis, i));
        }

        matrix.m[MATRIX_MOVE_ROW * MATRIX_SIDE + i] = static_cast<float>(move);
    }

    return matrix;
}

} // namespace

ProgramPair ChooseFarGroundPrograms(const FarGroundKind& kind) {
    ProgramPair programs;

    if (kind.prepass) {
        programs.vertex = { FAR_PREPASS_CONTAINER, PREPASS_ENTRY_PLAIN, Stage::Vertex };
        programs.pixel = { FAR_PREPASS_CONTAINER, PREPASS_ENTRY_PLAIN, Stage::Pixel };
        return programs;
    }

    programs.vertex = { FAR_CONTAINER, VERTEX_STEP_PICTURES_ALONE, Stage::Vertex };
    programs.pixel = { FAR_CONTAINER, PIXEL_STEP_PICTURES_ALONE + PIXEL_STEP_LAMPS + (kind.shadowMask ? PIXEL_STEP_SHADOW_MASK : 0), Stage::Pixel };
    return programs;
}

Matrix FarGroundToGround(const Frame& frame, const FarGroundTile& tile) {
    Matrix matrix;
    matrix.m[MATRIX_MOVE_ROW * MATRIX_SIDE + 0] = tile.corner.x - frame.origin.x;
    matrix.m[MATRIX_MOVE_ROW * MATRIX_SIDE + 1] = tile.corner.y - frame.origin.y;
    matrix.m[MATRIX_MOVE_ROW * MATRIX_SIDE + 2] = tile.corner.z - frame.origin.z;
    return matrix;
}

bool FillFarGroundPlace(const Frame& frame, const FarGroundTile& tile, std::span<std::byte> to) {
    const Matrix toView = TileToView(frame, tile);
    PlaceBlock block;

    for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
        block.toView[i] = BlockRow(toView, i);
    }

    // The programs feed a picture's u with y and its v with x, and both fall as the place moves away from the corner.
    block.prepassPicture = { -1.0f / FAR_GROUND_TILE_SIDE, -1.0f / FAR_GROUND_TILE_SIDE, 0.0f, 0.0f };
    block.colourPicture = block.prepassPicture;
    return Give(block, to);
}

bool FillFarGroundScreen(const Frame& frame, std::span<std::byte> to) {
    return Give(ScreenScaleBlock{ ScreenScale(frame), ScreenScale(frame) }, to);
}

bool FillFarGroundTurn(const Frame& frame, std::span<std::byte> to) {
    TurnBlock block;

    for (uint32_t i = 0; i < std::size(block.toView); i++) {
        block.toView[i] = BlockRow(frame.groundToView, i);
        block.toView[i].w = 0.0f;
    }

    return Give(block, to);
}

bool FillFarGroundLight(const Frame& frame, std::span<std::byte> to) {
    // The normals are not turned to view space, so neither is the light.
    return Give(MakeLightBlock(Matrix(), frame.light), to);
}

bool FillFarGroundPixelRecord(const Frame& frame, const FarGroundTile& tile, const FarGroundKind& kind, const FarGroundPixelBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.light0, frame.clampSampler);

    record.images[NORMALS_IMAGE] = tile.normals;

    if (kind.prepass) {
        record.blocks[PIXEL_SCREEN_OR_TURN_REGISTER] = blocks.turn;
        return Give(record, to);
    }

    record.blocks[PIXEL_SCREEN_OR_TURN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_FOG_CHOICE_REGISTER] = blocks.fogChoice;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;

    record.images[COLOURS_IMAGE] = tile.colours;
    record.images[LIGHT0_IMAGE] = frame.light0;
    record.images[SHADOW_MASK_IMAGE] = frame.shadowMask;
    record.images[LIGHT1_IMAGE] = frame.light1;
    return Give(record, to);
}

bool FillFarGroundVertexRecord(const Frame& frame, const FarGroundVertexBlocks& blocks, std::span<std::byte> to) {
    // The vertex programs read no picture; the slots are valid ones all the same.
    Record record = MakeUnreadRecord(blocks.unread, frame.light0, frame.clampSampler);

    record.blocks[VERTEX_PLACE_REGISTER] = blocks.place;
    record.blocks[VERTEX_CORNER_REGISTER] = blocks.place + offsetof(PlaceBlock, corner);
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

} // namespace ModernPrograms
