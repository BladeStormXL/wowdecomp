#include "tools/render-bench/Terrain.h"
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/terrain/TerrainRead.h"
#include "tools/render-bench/Startup.h"

// See Terrain.h.

namespace {

enum class Kind : uint8_t {
    Tile,
    Map,
    LowDetail,
};

struct File {
    std::unique_ptr<std::byte[]> bytes;
    size_t size = 0;

    Bytes All() const {
        return { bytes.get(), size };
    }
};

bool ReadFile(const std::string& name, File& out) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    out.size = SFileGetFileSize(file, nullptr);
    out.bytes = std::make_unique<std::byte[]>(out.size ? out.size : 1);
    const bool read = !out.size || SFileReadFile(file, out.bytes.get(), static_cast<uint32_t>(out.size), nullptr, nullptr, 0);
    SFileCloseFile(file);
    return read;
}

std::string TagText(uint32_t tag) {
    if (!tag) {
        return "file";
    }

    return { static_cast<char>(tag >> 24), static_cast<char>(tag >> 16), static_cast<char>(tag >> 8), static_cast<char>(tag) };
}

std::string Lower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }

    return text;
}

class Random {
    public:
    uint32_t Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    uint32_t Below(size_t bound) {
        return bound ? this->Next() % static_cast<uint32_t>(bound) : 0;
    }

    private:
    uint64_t m_state = 0x2545F4914F6CDD1Dull;
};

/** Bytes that end where a page nobody may read starts: a read past their end stops the program at once. */
class GuardedBytes {
    public:
    explicit GuardedBytes(size_t size) : size(size) {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const size_t page = info.dwPageSize;
        const size_t pages = (size + page - 1) / page;
        m_base = static_cast<std::byte*>(VirtualAlloc(nullptr, (pages + 1) * page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        VirtualProtect(m_base + pages * page, page, PAGE_NOACCESS, &old);
        bytes = m_base + pages * page - size;
    }

    ~GuardedBytes() {
        VirtualFree(m_base, 0, MEM_RELEASE);
    }

    GuardedBytes(const GuardedBytes&) = delete;
    GuardedBytes& operator=(const GuardedBytes&) = delete;

    Bytes All() const {
        return { bytes, size };
    }

    std::byte* bytes;
    size_t size;

    private:
    std::byte* m_base;
};

struct ChunkPlace {
    /// Where its size is written, and where the size of the chunk it lies in is written; 0 for none.
    size_t sizeAt;
    size_t outerSizeAt;
    uint32_t size;
};

/**
 * The file with one chunk made shorter, or longer by bytes of its own, and the size of the chunk around it kept
 * right: the lists of the file then disagree on their lengths, in a file that is still well formed.
 *
 * @return    empty when the file has no chunk to change
 */
std::vector<std::byte> Resize(Bytes file, Random& random) {
    std::vector<ChunkPlace> places;
    const std::byte* const start = file.data();
    constexpr uint32_t GROUND = ChunkTag("MCNK");
    constexpr size_t GROUND_HEADER_SIZE = 128;

    WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        const size_t sizeAt = static_cast<size_t>(bytes.data() - start) - sizeof(uint32_t);
        places.push_back({ sizeAt, 0, static_cast<uint32_t>(bytes.size()) });

        if (tag == GROUND && bytes.size() >= GROUND_HEADER_SIZE) {
            // The sizes inside a ground are not all what their chunks take: a walk that trusts them goes wrong
            // early, which makes one more kind of damage.
            WalkChunks(bytes.subspan(GROUND_HEADER_SIZE), [&](uint32_t, Bytes inner) {
                places.push_back({ static_cast<size_t>(inner.data() - start) - sizeof(uint32_t), sizeAt, static_cast<uint32_t>(inner.size()) });
            });
        }
    });

    if (places.empty()) {
        return {};
    }

    const ChunkPlace place = places[random.Below(places.size())];
    const uint32_t step = 1 + random.Below(random.Below(2) ? 8 : 512);
    const bool grow = random.Below(4) == 0;
    const uint32_t change = grow ? step : std::min(step, place.size);
    const size_t end = place.sizeAt + sizeof(uint32_t) + place.size;
    std::vector<std::byte> out(file.begin(), file.begin() + static_cast<ptrdiff_t>(end));

    if (grow) {
        for (uint32_t i = 0; i < change; i++) {
            out.push_back(place.size ? file[end - 1 - (i % place.size)] : std::byte(0));
        }
    } else {
        out.resize(out.size() - change);
    }

