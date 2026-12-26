#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/world/buildings/BuildingData.h"

/**
 * The ground as the client holds it: what the files of a map and of its tiles say, in the client's own shape.
 *
 * A reader fills these from one version of the file format (TerrainRead.h). Nothing here is the layout of a file:
 * lists have a length, a chunk has a hole for each of its cells, a placement names its file by its place in the
 * tile's own text, and what a file lacks has its neutral value. The drawing and the queries read these and never ask
 * which file the ground came from.
 *
 * A tile, the low detail of a map and the map itself each own one block of memory; their spans point into it. A
 * reader makes them on any thread, and from then on they do not change. The main thread holds them; a job may read a
 * tile too, and holds it meanwhile: the last to let go of a tile frees it, on its own thread.
 */

/** The sides of a chunk, in cells and in the vertices of its heights. */
constexpr uint32_t TERRAIN_CELLS_PER_SIDE = 8;
/// Nine rows of nine corners, with a row of eight centres between two of them.
constexpr uint32_t TERRAIN_HEIGHTS_PER_CHUNK = 9 * 9 + 8 * 8;
constexpr uint32_t TERRAIN_CHUNKS_PER_SIDE = 16;
constexpr uint32_t TERRAIN_CHUNKS_PER_TILE = TERRAIN_CHUNKS_PER_SIDE * TERRAIN_CHUNKS_PER_SIDE;
constexpr uint32_t TERRAIN_TILES_PER_SIDE = 64;
constexpr uint32_t TERRAIN_TILES_PER_MAP = TERRAIN_TILES_PER_SIDE * TERRAIN_TILES_PER_SIDE;

/** The holes of a chunk: one bit a cell, the cell of column 0 and row 0 in the lowest bit, a row after the other. */
using TerrainHoles = uint64_t;

constexpr TerrainHoles TERRAIN_NO_HOLE = 0;
constexpr TerrainHoles TERRAIN_ALL_HOLES = ~TerrainHoles(0);

/** Whether the cell of a chunk is a hole. Every test of a hole asks this. */
constexpr bool TerrainIsHole(TerrainHoles holes, uint32_t column, uint32_t row) {
    return (holes >> (row * TERRAIN_CELLS_PER_SIDE + column)) & 1;
}

/** A texture of the ground of a tile. */
struct TerrainTexture {
    enum FLAGS : uint32_t {
        /// The texture has no file with its shine beside it.
        F_NO_SPECULAR = 0x1,
    };

    static constexpr uint32_t NO_NAME = 0xFFFFFFFF;

    /// Where its file's name is in the text of the tile; NO_NAME for a texture named by number.
    uint32_t name = 0;
    uint32_t flags = 0;
    /// The number of its file, 0 for a texture named by its text. A tile that names by number may hold a 0 too: that
    /// texture has NO_NAME and no file, and is drawn black. The file a number names is drawn as it is: no
    /// other file is looked for beside it.
    uint32_t file = 0;
    /// The number of the file with its heights, 0 for none.
    uint32_t heightFile = 0;
    /// How many times larger the texture is drawn: it repeats 8 / scale times over a chunk, so the texture
    /// coordinates of its layer are divided by it.
    float scale = 1.0f;
    /// How its layer rises over the others where they blend by height: the values of a texture that does not are 0
    /// and 1.
    float heightScale = 0.0f;
    float heightOffset = 1.0f;
};

/** A layer of the ground of a chunk: a texture, and for all but the lowest how much of it shows at each place. */
struct TerrainLayer {
    enum FLAGS : uint32_t {
        F_NONE = 0,
        ANIMATION_DIRECTION_MASK = 7,
        ANIMATION_SPEED_INDEX_MASK = 7,
        F_ANIMATED = 0x40,
        F_OVERBRIGHT = 0x80,
        F_HAS_WEIGHTS = 0x100,
        /// The weights are a byte a place, packed in runs that end with each row.
        F_WEIGHTS_PACKED = 0x200,
        F_REFLECTION = 0x400,
        F_ANIMATED_OR_OVERBRIGHT = F_ANIMATED | F_OVERBRIGHT,
        /// A layer with one of these is drawn alone: its chunk is not merged with a neighbour.
        F_NO_MERGE_MASK = F_ANIMATED | F_OVERBRIGHT | F_REFLECTION,
    };

