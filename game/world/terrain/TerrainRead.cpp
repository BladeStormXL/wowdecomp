#include "game/world/terrain/TerrainRead.h"
#include <vector>
#include "game/world/buildings/BuildingReadParts.h"

// See TerrainRead.h.

using namespace BuildingReadParts;

namespace {

constexpr uint32_t TERRAIN_FILE_VERSION = 18;

constexpr uint32_t MVER = ChunkTag("MVER");
constexpr uint32_t MHDR = ChunkTag("MHDR");
constexpr uint32_t MCIN = ChunkTag("MCIN");
constexpr uint32_t MTEX = ChunkTag("MTEX");
constexpr uint32_t MMDX = ChunkTag("MMDX");
constexpr uint32_t MMID = ChunkTag("MMID");
constexpr uint32_t MWMO = ChunkTag("MWMO");
constexpr uint32_t MWID = ChunkTag("MWID");
constexpr uint32_t MDDF = ChunkTag("MDDF");
constexpr uint32_t MODF = ChunkTag("MODF");
constexpr uint32_t MH2O = ChunkTag("MH2O");
constexpr uint32_t MCNK = ChunkTag("MCNK");
constexpr uint32_t MFBO = ChunkTag("MFBO");
constexpr uint32_t MTXF = ChunkTag("MTXF");
constexpr uint32_t MCVT = ChunkTag("MCVT");
constexpr uint32_t MCNR = ChunkTag("MCNR");
constexpr uint32_t MCLY = ChunkTag("MCLY");
constexpr uint32_t MCRF = ChunkTag("MCRF");
constexpr uint32_t MCSH = ChunkTag("MCSH");
constexpr uint32_t MCAL = ChunkTag("MCAL");
constexpr uint32_t MCLQ = ChunkTag("MCLQ");
constexpr uint32_t MCSE = ChunkTag("MCSE");
constexpr uint32_t MCCV = ChunkTag("MCCV");
constexpr uint32_t MPHD = ChunkTag("MPHD");
constexpr uint32_t MAIN = ChunkTag("MAIN");
constexpr uint32_t MAOF = ChunkTag("MAOF");
constexpr uint32_t MARE = ChunkTag("MARE");
constexpr uint32_t MAHO = ChunkTag("MAHO");

constexpr size_t CHUNK_HEADER_SIZE = 8;
constexpr size_t TILE_HEADER_SIZE = 64;
constexpr size_t GROUND_HEADER_SIZE = 128;
constexpr size_t LAYER_SIZE = 16;
constexpr size_t PLACED_DOODAD_SIZE = 36;
constexpr size_t PLACED_BUILDING_SIZE = 64;
constexpr size_t NORMALS_SIZE = TERRAIN_HEIGHTS_PER_CHUNK * 3;
/// What a file says the normals take: thirteen bytes more than they do, which the size written in most files leaves out.
constexpr size_t NORMALS_SIZE_IN_FILE = 448;
constexpr size_t LIQUID_CHUNK_SIZE = 12;
constexpr size_t LIQUID_INSTANCE_SIZE = 24;
constexpr uint32_t OLD_LIQUID_KINDS = 4;
constexpr uint32_t OLD_LIQUID_FIRST_FLAG = 0x4;
constexpr uint32_t OLD_LIQUID_VERTICES = 9 * 9;
constexpr uint32_t OLD_LIQUID_CELLS = 8 * 8;
/// The levels, the vertices and the cells of an old liquid; two flows follow, which nothing reads.
constexpr size_t OLD_LIQUID_READ_SIZE = 8 + OLD_LIQUID_VERTICES * 8 + OLD_LIQUID_CELLS;
constexpr size_t OLD_LIQUID_SIZE = OLD_LIQUID_READ_SIZE + 4 + 2 * 40;
constexpr uint32_t LOW_DETAIL_BUILDING_SIZE = 64;

static_assert(sizeof(TerrainSoundEmitter) == 28 && sizeof(TerrainLayer) == 16);

/** The chunk of each tag a file has once; a tag met again replaces the one before. */
struct Found {
    Bytes bytes;
    bool there = false;
    /// Where its eight bytes of tag and size start in the file.
    size_t at = 0;