    out.insert(out.end(), file.begin() + static_cast<ptrdiff_t>(end), file.end());

    const auto addToSize = [&](size_t at) {
        uint32_t size;
        memcpy(&size, out.data() + at, sizeof(size));
        size = grow ? size + change : size - change;
        memcpy(out.data() + at, &size, sizeof(size));
    };
    addToSize(place.sizeAt);

    if (place.outerSizeAt) {
        addToSize(place.outerSizeAt);
    }

    return out;
}

/** A copy of a file with one kind of damage, in a block that ends exactly where it ends. */
std::unique_ptr<GuardedBytes> Damage(const File& file, Random& random) {
    size_t size = file.size;
    std::vector<std::byte> resized;
    const std::byte* source = file.bytes.get();

    switch (random.Below(5)) {
        case 0: // cut short
            size = random.Below(file.size + 1);
            break;

        case 1:
        case 2: // a chunk of another length
            resized = Resize(file.All(), random);

            if (!resized.empty()) {
                source = resized.data();
                size = resized.size();
            }

            break;

        default:
            break;
    }

    auto guarded = std::make_unique<GuardedBytes>(size);
    GuardedBytes& copy = *guarded;
    memcpy(copy.bytes, source, copy.size);

    // A chunk of another length is damage enough half of the time.
    if ((!resized.empty() && random.Below(2)) || copy.size < 4) {
        return guarded;
    }

    const uint32_t kind = random.Below(5);
    const uint32_t count = 1 + random.Below(kind == 0 ? 16 : 4);

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = random.Below(copy.size - 3);
        uint32_t word;

        switch (kind) {
            case 0: // any byte
                copy.bytes[at] = static_cast<std::byte>(random.Next());
                break;

            case 1: // a count or an offset far too large
                word = 0xFFFFFFFF - random.Below(4);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            case 4: // a small number anywhere, where the lists that name other things are
                word = random.Below(random.Below(2) ? 0x10000 : 0x200);
                memcpy(copy.bytes + (at & ~size_t(1)), &word, 2);
                break;

            case 2: // a count or an offset a little too large
                memcpy(&word, copy.bytes + (at & ~size_t(3)), sizeof(word));
                word += 1 + random.Below(64);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            default: // a small number in the first bytes, where the headers are
                word = random.Below(0x10000);
                memcpy(copy.bytes + (random.Below(std::min<size_t>(copy.size - 3, 256)) & ~size_t(1)), &word, 2);
                break;
        }
    }

    return guarded;
}

/** Prints what a reader accepted and should not have; the check then fails. */
bool Fault(const char* what) {
    printf("fault: accepted with %s\n", what);
    return false;
}

/** What the tiles of the archives hold, summed. */
struct Sums {
    uint64_t layers = 0;
    uint64_t weightedLayers = 0;
    uint64_t packedLayers = 0;
    uint64_t chunksWithHoles = 0;
    uint64_t holeCells = 0;
    uint64_t chunksWithColors = 0;
    uint64_t chunksWithShadows = 0;
    uint64_t doodads = 0;
    uint64_t buildings = 0;
    uint64_t refs = 0;
    uint64_t liquids = 0;
    uint64_t emitters = 0;
    uint64_t textures = 0;
    uint64_t flightBounds = 0;
    uint64_t mostLiquids = 0;
    uint64_t mostLiquidsOfTile = 0;
    uint64_t cellsWithoutLayer = 0;
    uint64_t groundWithoutLayer = 0;
    uint64_t chunksWithoutLayer = 0;
    uint64_t chunksOverDrawnLayers = 0;
    uint64_t mostLayers = 0;
    uint64_t texturesByNumber = 0;
    uint64_t texturesWithHeight = 0;
    uint64_t texturesWithScale = 0;
    uint64_t tilesWithHeight = 0;
    uint64_t doodadsByNumber = 0;
    uint64_t buildingsByNumber = 0;
    uint64_t buildingsScaled = 0;
    uint64_t liquidsByObject = 0;
    uint64_t liquidsOfKind[5] = {};
    std::map<uint32_t, uint64_t> liquidTypes;
    uint64_t checksum = 0;
};

/** Whether a text of the tile is closed inside it. */
bool NameEnds(const TerrainTile& tile, uint32_t at) {
    for (size_t i = at; i < tile.names.size(); i++) {
        if (!tile.names[i]) {
            return true;
        }
    }

    return false;
}