    static constexpr uint32_t ANIMATION_SPEED_SHIFT = 3;

    /// A texture of the tile.
    uint32_t texture = 0;
    uint32_t flags = 0;
    /// The row of GroundEffectTexture: what grows on the layer.
    uint32_t effect = 0;
    /// Where its weights start in those of the tile, with F_HAS_WEIGHTS. The reader checked that all the rows the
    /// map's kind of weights reads are there.
    uint32_t weights = 0;
};

/** A model set on the ground. */
struct DoodadPlacement {
    enum FLAGS : uint16_t {
        F_BIODOME = 0x1,
    };

    static constexpr uint32_t NO_NAME = 0xFFFFFFFF;

    /// Where its file's name is in the text of the tile; NO_NAME for a model named by number.
    uint32_t name = 0;
    /// The number of its file, 0 for a model named by its text.
    uint32_t file = 0;
    /// The same model set by two tiles has the same number in both.
    uint32_t uniqueId = 0;
    /// As the file has them: y up, in the axes of the files.
    C3Vector position;
    C3Vector rotation;
    float scale = 1.0f;
    uint16_t flags = 0;
};

/** A building set on the ground. */
struct BuildingPlacement {
    enum FLAGS : uint16_t {
        /// It can be destroyed: the world makes it when the server says in which state it is.
        F_DESTROYABLE = 0x1,
    };

    static constexpr uint32_t NO_NAME = 0xFFFFFFFF;

    /// Where its file's name is in the text of the tile; NO_NAME for a building named by number.
    uint32_t name = 0;
    /// The number of its file, 0 for a building named by its text.
    uint32_t file = 0;
    uint32_t uniqueId = 0;
    C3Vector position;
    C3Vector rotation;
    CAaBox extents;
    uint16_t flags = 0;
    uint16_t doodadSet = 0;
    uint16_t nameSet = 0;
    /// Its size, against the size its file gives it.
    float scale = 1.0f;
};

/** A sound that plays from a place of a chunk. */
struct TerrainSoundEmitter {
    uint32_t sound = 0;
    C3Vector position;
    C3Vector size;
};

/**
 * A sheet of liquid over a part of a chunk: a rectangle of cells with a vertex at each of their corners, a row after
 * the other.
 */
struct TerrainLiquid {
    /// What a vertex has: KIND_HEIGHT_DEPTH and KIND_HEIGHT_COORDS have a height, the others lie at height 0.
    enum KIND : uint8_t {
        KIND_HEIGHT_DEPTH = 0,
        KIND_HEIGHT_COORDS = 1,
        KIND_DEPTH = 2,
        /// A height, two numbers of a texture and a depth.
        KIND_HEIGHT_COORDS_DEPTH = 3,
        /// The file does not say what its vertices are: none is held, and the liquid is not shown.
        KIND_UNKNOWN = 0xFF,
    };

    /// The row of LiquidType; for one of the four old kinds its number, from 1 to 4.
    uint16_t type = 0;
    /// The row of LiquidObject, 0 for a liquid that names none. The tables then say what the liquid is: one they do not
    /// know is held and not shown.
    uint16_t object = 0;
    /// One of the four old kinds: its row of LiquidType and the kind of its vertices then depend on the map and on
    /// the tables, and all three lists of its vertices are filled.
    bool oldKind = false;
    uint8_t vertexKind = KIND_HEIGHT_DEPTH;
    /// The liquid has no vertices of its own though its kind has heights: it lies flat at minLevel, deep everywhere.
    bool flat = false;
    /// In cells of the chunk.
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t width = 0;
    uint8_t height = 0;
    float minLevel = 0.0f;
    float maxLevel = 0.0f;
    /// The cells of the rectangle that have liquid, one bit each, a row after the other. Not for an old kind.
    uint64_t cells = 0;
    std::span<const float> heights;
    /// Empty for KIND_DEPTH when the liquid is deep everywhere.
    std::span<const uint8_t> depths;
    /// Two numbers a vertex.
    std::span<const uint16_t> coords;
    /// For an old kind, what each of the 64 cells of the chunk is: the kind in the low four bits, 15 for none, and
    /// two flags in the high bits.
    std::span<const uint8_t> oldCells;