    void Set(Bytes chunk, const std::byte* fileStart) {
        this->bytes = chunk;
        this->there = true;
        this->at = static_cast<size_t>(chunk.data() - fileStart) - CHUNK_HEADER_SIZE;
    }
};

/** What the first pass keeps of a chunk of ground. */
struct GroundParts {
    Bytes header;
    Bytes heights;
    Bytes normals;
    Bytes layers;
    Bytes refs;
    Bytes shadows;
    Bytes weights;
    Bytes oldLiquids;
    Bytes emitters;
    Bytes colors;
    bool hasShadows = false;
    bool hasColors = false;
    bool hasWeights = false;
    bool hasOldLiquids = false;
    bool there = false;
    uint32_t layerCount = 0;
    uint32_t doodadCount = 0;
    uint32_t buildingCount = 0;
    uint32_t emitterCount = 0;
    uint32_t oldLiquidCount = 0;
    uint32_t liquidCount = 0;
    /// Where its liquids of the newer kind start in the tile's chunk of liquids.
    size_t liquidsAt = 0;
};

/** The rectangle and the lists of one liquid of the newer kind, checked against its chunk. */
struct LiquidParts {
    TerrainLiquid liquid;
    size_t heightsAt = 0;
    size_t depthsAt = 0;
    size_t coordsAt = 0;
    bool hasHeights = false;
    bool hasDepths = false;
    bool hasCoords = false;
};

/// Far above what ground has: two liquids in a chunk at most in the files of the game.
constexpr uint32_t MAX_LIQUIDS_PER_CHUNK = 32;

/** How many bytes of all three kinds the liquids of a tile take. */
struct LiquidSizes {
    size_t floats = 0;
    size_t bytes = 0;
    size_t words = 0;
};

/** The holes of a stock chunk, a bit for two cells by two, as a bit a cell. */
TerrainHoles WidenHoles(uint16_t holes) {
    TerrainHoles wide = TERRAIN_NO_HOLE;

    for (uint32_t row = 0; row < TERRAIN_CELLS_PER_SIDE; row++) {
        for (uint32_t column = 0; column < TERRAIN_CELLS_PER_SIDE; column++) {
            if ((holes >> (4 * (row >> 1) + (column >> 1))) & 1) {
                wide |= TerrainHoles(1) << (row * TERRAIN_CELLS_PER_SIDE + column);
            }
        }
    }

    return wide;
}

/// A name of a file is copied into buffers of the length of a path, with room left for what is added to it.
constexpr size_t MAX_NAME_LENGTH = 240;

/** Whether a text has a closing zero at or after a place, near enough for the name of a file. */
bool EndsAfter(Bytes text, size_t at) {
    for (size_t i = at; i < text.size() && i - at <= MAX_NAME_LENGTH; i++) {
        if (text[i] == std::byte(0)) {
            return true;
        }
    }

    return false;
}

/**
 * Why the weights of a layer are not all there, null when they are, from a place of the chunk's weights on, for a square of the given
 * side: a row of half bytes or of bytes after the other, or runs, of which the last of a row may go past its end.
 */
const char* WeightsFault(Bytes weights, size_t at, uint32_t side, bool big, bool packed) {
    static const char* const SHORT = "the weights of a layer end before their square";

    if (at > weights.size()) {
        return SHORT;
    }

    const size_t left = weights.size() - at;

    if (!big) {
        return left >= static_cast<size_t>(side) * (side >> 1) ? nullptr : SHORT;
    }

    if (!packed) {
        return left >= static_cast<size_t>(side) * side ? nullptr : SHORT;
    }

    size_t in = at;

    for (uint32_t row = 0; row < side; row++) {
        uint32_t out = 0;

        while (out < side) {
            if (in >= weights.size()) {
                return SHORT;
            }

            const uint8_t head = static_cast<uint8_t>(weights[in++]);
            const uint32_t run = head & 0x7F;

            // A run of one value takes one byte more, a run of values as many as it is long.
            const size_t taken = (head & 0x80) ? 1 : run;

            if (taken > weights.size() - in) {
                return SHORT;
            }

            // A run longer than what is left of its row is accepted: the drawing cuts it at the end of the row.
            in += taken;
            out += run;
        }
    }

    return nullptr;
}

/**
 * Walks the chunks inside a chunk of ground. The sizes three of them have in the files are not what they take: the
 * header of the ground says it for the weights and for the old liquids, and the normals always take the same.
 *
 * @return    false for a chunk that goes on past the end
 */
template <class Visit>
bool WalkGround(Bytes body, uint32_t weightsSize, uint32_t oldLiquidsSize, Visit&& visit) {
    while (body.size() >= CHUNK_HEADER_SIZE) {
        const uint32_t tag = Load<uint32_t>(body, 0);
        size_t size = Load<uint32_t>(body, 4);
        body = body.subspan(CHUNK_HEADER_SIZE);

        if (tag == MCNR) {
            // The thirteen bytes after the normals are left out of the size by the files of this version.
            size = NORMALS_SIZE_IN_FILE <= body.size() ? NORMALS_SIZE_IN_FILE : NORMALS_SIZE;
        } else if (tag == MCAL) {
            if (weightsSize < CHUNK_HEADER_SIZE) {
                return false;
            }

            size = weightsSize - CHUNK_HEADER_SIZE;
        } else if (tag == MCLQ && oldLiquidsSize > CHUNK_HEADER_SIZE) {
            size = oldLiquidsSize - CHUNK_HEADER_SIZE;
        }

        if (size > body.size()) {
            return false;
        }

        visit(tag, body.first(size));
        body = body.subspan(size);
    }

    return true;
}

/**
 * Reads the liquids of the newer kind of one chunk of ground from the tile's chunk of liquids.
 *
 * @return    null when they fit, else why they do not
 */
const char* MeasureLiquids(Bytes liquids, uint32_t chunk, std::vector<LiquidParts>& out, LiquidSizes& sizes, TerrainReadNotes* notes) {
    const size_t entry = static_cast<size_t>(chunk) * LIQUID_CHUNK_SIZE;
    const uint32_t instancesAt = Load<uint32_t>(liquids, entry);
    const uint32_t count = Load<uint32_t>(liquids, entry + 4);

    if (!count) {
        return nullptr;
    }

    if (instancesAt > liquids.size() || count > (liquids.size() - instancesAt) / LIQUID_INSTANCE_SIZE) {
        return "liquids past the end of their chunk";
    }

    // Every chunk may name the same liquids: without a limit, a small file would ask for a great deal of memory.
    if (count > MAX_LIQUIDS_PER_CHUNK) {
        return "more liquids in a chunk than any ground has";
    }

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = instancesAt + static_cast<size_t>(i) * LIQUID_INSTANCE_SIZE;
        LiquidParts parts;
        TerrainLiquid& liquid = parts.liquid;
        const uint16_t kind = Load<uint16_t>(liquids, at + 2);
        liquid.type = Load<uint16_t>(liquids, at);
        liquid.vertexKind = static_cast<uint8_t>(kind < 0xFF ? kind : 0xFF);
        liquid.minLevel = Load<float>(liquids, at + 4);
        liquid.maxLevel = Load<float>(liquids, at + 8);
        liquid.x = Load<uint8_t>(liquids, at + 12);
        liquid.y = Load<uint8_t>(liquids, at + 13);
        liquid.width = Load<uint8_t>(liquids, at + 14);
        liquid.height = Load<uint8_t>(liquids, at + 15);
        const uint32_t cellsAt = Load<uint32_t>(liquids, at + 16);
        const uint32_t verticesAt = Load<uint32_t>(liquids, at + 20);

        if (liquid.x + liquid.width > TERRAIN_CELLS_PER_SIDE || liquid.y + liquid.height > TERRAIN_CELLS_PER_SIDE) {
            return "a liquid wider than its chunk";
        }

        liquid.cells = ~uint64_t(0);

        if (cellsAt) {
            const size_t cellBytes = (static_cast<size_t>(liquid.width) * liquid.height + 7) / 8;

            if (cellsAt > liquids.size() || cellBytes > liquids.size() - cellsAt) {
                return "the cells of a liquid past the end of their chunk";
            }

            liquid.cells = 0;
            memcpy(&liquid.cells, liquids.data() + cellsAt, cellBytes);
        }

        const size_t vertices = liquid.VertexCount();
        size_t needed = 0;

        // Without vertices of its own, a liquid with heights has always taken them from the start of the chunk.
        switch (liquid.vertexKind) {
            case TerrainLiquid::KIND_HEIGHT_DEPTH:
                parts.hasHeights = true;
                parts.hasDepths = true;
                parts.heightsAt = verticesAt;
                parts.depthsAt = verticesAt + vertices * sizeof(float);
                needed = vertices * (sizeof(float) + 1);
                break;

            case TerrainLiquid::KIND_HEIGHT_COORDS:
                parts.hasHeights = true;
                parts.hasCoords = true;
                parts.heightsAt = verticesAt;
                parts.coordsAt = verticesAt + vertices * sizeof(float);
                needed = vertices * (sizeof(float) + 2 * sizeof(uint16_t));
                break;

            case TerrainLiquid::KIND_DEPTH:
                parts.hasDepths = verticesAt != 0;
                parts.depthsAt = verticesAt;
                needed = parts.hasDepths ? vertices : 0;
                break;

            default:
                break;
        }

        if (verticesAt > liquids.size() || needed > liquids.size() - verticesAt) {
            return "the vertices of a liquid past the end of their chunk";
        }

        sizes.floats += parts.hasHeights ? vertices : 0;
        sizes.bytes += parts.hasDepths ? vertices : 0;
        sizes.words += parts.hasCoords ? vertices * 2 : 0;

        if (notes) {
            notes->liquids++;
            notes->liquidsWithoutVertices += parts.hasHeights && !verticesAt;
        }

        out.push_back(parts);
    }

    return nullptr;
}

template <class T>
size_t AddList(Layout& layout, size_t count) {
    return layout.Add<T>(count);
}

} // namespace