/**
 * Walks the weights of a layer as the drawing does, a row after the other, and adds what it reads to a sum.
 *
 * @return    false when a row would be read past the end of the weights of the tile
 */
bool WalkWeights(const TerrainTile& tile, const TerrainLayer& layer, bool big, uint64_t& sum) {
    const uint32_t side = 64u >> tile.weightsShift;
    std::span<const uint8_t> in = tile.weights;

    if (layer.weights > in.size()) {
        return false;
    }

    in = in.subspan(layer.weights);

    for (uint32_t row = 0; row < side; row++) {
        if (!big || !(layer.flags & TerrainLayer::F_WEIGHTS_PACKED)) {
            const size_t rowSize = big ? side : side >> 1;

            if (in.size() < rowSize) {
                return false;
            }

            for (size_t i = 0; i < rowSize; i++) {
                sum += in[i];
            }

            in = in.subspan(rowSize);
            continue;
        }

        uint32_t out = 0;

        while (out < side) {
            if (in.empty()) {
                return false;
            }

            const uint8_t head = in[0];
            const uint32_t run = head & 0x7F;
            const size_t taken = (head & 0x80) ? 1 : run;

            if (in.size() - 1 < taken) {
                return false;
            }

            for (size_t i = 0; i < taken; i++) {
                sum += in[1 + i];
            }

            in = in.subspan(1 + taken);
            out += run;
        }
    }

    return true;
}