    uint32_t VertexCount() const {
        return (static_cast<uint32_t>(this->width) + 1) * (static_cast<uint32_t>(this->height) + 1);
    }
};

struct TerrainChunk {
    static constexpr uint32_t NONE = 0xFFFFFFFF;
    /// The drawing blends this many layers at most.
    static constexpr uint32_t MAX_LAYERS = 4;

    enum FLAGS : uint32_t {
        F_NONE = 0,
        /// The baked shadows of the chunk are drawn.
        F_SHADOWS = 0x1,
        F_IMPASSABLE = 0x2,
        /// The weights of the layers have their last row and column: they are not copied from the ones before.
        F_WEIGHTS_COMPLETE = 0x8000,
    };

    uint32_t flags = 0;
    uint32_t area = 0;
    /// Added to the heights of the chunk, which are the tile's list from firstHeight on.
    float baseHeight = 0.0f;
    TerrainHoles holes = TERRAIN_NO_HOLE;
    /// The layer that shows most in each cell, two bits a cell, a word a row.
    uint16_t predominantLayer[TERRAIN_CELLS_PER_SIDE] = {};
    /// Where the two higher bits of that layer start in those of the tile, a word a row; NONE for a chunk whose
    /// layers are numbered in two bits.
    uint32_t predominantLayerHigh = NONE;
    /// The cells where nothing grows, as the holes.
    uint64_t noGrass = 0;
    /// All the layers of the chunk, in the order of the file.
    uint32_t firstLayer = 0;
    uint32_t layerCount = 0;
    /// The layers the drawing blends, MAX_LAYERS at most: all of them, or for a chunk with more the heaviest ones,
    /// in a list of their own after the layers of all the chunks.
    uint32_t firstDrawnLayer = 0;
    uint32_t drawnLayerCount = 0;
    /// Where its colours start in those of the tile; NONE for a chunk without.
    uint32_t colors = NONE;
    /// Where its baked shadows start in those of the tile, a bit a place; NONE for a chunk without.
    uint32_t shadows = NONE;
    /// In the tile's list of numbers: the doodads of the chunk, then its buildings.
    uint32_t firstRef = 0;
    uint32_t doodadCount = 0;
    uint32_t buildingCount = 0;
    uint32_t firstLiquid = 0;
    uint32_t liquidCount = 0;
    uint32_t firstEmitter = 0;
    uint32_t emitterCount = 0;
};

struct TerrainTile {
    /// The two planes of the flying bounds are nine heights each.
    static constexpr uint32_t FLIGHT_BOUNDS_SIZE = 18;

    BuildingBlock block;

    /// The weights of a layer and the baked shadows are squares of 64 >> weightsShift places.
    uint32_t weightsShift = 0;
    std::span<const TerrainChunk> chunks;
    /// TERRAIN_HEIGHTS_PER_CHUNK for each chunk, in the order of the chunks, each relative to its chunk's base.
    std::span<const float> heights;
    /// Three signed bytes for each height: 127 is a length of one.
    std::span<const int8_t> normals;
    /// TERRAIN_HEIGHTS_PER_CHUNK colours for each chunk that has some, in the order of the bytes the file has.
    std::span<const CImVector> colors;
    std::span<const uint8_t> shadows;
    std::span<const uint8_t> weights;
    std::span<const TerrainTexture> textures;
    std::span<const TerrainLayer> layers;
    std::span<const uint16_t> predominantLayerHigh;
    std::span<const DoodadPlacement> doodads;
    std::span<const BuildingPlacement> buildings;
    std::span<const uint32_t> refs;
    std::span<const TerrainLiquid> liquids;
    std::span<const TerrainSoundEmitter> emitters;
    /// Empty, or FLIGHT_BOUNDS_SIZE heights: the highest and the lowest a flying thing may go.
    std::span<const int16_t> flightBounds;
    /// The names of the files, each closed by a zero.
    std::span<const char> names;