ChunkUse TerrainTileChunkUse(uint32_t tag) {
    switch (tag) {
        case MVER:
        case MHDR:
        case MTEX:
        case MMDX:
        case MMID:
        case MWMO:
        case MWID:
        case MDDF:
        case MODF:
        case MH2O:
        case MCNK:
        case MFBO:
        case MTXF:
            return ChunkUse::Held;

        // Where the chunks of ground are: they are found by their tag.
        case MCIN:
            return ChunkUse::NotNeeded;

        default:
            return ChunkUse::Unknown;
    }
}

ChunkUse TerrainTileSubChunkUse(uint32_t tag) {
    switch (tag) {
        case MCVT:
        case MCNR:
        case MCLY:
        case MCRF:
        case MCSH:
        case MCAL:
        case MCLQ:
        case MCSE:
        case MCCV:
            return ChunkUse::Held;

        default:
            return ChunkUse::Unknown;
    }
}

ChunkUse TerrainMapChunkUse(uint32_t tag) {
    switch (tag) {
        case MVER:
        case MPHD:
        case MAIN:
        case MWMO:
        case MODF:
            return ChunkUse::Held;

        default:
            return ChunkUse::Unknown;
    }
}

ChunkUse LowDetailTerrainChunkUse(uint32_t tag) {
    switch (tag) {
        case MVER:
        case MWMO:
        case MWID:
        case MODF:
        case MAOF:
        case MARE:
        case MAHO:
            return ChunkUse::Held;

        default:
            return ChunkUse::Unknown;
    }
}