/** Follows every number of a tile that names something else, and reads every list to its end. */
bool Use(const TerrainTile& tile, bool bigWeights, Sums& sums) {
    if (tile.chunks.size() != TERRAIN_CHUNKS_PER_TILE || tile.heights.size() != TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK || tile.normals.size() != tile.heights.size() * 3) {
        return Fault("a tile without all its chunks");
    }

    if (tile.names.empty() || tile.names.back() || tile.weightsShift > 3) {
        return Fault("names that are not closed");
    }

    if (!tile.flightBounds.empty() && tile.flightBounds.size() != TerrainTile::FLIGHT_BOUNDS_SIZE) {
        return Fault("flying bounds of another size");
    }

    bool height = false;

    for (const TerrainTexture& texture : tile.textures) {
        if (!texture.file && !NameEnds(tile, texture.name)) {
            return Fault("a texture without a name");
        }

        const bool withHeight = texture.heightScale != 0.0f || texture.heightOffset != 1.0f;
        height = height || withHeight;
        sums.texturesByNumber += texture.file != 0;
        sums.texturesWithHeight += withHeight;
        sums.texturesWithScale += texture.scale != 1.0f;
    }

    sums.tilesWithHeight += height;

    for (const DoodadPlacement& doodad : tile.doodads) {
        sums.doodadsByNumber += doodad.file != 0;
    }

    for (const BuildingPlacement& building : tile.buildings) {
        sums.buildingsByNumber += building.file != 0;
        sums.buildingsScaled += building.scale != 1.0f;
    }

    if (tile.predominantLayerHigh.size() % TERRAIN_CELLS_PER_SIDE) {
        return Fault("main layers of another length");
    }

    uint64_t sum = 0;

    for (const float height : tile.heights) {
        uint32_t bits;
        memcpy(&bits, &height, sizeof(bits));
        sum += bits;
    }

    for (const int8_t normal : tile.normals) {
        sum += static_cast<uint8_t>(normal);
    }

    for (const int16_t bound : tile.flightBounds) {
        sum += static_cast<uint16_t>(bound);
    }

    const uint32_t side = 64u >> tile.weightsShift;
    sums.mostLiquidsOfTile = std::max<uint64_t>(sums.mostLiquidsOfTile, tile.liquids.size());

    for (const TerrainChunk& chunk : tile.chunks) {
        if (static_cast<uint64_t>(chunk.firstLayer) + chunk.layerCount > tile.layers.size() || static_cast<uint64_t>(chunk.firstDrawnLayer) + chunk.drawnLayerCount > tile.layers.size()
            || chunk.drawnLayerCount > TerrainChunk::MAX_LAYERS || chunk.drawnLayerCount > chunk.layerCount) {
            return Fault("layers past the end of the list");
        }

        if (chunk.predominantLayerHigh != TerrainChunk::NONE && static_cast<uint64_t>(chunk.predominantLayerHigh) + TERRAIN_CELLS_PER_SIDE > tile.predominantLayerHigh.size()) {
            return Fault("main layers past the end of the list");
        }

        sums.chunksOverDrawnLayers += chunk.layerCount > chunk.drawnLayerCount;
        sums.mostLayers = std::max<uint64_t>(sums.mostLayers, chunk.layerCount);

        for (const TerrainLayer& layer : tile.DrawnLayers(chunk)) {
            if (layer.texture >= tile.textures.size() || ((layer.flags & TerrainLayer::F_HAS_WEIGHTS) && layer.weights > tile.weights.size())) {
                return Fault("a drawn layer with a texture or weights the tile does not have");
            }
        }

        for (const TerrainLayer& layer : tile.Layers(chunk)) {
            if (layer.texture >= tile.textures.size()) {
                return Fault("a layer with a texture the tile does not have");
            }

            if ((layer.flags & TerrainLayer::F_HAS_WEIGHTS) && !WalkWeights(tile, layer, bigWeights, sum)) {
                return Fault("weights past the end of the list");
            }

            sums.weightedLayers += (layer.flags & TerrainLayer::F_HAS_WEIGHTS) != 0;
            sums.packedLayers += (layer.flags & TerrainLayer::F_HAS_WEIGHTS) && (layer.flags & TerrainLayer::F_WEIGHTS_PACKED);
            sum += layer.effect + layer.flags;
        }

        uint32_t withoutLayer = 0;

        for (uint32_t row = 0; row < TERRAIN_CELLS_PER_SIDE; row++) {
            for (uint32_t column = 0; column < TERRAIN_CELLS_PER_SIDE; column++) {
                if (!tile.PredominantLayer(chunk, column, row)) {
                    withoutLayer++;
                    sums.groundWithoutLayer += !TerrainIsHole(chunk.holes, column, row);
                }
            }
        }

        sums.cellsWithoutLayer += withoutLayer;
        sums.chunksWithoutLayer += withoutLayer != 0;

        if (chunk.colors != TerrainChunk::NONE) {
            if (static_cast<uint64_t>(chunk.colors) + TERRAIN_HEIGHTS_PER_CHUNK > tile.colors.size()) {
                return Fault("colours past the end of the list");
            }

            for (uint32_t i = 0; i < TERRAIN_HEIGHTS_PER_CHUNK; i++) {
                const CImVector& color = tile.colors[chunk.colors + i];
                sum += static_cast<uint32_t>(color.b) | static_cast<uint32_t>(color.g) << 8 | static_cast<uint32_t>(color.r) << 16 | static_cast<uint32_t>(color.a) << 24;
            }
        }

        if (chunk.shadows != TerrainChunk::NONE) {
            const size_t size = static_cast<size_t>(side) * (side >> 3);

            if (static_cast<uint64_t>(chunk.shadows) + size > tile.shadows.size()) {
                return Fault("baked shadows past the end of the list");
            }

            for (size_t i = 0; i < size; i++) {
                sum += tile.shadows[chunk.shadows + i];
            }
        } else if (chunk.flags & TerrainChunk::F_SHADOWS) {
            return Fault("baked shadows to draw and none held");
        }

        if (static_cast<uint64_t>(chunk.firstRef) + chunk.doodadCount + chunk.buildingCount > tile.refs.size()) {
            return Fault("placements past the end of the list");
        }

        for (uint32_t i = 0; i < chunk.doodadCount + chunk.buildingCount; i++) {
            const uint32_t ref = tile.refs[chunk.firstRef + i];
            const bool doodad = i < chunk.doodadCount;

            if (ref >= (doodad ? tile.doodads.size() : tile.buildings.size()) || (!(doodad ? tile.doodads[ref].file : tile.buildings[ref].file) && !NameEnds(tile, doodad ? tile.doodads[ref].name : tile.buildings[ref].name))) {
                return Fault("a placement the tile does not have, or without a name");
            }
        }

        if (static_cast<uint64_t>(chunk.firstLiquid) + chunk.liquidCount > tile.liquids.size() || static_cast<uint64_t>(chunk.firstEmitter) + chunk.emitterCount > tile.emitters.size()) {
            return Fault("liquids or sounds past the end of the list");
        }

        sums.mostLiquids = std::max<uint64_t>(sums.mostLiquids, chunk.liquidCount);

        for (uint32_t i = 0; i < chunk.liquidCount; i++) {
            const TerrainLiquid& liquid = tile.liquids[chunk.firstLiquid + i];
            const uint32_t vertices = liquid.VertexCount();

            if (liquid.x + liquid.width > TERRAIN_CELLS_PER_SIDE || liquid.y + liquid.height > TERRAIN_CELLS_PER_SIDE) {
                return Fault("a liquid wider than its chunk");
            }

            // What the client reads of a vertex depends on its kind; an old liquid may be of any.
            const bool all = liquid.oldKind || (liquid.object && liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_COORDS_DEPTH);
            const bool heights = all || liquid.vertexKind <= TerrainLiquid::KIND_HEIGHT_COORDS;
            const bool depths = all || liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_DEPTH;
            const bool coords = all || liquid.vertexKind == TerrainLiquid::KIND_HEIGHT_COORDS;
            sums.liquidsByObject += liquid.object != 0;
            sums.liquidsOfKind[liquid.vertexKind < 4 ? liquid.vertexKind : 4] += liquid.object != 0;
            sums.liquidTypes[liquid.type] += liquid.object != 0;

            if ((heights && liquid.heights.size() != vertices) || (depths && liquid.depths.size() != vertices) || (coords && liquid.coords.size() != vertices * 2)) {
                return Fault("a liquid without all its vertices");
            }

            if (!liquid.depths.empty() && liquid.depths.size() != vertices) {
                return Fault("a liquid with depths of another length");
            }

            if (liquid.oldKind ? liquid.oldCells.size() != 64 || liquid.type < 1 || liquid.type > 4 : !liquid.oldCells.empty()) {
                return Fault("an old liquid without its cells");
            }

            for (const float height : liquid.heights) {
                uint32_t bits;
                memcpy(&bits, &height, sizeof(bits));
                sum += bits;
            }

            for (const uint8_t depth : liquid.depths) {
                sum += depth;
            }

            for (const uint16_t coord : liquid.coords) {
                sum += coord;
            }

            for (const uint8_t cell : liquid.oldCells) {
                sum += cell;
            }

            sum += liquid.cells + liquid.type + liquid.object;
        }

        for (uint32_t i = 0; i < chunk.emitterCount; i++) {
            sum += tile.emitters[chunk.firstEmitter + i].sound;
        }

        uint32_t holes = 0;

        for (uint32_t row = 0; row < TERRAIN_CELLS_PER_SIDE; row++) {
            for (uint32_t column = 0; column < TERRAIN_CELLS_PER_SIDE; column++) {
                holes += TerrainIsHole(chunk.holes, column, row);
            }
        }

        sums.holeCells += holes;
        sums.chunksWithHoles += holes != 0;
        sums.chunksWithColors += chunk.colors != TerrainChunk::NONE;
        sums.chunksWithShadows += chunk.shadows != TerrainChunk::NONE;
        sum += chunk.area + chunk.flags + chunk.noGrass + chunk.predominantLayer[0];
    }

    sums.layers += tile.layers.size();
    sums.doodads += tile.doodads.size();
    sums.buildings += tile.buildings.size();
    sums.refs += tile.refs.size();
    sums.liquids += tile.liquids.size();
    sums.emitters += tile.emitters.size();
    sums.textures += tile.textures.size();
    sums.flightBounds += !tile.flightBounds.empty();
    sums.checksum += sum;
    return true;
}