    const char* Name(uint32_t at) const {
        return this->names.data() + at;
    }

    std::span<const TerrainLayer> Layers(const TerrainChunk& chunk) const {
        return this->layers.subspan(chunk.firstLayer, chunk.layerCount);
    }

    std::span<const TerrainLayer> DrawnLayers(const TerrainChunk& chunk) const {
        return this->layers.subspan(chunk.firstDrawnLayer, chunk.drawnLayerCount);
    }

    /**
     * The layer that shows most in a cell of a chunk: it gives the ground its sound and its grass.
     *
     * @return    null when the cell names a layer the chunk does not have
     */
    const TerrainLayer* PredominantLayer(const TerrainChunk& chunk, uint32_t column, uint32_t row) const {
        uint32_t layer = (chunk.predominantLayer[row] >> (column * 2)) & 3;

        if (chunk.predominantLayerHigh != TerrainChunk::NONE) {
            layer |= ((this->predominantLayerHigh[chunk.predominantLayerHigh + row] >> (column * 2)) & 3) << 2;
        }

        return layer < chunk.layerCount ? &this->layers[chunk.firstLayer + layer] : nullptr;
    }
};

/** A map: which of its tiles exist, and what holds for all of them. */
struct TerrainMap {
    enum FLAGS : uint32_t {
        /// The map is one building and has no ground.
        F_GLOBAL_BUILDING = 0x1,
        F_VERTEX_COLORS = 0x2,
        /// The weights of the layers are a byte a place, and the four layers of a chunk are blended in one pass.
        F_BIG_WEIGHTS = 0x4,
        /// The models each chunk names are sorted from the largest to the smallest.
        F_DOODADS_SORTED_BY_SIZE = 0x8,
        /// The layers blend by the heights of their textures. Their weights are then a byte a place too.
        F_BLEND_BY_HEIGHT = 0x80,
    };

    /// The files of a tile by their numbers, on a map that names them so.
    struct TileFiles {
        uint32_t root = 0;
        uint32_t objects = 0;
        uint32_t farObjects = 0;
        uint32_t textures = 0;
        /// The ground seen from far (CoarseGround.h), its picture and the picture of its normals.
        uint32_t coarseGround = 0;
        uint32_t farPicture = 0;
        uint32_t farNormals = 0;
    };

    uint32_t flags = 0;
    std::array<bool, TERRAIN_TILES_PER_MAP> tiles = {};
    /// The map names the files of its tiles by number: a tile is then up to four files. Else a tile is one file,
    /// named after its place.
    bool filesByNumber = false;
    std::array<TileFiles, TERRAIN_TILES_PER_MAP> tileFiles = {};
    /// With F_GLOBAL_BUILDING. Its name is the text below, not a place in a tile's text.
    BuildingPlacement globalBuilding;
    char globalBuildingName[260] = {};

    bool BigWeights() const {
        return (this->flags & (F_BIG_WEIGHTS | F_BLEND_BY_HEIGHT)) != 0;
    }
};

/** The ground of a whole map seen from far: 17 x 17 corners a tile, and 16 x 16 centres. */
struct LowDetailTerrain {
    static constexpr uint32_t HEIGHTS_PER_TILE = 17 * 17 + 16 * 16;
    static constexpr uint32_t HOLE_ROWS = 16;
    static constexpr uint16_t NONE = 0xFFFF;

    BuildingBlock block;

    /// The place of each tile in the lists below; NONE for a tile without.
    std::span<const uint16_t> tiles;
    /// HEIGHTS_PER_TILE for each tile that has some.
    std::span<const int16_t> heights;
    /// HOLE_ROWS words for each of these tiles: a bit a cell, all zero for a tile without holes.
    std::span<const uint16_t> holes;
    /// Whether the tile has holes at all.
    std::span<const uint8_t> hasHoles;
    /// The buildings seen from far.
    std::span<const BuildingPlacement> buildings;
    std::span<const char> names;
};