std::unique_ptr<TerrainTile> ReadTerrainTile(Bytes file, const TerrainMapFacts& map, ReadReport& report, TerrainReadNotes* notes) {
    report = ReadReport();

    Found version, header, textureNames, doodadNames, doodadNameAt, buildingNames, buildingNameAt, doodads, buildings, liquids, flightBounds, textureFlags, index;
    std::vector<GroundParts> ground(TERRAIN_CHUNKS_PER_TILE);
    std::vector<size_t> groundAt(TERRAIN_CHUNKS_PER_TILE);
    const char* fault = nullptr;
    uint32_t faultTag = 0;
    uint32_t headerDisagrees = 0;

    const bool whole = WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        Found* found = nullptr;

        switch (tag) {
            case MVER: found = &version; break;
            case MHDR: found = &header; break;
            case MCIN: found = &index; break;
            case MTEX: found = &textureNames; break;
            case MMDX: found = &doodadNames; break;
            case MMID: found = &doodadNameAt; break;
            case MWMO: found = &buildingNames; break;
            case MWID: found = &buildingNameAt; break;
            case MDDF: found = &doodads; break;
            case MODF: found = &buildings; break;
            case MH2O: found = &liquids; break;
            case MFBO: found = &flightBounds; break;
            case MTXF: found = &textureFlags; break;

            case MCNK: {
                if (bytes.size() < GROUND_HEADER_SIZE) {
                    fault = "ground shorter than its header";
                    faultTag = MCNK;
                    return;
                }

                const uint32_t x = Load<uint32_t>(bytes, 0x04);
                const uint32_t y = Load<uint32_t>(bytes, 0x08);

                if (x >= TERRAIN_CHUNKS_PER_SIDE || y >= TERRAIN_CHUNKS_PER_SIDE) {
                    fault = "ground at a place the tile does not have";
                    faultTag = MCNK;
                    return;
                }

                GroundParts& parts = ground[y * TERRAIN_CHUNKS_PER_SIDE + x];

                if (parts.there) {
                    fault = "two grounds at one place";
                    faultTag = MCNK;
                    return;
                }

                parts.there = true;
                parts.header = bytes.first(GROUND_HEADER_SIZE);
                groundAt[y * TERRAIN_CHUNKS_PER_SIDE + x] = static_cast<size_t>(bytes.data() - file.data()) - CHUNK_HEADER_SIZE;
                const uint32_t weightsSize = Load<uint32_t>(bytes, 0x28);
                const uint32_t oldLiquidsSize = Load<uint32_t>(bytes, 0x64);

                const bool wholeGround = WalkGround(bytes.subspan(GROUND_HEADER_SIZE), weightsSize, oldLiquidsSize, [&](uint32_t subTag, Bytes sub) {
                    switch (subTag) {
                        case MCVT: parts.heights = sub; break;
                        case MCNR: parts.normals = sub; break;
                        case MCLY: parts.layers = sub; break;
                        case MCRF: parts.refs = sub; break;
                        case MCSH: parts.shadows = sub; parts.hasShadows = true; break;
                        case MCAL: parts.weights = sub; parts.hasWeights = true; break;
                        case MCSE: parts.emitters = sub; break;
                        case MCCV: parts.colors = sub; parts.hasColors = true; break;

                        case MCLQ:
                            // Old liquids are there only when the header gives them a size.
                            if (oldLiquidsSize > CHUNK_HEADER_SIZE) {
                                parts.oldLiquids = sub;
                                parts.hasOldLiquids = true;
                            }

                            break;

                        default:
                            if (!report.unknownChunk) {
                                report.unknownChunk = subTag;
                            }

                            break;
                    }
                });

                if (!wholeGround && !fault) {
                    fault = "a chunk that goes on past the end of its ground";
                    faultTag = MCNK;
                }

                return;
            }

            default:
                if (!report.unknownChunk) {
                    report.unknownChunk = tag;
                }

                return;
        }

        found->Set(bytes, file.data());
    });

    if (fault) {
        return Refuse(report, faultTag, fault);
    }

    if (!whole) {
        return Refuse(report, 0, "a chunk that goes on past the end of the file");
    }

    if (!version.there || version.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(version.bytes, 0) != TERRAIN_FILE_VERSION) {
        return Refuse(report, MVER, "not a tile of this version");
    }

    if (!header.there || header.bytes.size() < TILE_HEADER_SIZE) {
        return Refuse(report, MHDR, "no header");
    }

    for (const Found* needed : { &textureNames, &doodadNames, &doodadNameAt, &buildingNames, &buildingNameAt, &doodads, &buildings }) {
        if (!needed->there) {
            return Refuse(report, 0, "a tile without one of its lists");
        }
    }

    // The header says where each list is, counted from its own start. The lists are taken where their tags are; the
    // header still decides which of the three lists a tile may lack are used.
    const size_t headerBase = header.at + CHUNK_HEADER_SIZE;
    const uint32_t tileFlags = Load<uint32_t>(header.bytes, 0x00);
    const bool useFlightBounds = (tileFlags & 0x1) != 0;
    const bool useLiquids = Load<uint32_t>(header.bytes, 0x28) != 0;
    const bool useTextureFlags = Load<uint32_t>(header.bytes, 0x2C) != 0;
    const uint32_t weightsShift = Load<uint8_t>(header.bytes, 0x30);

    const auto agrees = [&](const Found& found, size_t offsetAt, bool used) {
        const uint32_t offset = Load<uint32_t>(header.bytes, offsetAt);
        headerDisagrees += used ? !found.there || headerBase + offset != found.at : false;
    };
    agrees(index, 0x04, true);
    agrees(textureNames, 0x08, true);
    agrees(doodadNames, 0x0C, true);
    agrees(doodadNameAt, 0x10, true);
    agrees(buildingNames, 0x14, true);
    agrees(buildingNameAt, 0x18, true);
    agrees(doodads, 0x1C, true);
    agrees(buildings, 0x20, true);
    agrees(flightBounds, 0x24, useFlightBounds);
    agrees(liquids, 0x28, useLiquids);
    agrees(textureFlags, 0x2C, useTextureFlags);

    if (index.there && index.bytes.size() >= TERRAIN_CHUNKS_PER_TILE * 16) {
        for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
            headerDisagrees += ground[i].there && Load<uint32_t>(index.bytes, static_cast<size_t>(i) * 16) != groundAt[i];
        }
    }

    if (weightsShift > 3) {
        return Refuse(report, MHDR, "weights smaller than the client draws");
    }

    if (useFlightBounds && (!flightBounds.there || flightBounds.bytes.size() < TerrainTile::FLIGHT_BOUNDS_SIZE * sizeof(int16_t))) {
        return Refuse(report, MFBO, "flying bounds the header promises are not there");
    }

    if (useLiquids && !liquids.there) {
        return Refuse(report, MH2O, "liquids the header promises are not there");
    }

    // Liquids of no size are no liquids.
    const bool hasLiquids = useLiquids && !liquids.bytes.empty();

    if (hasLiquids && liquids.bytes.size() < TERRAIN_CHUNKS_PER_TILE * LIQUID_CHUNK_SIZE) {
        return Refuse(report, MH2O, "liquids shorter than their header");
    }

    // The names of the textures: one after the other, each closed by a zero.
    std::vector<uint32_t> textureAt;

    for (size_t at = 0; at < textureNames.bytes.size();) {
        if (!EndsAfter(textureNames.bytes, at)) {
            return Refuse(report, MTEX, "a name that is not closed");
        }

        textureAt.push_back(static_cast<uint32_t>(at));

        while (textureNames.bytes[at] != std::byte(0)) {
            at++;
        }

        at++;
    }

    const size_t doodadCount = doodads.bytes.size() / PLACED_DOODAD_SIZE;
    const size_t buildingCount = buildings.bytes.size() / PLACED_BUILDING_SIZE;
    const size_t doodadNameCount = doodadNameAt.bytes.size() / sizeof(uint32_t);
    const size_t buildingNameCount = buildingNameAt.bytes.size() / sizeof(uint32_t);
    const uint32_t side = 64u >> weightsShift;
    const size_t shadowSize = static_cast<size_t>(side) * (side >> 3);

    size_t layerCount = 0;
    size_t colorCount = 0;
    size_t shadowBytes = 0;
    size_t weightBytes = 0;
    size_t refCount = 0;
    size_t emitterCount = 0;
    size_t oldLiquidCount = 0;
    std::vector<LiquidParts> liquidParts;
    LiquidSizes liquidSizes;

    for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
        GroundParts& parts = ground[i];

        if (!parts.there) {
            return Refuse(report, MCNK, "a tile without all its grounds");
        }

        if (parts.heights.size() < TERRAIN_HEIGHTS_PER_CHUNK * sizeof(float)) {
            return Refuse(report, MCVT, "ground without all its heights");
        }

        if (parts.normals.size() < NORMALS_SIZE) {
            return Refuse(report, MCNR, "ground without all its normals");
        }

        const uint32_t flags = Load<uint32_t>(parts.header, 0x00);
        parts.layerCount = Load<uint32_t>(parts.header, 0x0C);
        parts.doodadCount = Load<uint32_t>(parts.header, 0x10);
        parts.buildingCount = Load<uint32_t>(parts.header, 0x38);
        parts.emitterCount = Load<uint32_t>(parts.header, 0x5C);

        if (parts.layerCount > TerrainChunk::MAX_LAYERS) {
            return Refuse(report, MCLY, "more layers than the client blends");
        }

        if (parts.layers.size() / LAYER_SIZE < parts.layerCount) {
            return Refuse(report, MCLY, "fewer layers than the ground counts");
        }

        for (uint32_t layer = 0; layer < parts.layerCount; layer++) {
            const size_t at = static_cast<size_t>(layer) * LAYER_SIZE;
            const uint32_t layerFlags = Load<uint32_t>(parts.layers, at + 4);

            if (Load<uint32_t>(parts.layers, at) >= textureAt.size()) {
                return Refuse(report, MCLY, "a layer with a texture the tile does not have");
            }

            if (!(layerFlags & TerrainLayer::F_HAS_WEIGHTS)) {
                continue;
            }

            if (!parts.hasWeights) {
                return Refuse(report, MCAL, "a layer with weights in ground that has none");
            }

            if (const char* reason = WeightsFault(parts.weights, Load<uint32_t>(parts.layers, at + 8), side, map.bigWeights, (layerFlags & TerrainLayer::F_WEIGHTS_PACKED) != 0)) {
                return Refuse(report, MCAL, reason);
            }
        }

        if (parts.refs.size() / sizeof(uint32_t) < static_cast<uint64_t>(parts.doodadCount) + parts.buildingCount) {
            return Refuse(report, MCRF, "fewer placements than the ground counts");
        }

        for (uint32_t ref = 0; ref < parts.doodadCount + parts.buildingCount; ref++) {
            const uint32_t placement = Load<uint32_t>(parts.refs, static_cast<size_t>(ref) * sizeof(uint32_t));

            if (placement >= (ref < parts.doodadCount ? doodadCount : buildingCount)) {
                return Refuse(report, MCRF, "a placement the tile does not have");
            }
        }

        // Sounds the ground counts and does not have were never played.
        if (parts.emitters.size() / sizeof(TerrainSoundEmitter) < parts.emitterCount) {
            if (parts.emitters.data() && notes) {
                notes->promisedAndMissing++;
            }

            parts.emitterCount = parts.emitters.data() ? static_cast<uint32_t>(parts.emitters.size() / sizeof(TerrainSoundEmitter)) : 0;
        }

        if (parts.hasShadows && parts.shadows.size() < shadowSize) {
            return Refuse(report, MCSH, "baked shadows shorter than their square");
        }

        if (parts.hasColors && parts.colors.size() < TERRAIN_HEIGHTS_PER_CHUNK * sizeof(uint32_t)) {
            return Refuse(report, MCCV, "ground without all its colours");
        }

        if (parts.hasOldLiquids) {
            for (uint32_t kind = 0; kind < OLD_LIQUID_KINDS; kind++) {
                parts.oldLiquidCount += (flags & (OLD_LIQUID_FIRST_FLAG << kind)) != 0;
            }

            if (parts.oldLiquidCount && parts.oldLiquids.size() < (parts.oldLiquidCount - 1) * OLD_LIQUID_SIZE + OLD_LIQUID_READ_SIZE) {
                return Refuse(report, MCLQ, "fewer old liquids than the ground has kinds");
            }
        }

        if (hasLiquids) {
            const size_t before = liquidParts.size();
            parts.liquidsAt = before;

            if (const char* reason = MeasureLiquids(liquids.bytes, i, liquidParts, liquidSizes, notes)) {
                return Refuse(report, MH2O, reason);
            }

            parts.liquidCount = static_cast<uint32_t>(liquidParts.size() - before);
        }

        layerCount += parts.layerCount;
        colorCount += parts.hasColors;
        shadowBytes += parts.hasShadows ? shadowSize : 0;
        weightBytes += parts.weights.size();
        refCount += static_cast<size_t>(parts.doodadCount) + parts.buildingCount;
        emitterCount += parts.emitterCount;
        oldLiquidCount += parts.oldLiquidCount;
    }

    liquidSizes.floats += oldLiquidCount * OLD_LIQUID_VERTICES;
    liquidSizes.bytes += oldLiquidCount * (OLD_LIQUID_VERTICES + OLD_LIQUID_CELLS);
    liquidSizes.words += oldLiquidCount * OLD_LIQUID_VERTICES * 2;

    if (notes) {
        notes->headerDisagrees += headerDisagrees;
        notes->oldLiquids += static_cast<uint32_t>(oldLiquidCount);
    }

    // The text of the tile: the names of the textures, of the models and of the buildings, each part closed by a zero
    // of its own so that a last name the file left open ends there.
    const size_t doodadNamesBase = textureNames.bytes.size() + 1;
    const size_t buildingNamesBase = doodadNamesBase + doodadNames.bytes.size() + 1;
    const size_t namesSize = buildingNamesBase + buildingNames.bytes.size() + 1;

    Layout layout;
    const size_t chunksAt = AddList<TerrainChunk>(layout, TERRAIN_CHUNKS_PER_TILE);
    const size_t heightsAt = AddList<float>(layout, TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK);
    const size_t colorsAt = AddList<CImVector>(layout, colorCount * TERRAIN_HEIGHTS_PER_CHUNK);
    const size_t liquidFloatsAt = AddList<float>(layout, liquidSizes.floats);
    const size_t texturesAt = AddList<TerrainTexture>(layout, textureAt.size());
    const size_t layersAt = AddList<TerrainLayer>(layout, layerCount);
    const size_t doodadsAt = AddList<DoodadPlacement>(layout, doodadCount);
    const size_t buildingsAt = AddList<BuildingPlacement>(layout, buildingCount);
    const size_t refsAt = AddList<uint32_t>(layout, refCount);
    const size_t liquidsAt = AddList<TerrainLiquid>(layout, oldLiquidCount + liquidParts.size());
    const size_t emittersAt = AddList<TerrainSoundEmitter>(layout, emitterCount);
    const size_t liquidWordsAt = AddList<uint16_t>(layout, liquidSizes.words);
    const size_t flightBoundsAt = AddList<int16_t>(layout, useFlightBounds ? TerrainTile::FLIGHT_BOUNDS_SIZE : 0);
    const size_t normalsAt = AddList<int8_t>(layout, TERRAIN_CHUNKS_PER_TILE * NORMALS_SIZE);
    const size_t shadowsAt = AddList<uint8_t>(layout, shadowBytes);
    const size_t weightsAt = AddList<uint8_t>(layout, weightBytes);
    const size_t liquidBytesAt = AddList<uint8_t>(layout, liquidSizes.bytes);
    const size_t namesAt = AddList<char>(layout, namesSize);

    auto tile = std::make_unique<TerrainTile>();
    tile->block = layout.Make();

    if (!tile->block.bytes) {
        return Refuse(report, 0, "no memory for the tile");
    }

    const BuildingBlock& block = tile->block;
    tile->weightsShift = weightsShift;

    std::span<char> names = Place<char>(block, namesAt, namesSize);
    memcpy(names.data(), textureNames.bytes.data(), textureNames.bytes.size());
    memcpy(names.data() + doodadNamesBase, doodadNames.bytes.data(), doodadNames.bytes.size());
    memcpy(names.data() + buildingNamesBase, buildingNames.bytes.data(), buildingNames.bytes.size());
    tile->names = names;

    std::span<TerrainTexture> textures = Place<TerrainTexture>(block, texturesAt, textureAt.size());
    const size_t textureFlagCount = useTextureFlags && textureFlags.there ? textureFlags.bytes.size() / sizeof(uint32_t) : 0;

    for (size_t i = 0; i < textures.size(); i++) {
        textures[i].name = textureAt[i];
        textures[i].flags = i < textureFlagCount ? Load<uint32_t>(textureFlags.bytes, i * sizeof(uint32_t)) : 0;
    }

    tile->textures = textures;

    // A placement keeps this when the tile does not have its name, or has it unclosed or too long for the name of a
    // file: no ground may then refer to it.
    constexpr uint32_t NO_NAME = 0xFFFFFFFF;

    const auto nameOf = [](uint32_t nameId, Bytes offsets, size_t offsetCount, Bytes text, size_t base) {
        if (nameId >= offsetCount) {
            return NO_NAME;
        }

        const uint32_t at = Load<uint32_t>(offsets, static_cast<size_t>(nameId) * sizeof(uint32_t));
        return EndsAfter(text, at) ? static_cast<uint32_t>(base + at) : NO_NAME;
    };

    std::span<DoodadPlacement> placedDoodads = Place<DoodadPlacement>(block, doodadsAt, doodadCount);

    for (size_t i = 0; i < doodadCount; i++) {
        const size_t at = i * PLACED_DOODAD_SIZE;
        DoodadPlacement& doodad = *new (&placedDoodads[i]) DoodadPlacement();
        doodad.name = nameOf(Load<uint32_t>(doodads.bytes, at), doodadNameAt.bytes, doodadNameCount, doodadNames.bytes, doodadNamesBase);
        doodad.uniqueId = Load<uint32_t>(doodads.bytes, at + 4);
        doodad.position = Load<C3Vector>(doodads.bytes, at + 8);
        doodad.rotation = Load<C3Vector>(doodads.bytes, at + 20);
        doodad.scale = Load<uint16_t>(doodads.bytes, at + 32) * 0.0009765625f;
        doodad.flags = Load<uint16_t>(doodads.bytes, at + 34);
    }

    tile->doodads = placedDoodads;

    std::span<BuildingPlacement> placedBuildings = Place<BuildingPlacement>(block, buildingsAt, buildingCount);

    for (size_t i = 0; i < buildingCount; i++) {
        const size_t at = i * PLACED_BUILDING_SIZE;
        BuildingPlacement& building = *new (&placedBuildings[i]) BuildingPlacement();
        building.name = nameOf(Load<uint32_t>(buildings.bytes, at), buildingNameAt.bytes, buildingNameCount, buildingNames.bytes, buildingNamesBase);
        building.uniqueId = Load<uint32_t>(buildings.bytes, at + 4);
        building.position = Load<C3Vector>(buildings.bytes, at + 8);
        building.rotation = Load<C3Vector>(buildings.bytes, at + 20);
        building.extents = Load<CAaBox>(buildings.bytes, at + 32);
        building.flags = Load<uint16_t>(buildings.bytes, at + 56);
        building.doodadSet = Load<uint16_t>(buildings.bytes, at + 58);
        building.nameSet = Load<uint16_t>(buildings.bytes, at + 60);
    }

    tile->buildings = placedBuildings;

    if (useFlightBounds) {
        tile->flightBounds = PlaceCopy<int16_t>(block, flightBoundsAt, TerrainTile::FLIGHT_BOUNDS_SIZE, flightBounds.bytes);
    }

    std::span<TerrainChunk> chunks = Place<TerrainChunk>(block, chunksAt, TERRAIN_CHUNKS_PER_TILE);
    std::span<float> heights = Place<float>(block, heightsAt, TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK);
    std::span<int8_t> normals = Place<int8_t>(block, normalsAt, TERRAIN_CHUNKS_PER_TILE * NORMALS_SIZE);
    std::span<CImVector> colors = Place<CImVector>(block, colorsAt, colorCount * TERRAIN_HEIGHTS_PER_CHUNK);
    std::span<uint8_t> shadows = Place<uint8_t>(block, shadowsAt, shadowBytes);
    std::span<uint8_t> weights = Place<uint8_t>(block, weightsAt, weightBytes);
    std::span<TerrainLayer> layers = Place<TerrainLayer>(block, layersAt, layerCount);
    std::span<uint32_t> refs = Place<uint32_t>(block, refsAt, refCount);
    std::span<TerrainLiquid> allLiquids = Place<TerrainLiquid>(block, liquidsAt, oldLiquidCount + liquidParts.size());
    std::span<TerrainSoundEmitter> emitters = Place<TerrainSoundEmitter>(block, emittersAt, emitterCount);
    std::span<float> liquidFloats = Place<float>(block, liquidFloatsAt, liquidSizes.floats);
    std::span<uint8_t> liquidBytes = Place<uint8_t>(block, liquidBytesAt, liquidSizes.bytes);
    std::span<uint16_t> liquidWords = Place<uint16_t>(block, liquidWordsAt, liquidSizes.words);

    uint32_t nextLayer = 0;
    uint32_t nextColors = 0;
    uint32_t nextShadows = 0;
    uint32_t nextWeights = 0;
    uint32_t nextRef = 0;
    uint32_t nextLiquid = 0;
    uint32_t nextEmitter = 0;
    size_t nextFloat = 0;
    size_t nextByte = 0;
    size_t nextWord = 0;

    for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
        const GroundParts& parts = ground[i];
        TerrainChunk& chunk = chunks[i];
        new (&chunk) TerrainChunk();
        const uint32_t flags = Load<uint32_t>(parts.header, 0x00);

        chunk.flags = flags & (TerrainChunk::F_SHADOWS | TerrainChunk::F_IMPASSABLE | TerrainChunk::F_WEIGHTS_COMPLETE);
        chunk.area = Load<uint32_t>(parts.header, 0x34);
        chunk.holes = WidenHoles(Load<uint16_t>(parts.header, 0x3C));
        memcpy(chunk.predominantLayer, parts.header.data() + 0x40, sizeof(chunk.predominantLayer));
        memcpy(&chunk.noGrass, parts.header.data() + 0x50, sizeof(chunk.noGrass));
        chunk.baseHeight = Load<float>(parts.header, 0x70);

        memcpy(heights.data() + static_cast<size_t>(i) * TERRAIN_HEIGHTS_PER_CHUNK, parts.heights.data(), TERRAIN_HEIGHTS_PER_CHUNK * sizeof(float));
        memcpy(normals.data() + static_cast<size_t>(i) * NORMALS_SIZE, parts.normals.data(), NORMALS_SIZE);

        if (parts.hasColors) {
            chunk.colors = nextColors;
            memcpy(static_cast<void*>(colors.data() + nextColors), parts.colors.data(), TERRAIN_HEIGHTS_PER_CHUNK * sizeof(CImVector));
            nextColors += TERRAIN_HEIGHTS_PER_CHUNK;
        }

        if (parts.hasShadows) {
            chunk.shadows = nextShadows;
            memcpy(shadows.data() + nextShadows, parts.shadows.data(), shadowSize);
            nextShadows += static_cast<uint32_t>(shadowSize);
        } else {
            // Shadows the ground promises and does not have are not drawn.
            if (notes && (chunk.flags & TerrainChunk::F_SHADOWS)) {
                notes->promisedAndMissing++;
            }

            chunk.flags &= ~static_cast<uint32_t>(TerrainChunk::F_SHADOWS);
        }

        if (!parts.weights.empty()) {
            memcpy(weights.data() + nextWeights, parts.weights.data(), parts.weights.size());
        }

        chunk.firstLayer = nextLayer;
        chunk.layerCount = parts.layerCount;

        for (uint32_t layer = 0; layer < parts.layerCount; layer++) {
            const size_t at = static_cast<size_t>(layer) * LAYER_SIZE;
            TerrainLayer& out = layers[nextLayer++];
            out.texture = Load<uint32_t>(parts.layers, at);
            out.flags = Load<uint32_t>(parts.layers, at + 4);
            out.weights = (out.flags & TerrainLayer::F_HAS_WEIGHTS) ? nextWeights + Load<uint32_t>(parts.layers, at + 8) : 0;
            out.effect = Load<uint32_t>(parts.layers, at + 12);
        }

        nextWeights += static_cast<uint32_t>(parts.weights.size());

        chunk.firstRef = nextRef;
        chunk.doodadCount = parts.doodadCount;
        chunk.buildingCount = parts.buildingCount;

        for (uint32_t ref = 0; ref < parts.doodadCount + parts.buildingCount; ref++) {
            const uint32_t placement = Load<uint32_t>(parts.refs, static_cast<size_t>(ref) * sizeof(uint32_t));

            if ((ref < parts.doodadCount ? placedDoodads[placement].name : placedBuildings[placement].name) == NO_NAME) {
                return Refuse(report, MCRF, "a placement without a name");
            }

            refs[nextRef++] = placement;
        }

        chunk.firstEmitter = nextEmitter;
        chunk.emitterCount = parts.emitterCount;

        if (parts.emitterCount) {
            memcpy(static_cast<void*>(emitters.data() + nextEmitter), parts.emitters.data(), parts.emitterCount * sizeof(TerrainSoundEmitter));
            nextEmitter += parts.emitterCount;
        }

        chunk.firstLiquid = nextLiquid;
        chunk.liquidCount = parts.oldLiquidCount + parts.liquidCount;
        uint32_t oldLiquid = 0;

        for (uint32_t kind = 0; kind < OLD_LIQUID_KINDS && parts.oldLiquidCount; kind++) {
            if (!(flags & (OLD_LIQUID_FIRST_FLAG << kind))) {
                continue;
            }

            const Bytes in = parts.oldLiquids.subspan(static_cast<size_t>(oldLiquid++) * OLD_LIQUID_SIZE, OLD_LIQUID_READ_SIZE);
            TerrainLiquid& liquid = allLiquids[nextLiquid++];
            new (&liquid) TerrainLiquid();
            liquid.type = static_cast<uint16_t>(kind + 1);
            liquid.oldKind = true;
            liquid.width = TERRAIN_CELLS_PER_SIDE;
            liquid.height = TERRAIN_CELLS_PER_SIDE;
            liquid.minLevel = Load<float>(in, 0);
            liquid.maxLevel = Load<float>(in, 4);

            // A vertex of the file is eight bytes: a depth, or two numbers of a texture, then a height. Which of the
            // two the first four are is known only with the tables, so both are kept.
            for (uint32_t vertex = 0; vertex < OLD_LIQUID_VERTICES; vertex++) {
                const size_t at = 8 + static_cast<size_t>(vertex) * 8;
                liquidBytes[nextByte + vertex] = Load<uint8_t>(in, at);
                liquidWords[nextWord + vertex * 2] = Load<uint16_t>(in, at);
                liquidWords[nextWord + vertex * 2 + 1] = Load<uint16_t>(in, at + 2);
                liquidFloats[nextFloat + vertex] = Load<float>(in, at + 4);
            }

            liquid.heights = liquidFloats.subspan(nextFloat, OLD_LIQUID_VERTICES);
            liquid.depths = liquidBytes.subspan(nextByte, OLD_LIQUID_VERTICES);
            liquid.coords = liquidWords.subspan(nextWord, OLD_LIQUID_VERTICES * 2);
            nextFloat += OLD_LIQUID_VERTICES;
            nextByte += OLD_LIQUID_VERTICES;
            nextWord += OLD_LIQUID_VERTICES * 2;

            memcpy(liquidBytes.data() + nextByte, in.data() + 8 + OLD_LIQUID_VERTICES * 8, OLD_LIQUID_CELLS);
            liquid.oldCells = liquidBytes.subspan(nextByte, OLD_LIQUID_CELLS);
            nextByte += OLD_LIQUID_CELLS;
        }

        for (uint32_t l = 0; l < parts.liquidCount; l++) {
            const LiquidParts& from = liquidParts[parts.liquidsAt + l];
            TerrainLiquid& liquid = allLiquids[nextLiquid++];
            new (&liquid) TerrainLiquid(from.liquid);
            const size_t vertices = liquid.VertexCount();

            if (from.hasHeights) {
                memcpy(liquidFloats.data() + nextFloat, liquids.bytes.data() + from.heightsAt, vertices * sizeof(float));
                liquid.heights = liquidFloats.subspan(nextFloat, vertices);
                nextFloat += vertices;
            }

            if (from.hasDepths) {
                memcpy(liquidBytes.data() + nextByte, liquids.bytes.data() + from.depthsAt, vertices);
                liquid.depths = liquidBytes.subspan(nextByte, vertices);
                nextByte += vertices;
            }

            if (from.hasCoords) {
                memcpy(liquidWords.data() + nextWord, liquids.bytes.data() + from.coordsAt, vertices * 2 * sizeof(uint16_t));
                liquid.coords = liquidWords.subspan(nextWord, vertices * 2);
                nextWord += vertices * 2;
            }
        }
    }

    tile->chunks = chunks;
    tile->heights = heights;
    tile->normals = normals;
    tile->colors = colors;
    tile->shadows = shadows;
    tile->weights = weights;
    tile->layers = layers;
    tile->refs = refs;
    tile->liquids = allLiquids;
    tile->emitters = emitters;
    return tile;
}