bool Use(const LowDetailTerrain& terrain, uint64_t& tilesHeld) {
    if (terrain.tiles.size() != TERRAIN_TILES_PER_MAP || terrain.names.empty() || terrain.names.back()) {
        return Fault("low detail without the list of its tiles");
    }

    const size_t count = terrain.hasHoles.size();

    if (terrain.heights.size() != count * LowDetailTerrain::HEIGHTS_PER_TILE || terrain.holes.size() != count * LowDetailTerrain::HOLE_ROWS) {
        return Fault("low detail with lists of other lengths");
    }

    for (const uint16_t tile : terrain.tiles) {
        if (tile != LowDetailTerrain::NONE && tile >= count) {
            return Fault("a tile of the low detail past the end of the list");
        }
    }

    for (const BuildingPlacement& building : terrain.buildings) {
        if (building.name >= terrain.names.size()) {
            return Fault("a building of the low detail without a name");
        }
    }

    tilesHeld += count;
    return true;
}

struct Sample {
    File file;
    Kind kind = Kind::Tile;
    TerrainMapFacts facts;
    /// The other files of a tile of the newer kind: its textures, its placements, what is seen from far.
    File others[3];
    bool modern = false;
};

/** The name of one of the other files of a tile of the newer kind, from the name of its root. */
std::string PartName(const std::string& root, const char* part) {
    return root.substr(0, root.size() - 4) + part + ".adt";
}