std::unique_ptr<TerrainTile> MakeEmptyTerrainTile() {
    Layout layout;
    const size_t chunksAt = AddList<TerrainChunk>(layout, TERRAIN_CHUNKS_PER_TILE);
    const size_t heightsAt = AddList<float>(layout, TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK);
    const size_t normalsAt = AddList<int8_t>(layout, TERRAIN_CHUNKS_PER_TILE * NORMALS_SIZE);
    const size_t namesAt = AddList<char>(layout, 1);

    auto tile = std::make_unique<TerrainTile>();
    tile->block = layout.Make();

    if (!tile->block.bytes) {
        return nullptr;
    }

    std::span<TerrainChunk> chunks = Place<TerrainChunk>(tile->block, chunksAt, TERRAIN_CHUNKS_PER_TILE);

    for (TerrainChunk& chunk : chunks) {
        new (&chunk) TerrainChunk();
        chunk.holes = TERRAIN_ALL_HOLES;
        chunk.noGrass = ~uint64_t(0);
    }

    tile->chunks = chunks;
    tile->heights = Place<float>(tile->block, heightsAt, TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK);
    tile->normals = Place<int8_t>(tile->block, normalsAt, TERRAIN_CHUNKS_PER_TILE * NORMALS_SIZE);
    tile->names = Place<char>(tile->block, namesAt, 1);
    return tile;
}