bool IsMapPartName(const std::string& lower) {
    for (const char* part : { "_lgt.wdt", "_occ.wdt", "_fogs.wdt", "_mpv.wdt", "_preload.wdt" }) {
        const size_t length = strlen(part);

        if (lower.size() >= length && !lower.compare(lower.size() - length, length, part)) {
            return true;
        }
    }

    return false;
}

bool IsPartName(const std::string& lower) {
    for (const char* part : { "_tex0.adt", "_tex1.adt", "_obj0.adt", "_obj1.adt", "_lod.adt" }) {
        const size_t length = strlen(part);

        if (lower.size() >= length && !lower.compare(lower.size() - length, length, part)) {
            return true;
        }
    }

    return false;
}

} // namespace

bool TerrainCheck(uint32_t damagedSeconds) {
    std::vector<std::string> mapNames;
    std::vector<std::string> tileNames;
    std::vector<std::string> lowNames;
    StartupListFiles(".wdt", mapNames);
    StartupListFiles(".adt", tileNames);
    StartupListFiles(".wdl", lowNames);

    std::map<std::string, TerrainMapFacts> factsOfFolder;
    std::map<std::string, uint32_t> unknown;
    std::vector<Sample> samples;
    uint64_t sampleBytes = 0;
    size_t filesTaken = 0;
    uint32_t faults = 0;

    const auto keep = [&](File& file, Kind kind, const TerrainMapFacts& facts) {
        // Every seventh file is kept for the damaged copies, up to a few hundred megabytes.
        if (damagedSeconds && filesTaken++ % 7 == 0 && sampleBytes + file.size <= 300u * 1024 * 1024) {
            sampleBytes += file.size;
            samples.push_back({ std::move(file), kind, facts });
        }
    };

    std::map<std::string, uint32_t> unread;

    const auto note = [&](const ReadReport& report) {
        if (report.unknownChunk) {
            unknown[TagText(report.unknownChunk)]++;
        }

        if (report.unreadChunk) {
            unread[TagText(report.unreadChunk)]++;
        }
    };

    const auto refused = [](const char* kind, const std::string& name, const ReadReport& report) {
        printf("%s refused: %s: %s, in %s\n", kind, name.c_str(), report.reason, TagText(report.chunk).c_str());
    };

    uint32_t mapsRead = 0, mapsRefused = 0, mapsBig = 0, mapsColored = 0, mapsOneBuilding = 0, mapsByNumber = 0, mapsByHeight = 0;
    uint64_t tilesNamed = 0;

    for (const std::string& name : mapNames) {
        File file;
        ReadReport report;

        // The other files of a newer map are not maps: its lights, its fogs and the like.
        if (IsMapPartName(Lower(name)) || !ReadFile(name, file)) {
            continue;
        }

        const std::unique_ptr<TerrainMap> map = ReadTerrainMap(file.All(), report);
        note(report);

        if (!map) {
            mapsRefused++;
            refused("map", name, report);
            continue;
        }

        mapsRead++;
        mapsBig += map->BigWeights();
        mapsColored += (map->flags & TerrainMap::F_VERTEX_COLORS) != 0;
        mapsOneBuilding += (map->flags & TerrainMap::F_GLOBAL_BUILDING) != 0;
        mapsByNumber += map->filesByNumber;
        mapsByHeight += (map->flags & TerrainMap::F_BLEND_BY_HEIGHT) != 0;

        for (const bool tile : map->tiles) {
            tilesNamed += tile;
        }

        const std::string lower = Lower(name);
        factsOfFolder[lower.substr(0, lower.rfind('\\'))] = TerrainMapFacts(*map);
        keep(file, Kind::Map, TerrainMapFacts());
    }

    printf("maps: %u read, %u refused; %u with a byte a weight, %u with vertex colours, %u of one building; %llu tiles named\n", mapsRead, mapsRefused, mapsBig, mapsColored, mapsOneBuilding,
        static_cast<unsigned long long>(tilesNamed));
    printf("maps of the newer kind: %u that name their files by number, %u that blend by height\n", mapsByNumber, mapsByHeight);

    uint32_t lowRead = 0, lowRefused = 0;
    uint64_t lowTiles = 0, lowBuildings = 0;

    for (const std::string& name : lowNames) {
        File file;
        ReadReport report;

        if (!ReadFile(name, file)) {
            continue;
        }

        const std::unique_ptr<LowDetailTerrain> terrain = ReadLowDetailTerrain(file.All(), report);
        note(report);

        if (!terrain) {
            lowRefused++;
            refused("low detail", name, report);
            continue;
        }

        lowRead++;
        lowBuildings += terrain->buildings.size();
        faults += !Use(*terrain, lowTiles);
        keep(file, Kind::LowDetail, TerrainMapFacts());
    }

    printf("low detail: %u read, %u refused; %llu tiles, %llu buildings\n", lowRead, lowRefused, static_cast<unsigned long long>(lowTiles), static_cast<unsigned long long>(lowBuildings));

    uint32_t tilesRead = 0, tilesRefused = 0, tilesWithoutMap = 0, tilesModern = 0, tilesWithoutFar = 0;
    uint64_t fileBytes = 0, heldBytes = 0;
    TerrainReadNotes notes;
    Sums sums;

    for (const std::string& name : tileNames) {
        File file;
        ReadReport report;

        if (!ReadFile(name, file)) {
            continue;
        }

        const std::string lower = Lower(name);

        // The other files of a tile are read with its root.
        if (IsPartName(lower)) {
            continue;
        }

        const auto facts = factsOfFolder.find(lower.substr(0, lower.rfind('\\')));

        if (facts == factsOfFolder.end()) {
            // A tile no map names is never loaded: it is read as the tile of a map with half bytes for weights.
            tilesWithoutMap++;
        }

        const TerrainMapFacts map = facts == factsOfFolder.end() ? TerrainMapFacts() : facts->second;
        const bool modern = IsModernTerrainRoot(file.All());
        File others[3];
        std::unique_ptr<TerrainTile> tile;

        if (modern) {
            static const char* const PARTS[3] = { "_tex0", "_obj0", "_obj1" };

            for (uint32_t part = 0; part < 3; part++) {
                if (!ReadFile(PartName(name, PARTS[part]), others[part])) {
                    others[part] = File();
                }
            }

            tilesModern++;
            tilesWithoutFar += !others[2].size;
            fileBytes += others[0].size + others[1].size + others[2].size;
            tile = ReadModernTerrainTile({ file.All(), others[0].All(), others[1].All(), others[2].All() }, map, report, &notes);
        } else {
            tile = ReadTerrainTile(file.All(), map, report, &notes);
        }

        note(report);

        if (!tile) {
            tilesRefused++;
            refused("tile", name, report);
            continue;
        }

        tilesRead++;
        fileBytes += file.size;
        heldBytes += tile->block.size;
        faults += !Use(*tile, map.bigWeights, sums);

        if (modern) {
            if (damagedSeconds && filesTaken++ % 7 == 0 && sampleBytes + file.size + others[0].size + others[1].size + others[2].size <= 300u * 1024 * 1024) {
                sampleBytes += file.size + others[0].size + others[1].size + others[2].size;
                samples.push_back({ std::move(file), Kind::Tile, map, { std::move(others[0]), std::move(others[1]), std::move(others[2]) }, true });
            }
        } else {
            keep(file, Kind::Tile, map);
        }
    }

    const auto count = [](uint64_t value) { return static_cast<unsigned long long>(value); };
    printf("tiles: %u read, %u refused, %u in a folder without a map; %llu MB of files held in %llu MB\n", tilesRead, tilesRefused, tilesWithoutMap, count(fileBytes >> 20), count(heldBytes >> 20));
    printf("ground: %llu chunks, %llu with holes (%llu cells), %llu with colours, %llu with baked shadows\n", count(static_cast<uint64_t>(tilesRead) * TERRAIN_CHUNKS_PER_TILE), count(sums.chunksWithHoles),
        count(sums.holeCells), count(sums.chunksWithColors), count(sums.chunksWithShadows));
    printf("layers: %llu, %llu with weights, %llu of them packed; %llu textures\n", count(sums.layers), count(sums.weightedLayers), count(sums.packedLayers), count(sums.textures));
    printf("placements: %llu models, %llu buildings, %llu named by the chunks; %llu sounds; %llu tiles with flying bounds\n", count(sums.doodads), count(sums.buildings), count(sums.refs), count(sums.emitters),
        count(sums.flightBounds));
    printf("liquids: %llu, %u of the old kinds, %u with heights and no vertices of their own\n", count(sums.liquids), notes.oldLiquids, notes.liquidsWithoutVertices);
    printf("notes: %u chunks not where the header says, %u counts without their bytes\n", notes.headerDisagrees, notes.promisedAndMissing);
    printf("most liquids: %llu in a chunk, %llu in a tile\n", count(sums.mostLiquids), count(sums.mostLiquidsOfTile));
    printf("cells whose main layer is not there: %llu in %llu chunks, %llu of them not holes\n", count(sums.cellsWithoutLayer), count(sums.chunksWithoutLayer), count(sums.groundWithoutLayer));
    printf("newer tiles: %u in several files, %u of them without what is seen from far\n", tilesModern, tilesWithoutFar);
    printf("newer ground: %llu chunks with more than %u layers (%llu at most), all held, the heaviest drawn\n", count(sums.chunksOverDrawnLayers), TerrainChunk::MAX_LAYERS, count(sums.mostLayers));
    printf("newer textures: %llu named by number, %llu that blend by height in %llu tiles, %llu with a scale\n", count(sums.texturesByNumber), count(sums.texturesWithHeight), count(sums.tilesWithHeight),
        count(sums.texturesWithScale));
    printf("newer placements: %llu models and %llu buildings named by number, %llu buildings at a size other than 1, %u without a file\n", count(sums.doodadsByNumber), count(sums.buildingsByNumber),
        count(sums.buildingsScaled), notes.placementsWithoutFile);
    printf("newer liquids: %llu named by object; vertices by their bytes: %llu height and depth, %llu height and coordinates, %llu depth or none, %llu all three, %llu unknown\n", count(sums.liquidsByObject),
        count(sums.liquidsOfKind[0]), count(sums.liquidsOfKind[1]), count(sums.liquidsOfKind[2]), count(sums.liquidsOfKind[3]), count(sums.liquidsOfKind[4]));

    for (const auto& [type, liquids] : sums.liquidTypes) {
        if (liquids) {
            printf("    liquid type %u: %llu\n", type, count(liquids));
        }
    }

    printf("sum of what was read: %016llx\n", count(sums.checksum));

    for (const auto& [tag, files] : unknown) {
        printf("chunk unknown %s in %u files\n", tag.c_str(), files);
    }

    for (const auto& [tag, files] : unread) {
        printf("chunk known and not read %s in %u files\n", tag.c_str(), files);
    }

    printf("chunks: %zu unknown tags, %zu known and read by nobody\n", unknown.size(), unread.size());

    if (damagedSeconds && !samples.empty()) {
        Random random;
        uint64_t copies = 0;
        uint64_t accepted = 0;
        const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(damagedSeconds) * 1000;

        while (GetTickCount64() < end) {
            for (uint32_t i = 0; i < 16; i++) {
                const Sample& sample = samples[random.Below(samples.size())];
                const std::unique_ptr<GuardedBytes> copy = Damage(sample.file, random);
                ReadReport report;

                switch (sample.kind) {
                    case Kind::Tile: {
                        Sums unused;

                        if (sample.modern) {
                            // One of its files is damaged, the others are as they were.
                            const uint32_t which = random.Below(4);
                            const File& damagedFile = which ? sample.others[which - 1] : sample.file;
                            const std::unique_ptr<GuardedBytes> part = Damage(damagedFile, random);
                            TerrainTileFiles files = { sample.file.All(), sample.others[0].All(), sample.others[1].All(), sample.others[2].All() };
                            (which == 0 ? files.root : which == 1 ? files.textures : which == 2 ? files.objects : files.farObjects) = part->All();
                            const std::unique_ptr<TerrainTile> tile = ReadModernTerrainTile(files, sample.facts, report);
                            accepted += tile != nullptr;
                            faults += tile && !Use(*tile, sample.facts.bigWeights, unused);
                            break;
                        }

                        const std::unique_ptr<TerrainTile> tile = ReadTerrainTile(copy->All(), sample.facts, report);
                        accepted += tile != nullptr;
                        faults += tile && !Use(*tile, sample.facts.bigWeights, unused);
                        break;
                    }

                    case Kind::Map:
                        accepted += ReadTerrainMap(copy->All(), report) != nullptr;
                        break;

                    case Kind::LowDetail: {
                        uint64_t unused = 0;
                        const std::unique_ptr<LowDetailTerrain> terrain = ReadLowDetailTerrain(copy->All(), report);
                        accepted += terrain != nullptr;
                        faults += terrain && !Use(*terrain, unused);
                        break;
                    }
                }

                copies++;
            }
        }

        printf("damaged copies: %llu read from %zu files in %u s, %llu accepted and used, %llu refused, %u faults\n", count(copies), samples.size(), damagedSeconds, count(accepted), count(copies - accepted), faults);
    }

    fflush(stdout);
    return !mapsRefused && !lowRefused && !tilesRefused && !faults && unknown.empty() && unread.empty();
}