/** Fills a placement of a building from its 64 bytes of a file, but for its name. */
static void FillBuilding(BuildingPlacement& building, Bytes in) {
    building.uniqueId = Load<uint32_t>(in, 4);
    building.position = Load<C3Vector>(in, 8);
    building.rotation = Load<C3Vector>(in, 20);
    building.extents = Load<CAaBox>(in, 32);
    building.flags = Load<uint16_t>(in, 56);
    building.doodadSet = Load<uint16_t>(in, 58);
    building.nameSet = Load<uint16_t>(in, 60);
}

std::unique_ptr<TerrainMap> ReadTerrainMap(Bytes file, ReadReport& report) {
    report = ReadReport();
    Found version, header, tiles, buildingName, building;

    const bool whole = WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        switch (tag) {
            case MVER: version.Set(bytes, file.data()); break;
            case MPHD: header.Set(bytes, file.data()); break;
            case MAIN: tiles.Set(bytes, file.data()); break;
            case MWMO: buildingName.Set(bytes, file.data()); break;
            case MODF: building.Set(bytes, file.data()); break;

            default:
                if (!report.unknownChunk) {
                    report.unknownChunk = tag;
                }

                break;
        }
    });

    if (!whole) {
        return Refuse(report, 0, "a chunk that goes on past the end of the file");
    }

    if (!version.there || version.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(version.bytes, 0) != TERRAIN_FILE_VERSION) {
        return Refuse(report, MVER, "not a map of this version");
    }

    if (!header.there || header.bytes.size() < sizeof(uint32_t)) {
        return Refuse(report, MPHD, "no header");
    }

    if (!tiles.there || tiles.bytes.size() < TERRAIN_TILES_PER_MAP * 8) {
        return Refuse(report, MAIN, "a map without the list of its tiles");
    }

    auto map = std::make_unique<TerrainMap>();
    map->flags = Load<uint32_t>(header.bytes, 0);

    for (uint32_t i = 0; i < TERRAIN_TILES_PER_MAP; i++) {
        map->tiles[i] = (Load<uint32_t>(tiles.bytes, static_cast<size_t>(i) * 8) & 0x1) != 0;
    }

    if (map->flags & TerrainMap::F_GLOBAL_BUILDING) {
        if (!buildingName.there || buildingName.bytes.size() >= sizeof(map->globalBuildingName) || !EndsAfter(buildingName.bytes, 0)) {
            return Refuse(report, MWMO, "a map of one building without its name");
        }

        if (!building.there || building.bytes.size() < PLACED_BUILDING_SIZE) {
            return Refuse(report, MODF, "a map of one building without its place");
        }

        memcpy(map->globalBuildingName, buildingName.bytes.data(), buildingName.bytes.size());
        FillBuilding(map->globalBuilding, building.bytes);
    }

    return map;
}

std::unique_ptr<LowDetailTerrain> ReadLowDetailTerrain(Bytes file, ReadReport& report) {
    report = ReadReport();
    Found version, buildingNames, buildingNameAt, buildings, offsets;

    /// The heights of a tile, and the holes that follow them in the file when it has some.
    struct TileParts {
        size_t at = 0;
        Bytes heights;
        Bytes holes;
    };

    std::vector<TileParts> found;
    bool afterHeights = false;

    const bool whole = WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        const bool followsHeights = afterHeights;
        afterHeights = false;

        switch (tag) {
            case MVER: version.Set(bytes, file.data()); break;
            case MWMO: buildingNames.Set(bytes, file.data()); break;
            case MWID: buildingNameAt.Set(bytes, file.data()); break;
            case MODF: buildings.Set(bytes, file.data()); break;
            case MAOF: offsets.Set(bytes, file.data()); break;

            case MARE:
                found.push_back({ static_cast<size_t>(bytes.data() - file.data()) - CHUNK_HEADER_SIZE, bytes, {} });
                afterHeights = true;
                break;

            case MAHO:
                if (followsHeights) {
                    found.back().holes = bytes;
                }

                break;

            default:
                if (!report.unknownChunk) {
                    report.unknownChunk = tag;
                }

                break;
        }
    });

    if (!whole) {
        return Refuse(report, 0, "a chunk that goes on past the end of the file");
    }

    if (!version.there || version.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(version.bytes, 0) != TERRAIN_FILE_VERSION) {
        return Refuse(report, MVER, "not the low detail of this version");
    }

    if (!offsets.there || offsets.bytes.size() < TERRAIN_TILES_PER_MAP * sizeof(uint32_t)) {
        return Refuse(report, MAOF, "low detail without the list of its tiles");
    }

    // The buildings are read only when their names come before the list of the tiles, as they always did.
    const bool hasBuildings = buildingNames.there && buildingNames.at < offsets.at;

    if (hasBuildings && (!buildingNameAt.there || !buildings.there)) {
        return Refuse(report, MWMO, "buildings without their places");
    }

    const size_t buildingCount = hasBuildings ? buildings.bytes.size() / LOW_DETAIL_BUILDING_SIZE : 0;
    const size_t namesSize = (hasBuildings ? buildingNames.bytes.size() : 0) + 1;

    for (const TileParts& tile : found) {
        if (tile.heights.size() < LowDetailTerrain::HEIGHTS_PER_TILE * sizeof(int16_t)) {
            return Refuse(report, MARE, "a tile without all its heights");
        }

        if (tile.holes.data() && tile.holes.size() < LowDetailTerrain::HOLE_ROWS * sizeof(uint16_t)) {
            return Refuse(report, MAHO, "a tile without all its holes");
        }
    }

    std::vector<uint16_t> tileOf(TERRAIN_TILES_PER_MAP, LowDetailTerrain::NONE);
    std::vector<uint32_t> used;

    for (uint32_t i = 0; i < TERRAIN_TILES_PER_MAP; i++) {
        const uint32_t at = Load<uint32_t>(offsets.bytes, static_cast<size_t>(i) * sizeof(uint32_t));

        if (!at) {
            continue;
        }

        // The tiles are in the file in the order of their places: the search starts where the last one ended.
        size_t which = found.size();

        for (size_t f = 0; f < found.size(); f++) {
            const size_t candidate = (used.size() + f) % found.size();

            if (found[candidate].at == at) {
                which = candidate;
                break;
            }
        }

        if (which == found.size()) {
            return Refuse(report, MAOF, "a tile where the file has no heights");
        }

        tileOf[i] = static_cast<uint16_t>(used.size());
        used.push_back(static_cast<uint32_t>(which));
    }

    Layout layout;
    const size_t buildingsAt = AddList<BuildingPlacement>(layout, buildingCount);
    const size_t tilesAt = AddList<uint16_t>(layout, TERRAIN_TILES_PER_MAP);
    const size_t heightsAt = AddList<int16_t>(layout, used.size() * LowDetailTerrain::HEIGHTS_PER_TILE);
    const size_t holesAt = AddList<uint16_t>(layout, used.size() * LowDetailTerrain::HOLE_ROWS);
    const size_t hasHolesAt = AddList<uint8_t>(layout, used.size());
    const size_t namesAt = AddList<char>(layout, namesSize);

    auto terrain = std::make_unique<LowDetailTerrain>();
    terrain->block = layout.Make();

    if (!terrain->block.bytes) {
        return Refuse(report, 0, "no memory for the low detail");
    }

    const BuildingBlock& block = terrain->block;
    std::span<uint16_t> tiles = Place<uint16_t>(block, tilesAt, TERRAIN_TILES_PER_MAP);
    std::span<int16_t> heights = Place<int16_t>(block, heightsAt, used.size() * LowDetailTerrain::HEIGHTS_PER_TILE);
    std::span<uint16_t> holes = Place<uint16_t>(block, holesAt, used.size() * LowDetailTerrain::HOLE_ROWS);
    std::span<uint8_t> hasHoles = Place<uint8_t>(block, hasHolesAt, used.size());
    std::span<char> names = Place<char>(block, namesAt, namesSize);
    memcpy(tiles.data(), tileOf.data(), TERRAIN_TILES_PER_MAP * sizeof(uint16_t));

    for (size_t i = 0; i < used.size(); i++) {
        const TileParts& from = found[used[i]];
        memcpy(heights.data() + i * LowDetailTerrain::HEIGHTS_PER_TILE, from.heights.data(), LowDetailTerrain::HEIGHTS_PER_TILE * sizeof(int16_t));

        if (from.holes.data()) {
            memcpy(holes.data() + i * LowDetailTerrain::HOLE_ROWS, from.holes.data(), LowDetailTerrain::HOLE_ROWS * sizeof(uint16_t));
            hasHoles[i] = 1;
        }
    }

    std::span<BuildingPlacement> placed = Place<BuildingPlacement>(block, buildingsAt, buildingCount);

    if (hasBuildings) {
        memcpy(names.data(), buildingNames.bytes.data(), buildingNames.bytes.size());
        const size_t nameCount = buildingNameAt.bytes.size() / sizeof(uint32_t);

        for (size_t i = 0; i < buildingCount; i++) {
            const Bytes in = buildings.bytes.subspan(i * LOW_DETAIL_BUILDING_SIZE, LOW_DETAIL_BUILDING_SIZE);
            const uint32_t nameId = Load<uint32_t>(in, 0);
            new (&placed[i]) BuildingPlacement();

            if (nameId >= nameCount) {
                return Refuse(report, MODF, "a building without a name");
            }

            placed[i].name = Load<uint32_t>(buildingNameAt.bytes, static_cast<size_t>(nameId) * sizeof(uint32_t));

            if (!EndsAfter(buildingNames.bytes, placed[i].name)) {
                return Refuse(report, MODF, "a building without a name");
            }

            FillBuilding(placed[i], in);
        }
    }

    terrain->tiles = tiles;
    terrain->heights = heights;
    terrain->holes = holes;
    terrain->hasHoles = hasHoles;
    terrain->buildings = placed;
    terrain->names = names;
    return terrain;
}
