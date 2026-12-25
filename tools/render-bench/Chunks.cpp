#include "tools/render-bench/Chunks.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C3Vector.h"
#include "engine/services/JobThreads.h"
#include "engine/storm/storm.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"
#include "game/world/terrain/TerrainSquares.h"
#include "engine/services/WorldFileNames.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/terrain/TerrainChunkNotices.h"
#include "game/world/terrain/TerrainRead.h"
#include "game/world/World.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/World.h"

// See Chunks.h.

namespace {

constexpr uint32_t FAULTS_PRINTED = 24;
/// Yards a frame of the flight: more than half a chunk, so that chunks come and go on most frames.
constexpr float FLIGHT_STEP = 25.0f;
/// The same for a flight that is timed: still fifty times as fast as a player flies.
constexpr float FLIGHT_STEP_TIMED = 5.0f;
constexpr float FLIGHT_HEIGHT = 150.0f;
constexpr uint32_t TIMED_REPEATS = 5;
/// What the memory given for the squares holds before they are written.
constexpr uint8_t UNWRITTEN = 0xCD;
/// Each how many'th chunk is told to a listener that gives no memory for its squares.
constexpr uint32_t NO_MEMORY_EVERY = 13;
/// How far the camera jumps at the end of a flight, and back: past all the tiles that are there.
constexpr float FLIGHT_JUMP = 3000.0f;
/// The camera turns back each time it has gone this many frames of a flight, for the last ones of them.
constexpr uint32_t FLIGHT_TURN_EVERY = 40;
constexpr uint32_t FLIGHT_TURN = 6;

uint32_t s_faults;

void Fault(const char* format, ...) {
    if (s_faults++ < FAULTS_PRINTED) {
        va_list arguments;
        va_start(arguments, format);
        printf("chunks: FAULT: ");
        vprintf(format, arguments);
        printf("\n");
        va_end(arguments);
        fflush(stdout);
    }
}

bool ReadWhole(const char* name, std::vector<std::byte>& out) {
    SFileImpl* file = nullptr;
    out.clear();

    if (!SFileOpenFile(name, &file)) {
        return false;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    out.resize(size);
    const bool read = !size || SFileReadFile(file, out.data(), size, nullptr, nullptr, 0);
    SFileCloseFile(file);

    if (!read) {
        out.clear();
    }

    return read;
}

/** A tile read from its files by this program, with the client's reader: not the block of memory the world holds. */
std::unique_ptr<TerrainTile> ReadApart(int32_t tileX, int32_t tileY, bool& refused) {
    char name[512];
    std::vector<std::byte> root;
    std::vector<std::byte> parts[3];
    std::unique_ptr<TerrainTile> tile;
    ReadReport report;
    const TerrainMapFacts facts(CMap::s_map);

    if (CMap::TileFileName(tileX, tileY, CMap::TILE_FILE_ROOT, name, sizeof(name)) && ReadWhole(name, root) && !root.empty()) {
        const Bytes rootBytes(root.data(), root.size());

        if (!IsModernTerrainRoot(rootBytes)) {
            tile = ReadTerrainTile(rootBytes, facts, report);
        } else {
            static constexpr CMap::TILE_FILE KINDS[3] = { CMap::TILE_FILE_TEXTURES, CMap::TILE_FILE_OBJECTS, CMap::TILE_FILE_FAR_OBJECTS };

            for (uint32_t part = 0; part < 3; part++) {
                if (CMap::TileFileName(tileX, tileY, KINDS[part], name, sizeof(name))) {
                    ReadWhole(name, parts[part]);
                }
            }

            if (!parts[0].empty()) {
                TerrainTileFiles files;
                files.root = rootBytes;
                files.textures = Bytes(parts[0].data(), parts[0].size());
                files.objects = Bytes(parts[1].data(), parts[1].size());
                files.farObjects = Bytes(parts[2].data(), parts[2].size());
                tile = ReadModernTerrainTile(files, facts, report);
            }
        }
    }

    refused = !tile;
    return tile ? std::move(tile) : MakeEmptyTerrainTile();
}

/** A file's name as a texture keeps it: without what follows the dot. */
std::string WithoutExtension(const char* name) {
    const std::string whole(name);
    const size_t dot = whole.rfind('.');
    return dot == std::string::npos || whole.find('\\', dot) != std::string::npos ? whole : whole.substr(0, dot);
}

/** Whether a texture is the file of that name, or with shine the one with its shine beside it. */
bool SameFile(const char* loaded, const char* expected, bool shine) {
    const std::string has = WithoutExtension(loaded);
    const std::string names = WithoutExtension(expected);
    return !SStrCmpI(has.c_str(), names.c_str(), STORM_MAX_STR) || (shine && !SStrCmpI(has.c_str(), (names + "_s").c_str(), STORM_MAX_STR));
}

/**
 * Brings a square of side places on a side to 64: each place of the large one lies between the middles of four places
 * of the small one, and takes of each by how near it is; past the outermost middles it takes the outermost.
 */
void Stretch(std::vector<uint8_t>& square, uint32_t side) {
    if (side == TERRAIN_SQUARE_SIDE) {
        return;
    }

    const std::vector<uint8_t> small = square;
    const int32_t factor = static_cast<int32_t>(TERRAIN_SQUARE_SIDE / side);
    const int32_t last = static_cast<int32_t>(side) - 1;
    square.assign(TERRAIN_SQUARE_BYTES, 0);

    // In parts of 2 * factor: where the middle of place i of the large square is among the middles of the small one.
    const auto place = [&](uint32_t i, int32_t& first, int32_t& second, int32_t& part) {
        const int32_t at = std::clamp(2 * static_cast<int32_t>(i) + 1 - factor, 0, last * 2 * factor);
        first = at / (2 * factor);
        part = at % (2 * factor);
        second = std::min(first + 1, last);
    };

    for (uint32_t y = 0; y < TERRAIN_SQUARE_SIDE; y++) {
        for (uint32_t x = 0; x < TERRAIN_SQUARE_SIDE; x++) {
            int32_t x0, x1, px, y0, y1, py;
            place(x, x0, x1, px);
            place(y, y0, y1, py);
            const int32_t all = 2 * factor;
            const int32_t sum = small[static_cast<size_t>(y0) * side + x0] * (all - px) * (all - py) + small[static_cast<size_t>(y0) * side + x1] * px * (all - py)
                + small[static_cast<size_t>(y1) * side + x0] * (all - px) * py + small[static_cast<size_t>(y1) * side + x1] * px * py;
            square[y * TERRAIN_SQUARE_SIDE + x] = static_cast<uint8_t>((sum + all * all / 2) / (all * all));
        }
    }
}

/**
 * The weights of a layer, a byte a place, from the tile read apart: written here another way than the world does,
 * a place after the other.
 */
void WeightsApart(const TerrainTile& tile, const TerrainChunk& chunk, const TerrainLayer& layer, bool big, std::vector<uint8_t>& out) {
    const uint32_t side = 64u >> tile.weightsShift;
    out.assign(static_cast<size_t>(side) * side, 0);

    if (!(layer.flags & TerrainLayer::F_HAS_WEIGHTS)) {
        Stretch(out, side);
        return;
    }

    const uint8_t* in = tile.weights.data() + layer.weights;

    if (!big) {
        const uint32_t last = (chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE) ? side - 1 : side - 2;

        for (uint32_t y = 0; y < side; y++) {
            for (uint32_t x = 0; x < side; x++) {
                const uint32_t fromX = std::min(x, last);
                const uint32_t fromY = std::min(y, last);
                const uint8_t both = in[fromY * (side >> 1) + (fromX >> 1)];
                out[y * side + x] = static_cast<uint8_t>(((fromX & 1) ? both >> 4 : both & 0xF) * 0x11);
            }
        }
    } else if (!(layer.flags & TerrainLayer::F_WEIGHTS_PACKED)) {
        std::copy_n(in, out.size(), out.begin());
    } else {
        for (uint32_t y = 0; y < side; y++) {
            uint32_t x = 0;

            while (x < side) {
                const uint8_t head = *in++;
                const uint32_t run = head & 0x7F;

                for (uint32_t i = 0; i < run; i++) {
                    if (x + i < side) {
                        out[y * side + x + i] = (head & 0x80) ? *in : in[i];
                    }
                }

                in += (head & 0x80) ? 1 : run;
                x += run;
            }
        }
    }

    Stretch(out, side);
}

/** 255 in the light, 0 in the shadow. */
void ShadowApart(const TerrainTile& tile, const TerrainChunk& chunk, bool big, std::vector<uint8_t>& out) {
    const uint32_t side = 64u >> tile.weightsShift;
    const uint8_t* in = tile.shadows.data() + chunk.shadows;
    const uint32_t last = (big || (chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE)) ? side - 1 : side - 2;
    out.assign(static_cast<size_t>(side) * side, 0);

    for (uint32_t y = 0; y < side; y++) {
        for (uint32_t x = 0; x < side; x++) {
            const uint32_t fromX = std::min(x, last);
            const uint32_t fromY = std::min(y, last);
            out[y * side + x] = (in[fromY * (side >> 3) + (fromX >> 3)] & (1u << (fromX & 7))) ? 0x00 : 0xFF;
        }
    }

    Stretch(out, side);
}

struct Counts {
    uint64_t made = 0;
    uint64_t gone = 0;
    /// Chunks that took a number another chunk had before.
    uint64_t reused = 0;
    uint32_t highestNumber = 0;
    uint32_t mostLiving = 0;
    uint32_t tilesRead = 0;
    uint32_t tilesRefused = 0;
    uint32_t tilesWithSmallSquares = 0;
    uint64_t chunksWithBase = 0;
    uint64_t heightsMovedByBase = 0;
    uint64_t layers = 0;
    uint64_t chunksOverFourLayers = 0;
    uint64_t chunksOverMostLayers = 0;
    uint64_t chunksWithColors = 0;
    uint64_t chunksWithHoles = 0;
    uint64_t chunksWithShadow = 0;
    uint64_t movingLayers = 0;
    uint64_t squares = 0;
    uint64_t squaresPacked = 0;
    uint64_t squaresStretched = 0;
    uint64_t placesNotZero = 0;
    uint64_t withoutMemory = 0;
    /// Chunks with squares the world made before the notice, and those the listener was asked for memory for.
    uint64_t madeBefore = 0;
    uint64_t askedFor = 0;
    uint64_t pictures = 0;
    uint64_t bigNotComplete = 0;
    uint64_t colorTextures = 0;
    uint64_t colorTexturesNull = 0;
    uint64_t colorTexturesBlack = 0;
    uint64_t colorTexturesMissing = 0;
    uint64_t colorTexturesNamed = 0;
    uint64_t heightTextures = 0;
    uint64_t heightTexturesNull = 0;
    /// Layers whose file has numbers for its heights, and which have no texture of heights: told as 0 and 1.
    uint64_t heightNumbersAlone = 0;
    uint64_t joins = 0;
    uint64_t toldAgain = 0;
    uint64_t worldChecks = 0;
    uint64_t viewChecks = 0;
    uint64_t inView = 0;
};

/** The listener that checks. */
class Checker final : public TerrainChunkListener {
    public:
    struct Copy {
        bool living = false;
        bool used = false;
        uint32_t row = 0;
        uint32_t column = 0;
        uint64_t holes = 0;
        uint32_t layers = 0;
        float heights[TERRAIN_HEIGHTS_PER_CHUNK] = {};
        HTEXTURE colors[TERRAIN_NOTICE_MAX_LAYERS] = {};
        HTEXTURE heightTextures[TERRAIN_NOTICE_MAX_LAYERS] = {};
        /// The files of all of them, one after the other.
        std::string files;
        uint32_t stamp = 0;

        std::string Files() const {
            std::string all;

            for (uint32_t i = 0; i < this->layers; i++) {
                all += this->colors[i] ? TextureGetFilename(this->colors[i]) : "-";
                all += this->heightTextures[i] ? TextureGetFilename(this->heightTextures[i]) : "-";
            }

            return all;
        }
    };

    struct Apart {
        std::unique_ptr<TerrainTile> tile;
        uint32_t living = 0;
    };

    Counts counts;
    bool attached = false;

    void Join() {
        STORM_ASSERT(!this->attached);
        this->attached = true;
        m_viewBefore = true;
        m_all = true;
        const uint64_t before = this->counts.made;
        TerrainChunkNotices::Add(*this);
        m_all = false;
        this->counts.joins++;
        this->counts.toldAgain += this->counts.made - before;
        this->CheckWorld("after coming");
    }

    void Leave() {
        TerrainChunkNotices::Remove(*this);
        this->attached = false;
        this->Forget();
    }

    /** Loses all it was told, as a renderer whose device is lost, and asks to be told again. */
    void LoseAll() {
        this->Forget();
        m_all = true;
        const uint64_t before = this->counts.made;
        TerrainChunkNotices::TellAll(*this);
        m_all = false;
        this->counts.toldAgain += this->counts.made - before;
        this->CheckWorld("after being told all again");
    }

    uint32_t Living() const {
        return m_living;
    }

    std::span<uint8_t> Squares(uint32_t count) override {
        if (!m_all) {
            Fault("memory was asked for %u squares of a chunk that comes into view", count);
        }

        m_asked = count;
        m_gaveNone = ++m_askedTimes % NO_MEMORY_EVERY == 0;

        if (m_gaveNone) {
            return {};
        }

        m_given.assign(static_cast<size_t>(count) * TERRAIN_SQUARE_BYTES, UNWRITTEN);
        return m_given;
    }

    void ChunkMade(const TerrainChunkValues& values) override {
        const uint32_t number = values.number;
        const uint32_t asked = m_asked;
        m_asked = 0;

        if (!this->attached) {
            Fault("told of chunk %u while not listening", number);
            return;
        }

        this->counts.made++;

        if (number >= m_copies.size()) {
            m_copies.resize(number + 1);
        }

        Copy& copy = m_copies[number];

        if (copy.living) {
            Fault("number %u given to two living chunks", number);
            return;
        }

        if (number >= TerrainChunkNotices::NumberEnd()) {
            Fault("number %u is not below the end of the numbers %u", number, TerrainChunkNotices::NumberEnd());
        }

        // Once it knows all the living chunks, a new one must take the lowest number it knows free.
        if (!m_all) {
            uint32_t lowest = 0;

            while (lowest < m_copies.size() && m_copies[lowest].living) {
                lowest++;
            }

            if (lowest != number) {
                Fault("number %u given while %u is free", number, lowest);
            }
        }

        if (values.row >= TERRAIN_CHUNKS_PER_MAP_SIDE || values.column >= TERRAIN_CHUNKS_PER_MAP_SIDE) {
            Fault("chunk %u at row %u, column %u", number, values.row, values.column);
            return;
        }

        if (!m_places.emplace(values.row * 1024 + values.column, number).second) {
            Fault("two living chunks at row %u, column %u", values.row, values.column);
        }

        this->counts.reused += copy.used;
        this->counts.highestNumber = std::max(this->counts.highestNumber, number);
        copy.living = true;
        copy.used = true;
        copy.row = values.row;
        copy.column = values.column;
        copy.holes = values.holes;
        copy.layers = std::min(static_cast<uint32_t>(values.layers.size()), TERRAIN_NOTICE_MAX_LAYERS);

        for (uint32_t i = 0; i < copy.layers; i++) {
            copy.colors[i] = values.layers[i].color;
            copy.heightTextures[i] = values.layers[i].heights;
        }

        copy.files = copy.Files();

        if (values.heights.size() == TERRAIN_HEIGHTS_PER_CHUNK) {
            std::copy(values.heights.begin(), values.heights.end(), copy.heights);
        }

        m_living++;
        this->counts.mostLiving = std::max(this->counts.mostLiving, m_living);
        this->CheckValues(values, asked);
    }

    void ChunkGone(uint32_t number) override {
        if (!this->attached) {
            Fault("told chunk %u is gone while not listening", number);
            return;
        }

        this->counts.gone++;

        if (number >= m_copies.size() || !m_copies[number].living) {
            Fault("chunk %u is gone and was never made", number);
            return;
        }

        // Nothing of the chunk is freed yet: the world still has it, with its heights and its textures.
        Copy& copy = m_copies[number];
        CMapChunk* going = CMap::chunkList.Head();

        while (going && going->number != number) {
            going = CMap::chunkList.Next(going);
        }

        if (!going || !going->data || going->height[0] + going->data->baseHeight != copy.heights[0] || copy.Files() != copy.files) {
            Fault("chunk %u is told gone after something of it", number);
        }

        copy.living = false;
        m_places.erase(copy.row * 1024 + copy.column);
        m_living--;

        const auto tile = m_tiles.find((copy.row / 16) * 64 + copy.column / 16);

        if (tile != m_tiles.end() && !--tile->second.living) {
            m_tiles.erase(tile);
        }
    }

    /** What the world holds against the copy. */
    void CheckWorld(const char* when) {
        if (!this->attached) {
            return;
        }

        this->counts.worldChecks++;
        uint32_t living = 0;

        for (CMapChunk* chunk = CMap::chunkList.Head(); chunk; chunk = CMap::chunkList.Next(chunk)) {
            if (chunk->number == TERRAIN_NO_CHUNK_NUMBER) {
                continue;
            }

            living++;

            if (chunk->number >= m_copies.size() || !m_copies[chunk->number].living) {
                Fault("%s: the world has chunk %u and the listener does not", when, chunk->number);
                continue;
            }

            const Copy& copy = m_copies[chunk->number];
            C3Vector corner;
            chunk->GetVertexPosition(0, &corner);

            // The first height against where the world itself puts that corner: the base is in it.
            if (copy.row != static_cast<uint32_t>(chunk->cOffset.y) || copy.column != static_cast<uint32_t>(chunk->cOffset.x) || copy.holes != chunk->data->holes || copy.heights[0] != corner.z
                || copy.heights[144] != chunk->height[144] + chunk->data->baseHeight) {
                Fault("%s: chunk %u is not the one the listener was told of", when, chunk->number);
            }
        }

        if (living != m_living || living != TerrainChunkNotices::Living()) {
            Fault("%s: %u chunks in the world, %u counted by the notices, %u known to the listener", when, living, TerrainChunkNotices::Living(), m_living);
        }

        if (TerrainChunkNotices::NumberEnd() > this->counts.mostLiving && !m_cameLate) {
            Fault("%s: the numbers end at %u and no more than %u chunks ever lived at once", when, TerrainChunkNotices::NumberEnd(), this->counts.mostLiving);
        }
    }

    /** What the last culling kept. */
    void CheckView() {
        // The culling before it came was not listened to.
        if (!this->attached || std::exchange(m_viewBefore, false)) {
            return;
        }

        const std::span<const uint32_t> view = TerrainChunkNotices::Visible();
        this->counts.viewChecks++;
        this->counts.inView += view.size();
        m_stamp++;

        for (const uint32_t number : view) {
            if (number >= m_copies.size() || !m_copies[number].living) {
                Fault("chunk %u is in view and does not live", number);
            } else if (m_copies[number].stamp == m_stamp) {
                Fault("chunk %u is in view twice", number);
            } else {
                m_copies[number].stamp = m_stamp;
            }
        }

        if (view.size() != CWorldScene::s_chunksRendered) {
            Fault("%u chunks in view and the world counted %u", static_cast<uint32_t>(view.size()), CWorldScene::s_chunksRendered);
        }
    }

    void SetCameLate() {
        m_cameLate = true;
    }

    private:
    std::vector<Copy> m_copies;
    /// The number of the chunk at each place, row * 1024 + column.
    std::map<uint32_t, uint32_t> m_places;
    /// By tile, row * 64 + column. A tile is kept while a chunk of it lives.
    std::map<uint32_t, Apart> m_tiles;
    uint32_t m_living = 0;
    uint32_t m_stamp = 0;
    /// It is being told of all the living chunks: their numbers come in no order.
    bool m_all = false;
    /// The most that lived at once is then not known to this listener.
    bool m_cameLate = false;
    /// No frame was drawn since it came.
    bool m_viewBefore = false;
    uint32_t m_asked = 0;
    uint32_t m_askedTimes = 0;
    bool m_gaveNone = false;
    std::vector<uint8_t> m_given;
    std::vector<uint8_t> m_expected;

    void Forget() {
        this->counts.gone += m_living;
        m_copies.clear();
        m_places.clear();
        m_tiles.clear();
        m_living = 0;
    }

    void CheckValues(const TerrainChunkValues& values, uint32_t asked) {
        const uint32_t number = values.number;
        const int32_t tileX = static_cast<int32_t>(values.column / 16);
        const int32_t tileY = static_cast<int32_t>(values.row / 16);
        Apart& apart = m_tiles[static_cast<uint32_t>(tileY) * 64 + static_cast<uint32_t>(tileX)];

        if (!apart.tile) {
            bool refused = false;
            apart.tile = ReadApart(tileX, tileY, refused);
            this->counts.tilesRead++;
            this->counts.tilesRefused += refused;
            this->counts.tilesWithSmallSquares += apart.tile->weightsShift != 0;
        }

        apart.living++;
        const TerrainTile& tile = *apart.tile;
        const size_t index = (values.row % 16) * 16 + values.column % 16;
        const TerrainChunk& chunk = tile.chunks[index];
        const bool big = CMap::s_map.BigWeights();
        const uint32_t side = 64u >> tile.weightsShift;
        const char* wrong = nullptr;
        const CMapArea* const area = CMap::GetLoadedArea(tileX, tileY);

        if (!area || area->tile.get() == &tile) {
            wrong = "the tile read apart is the world's own, or the world has none";
        }

        if (values.heights.size() != TERRAIN_HEIGHTS_PER_CHUNK || values.normals.size() != TERRAIN_HEIGHTS_PER_CHUNK * 3) {
            Fault("chunk %u: %u heights and %u normals", number, static_cast<uint32_t>(values.heights.size()), static_cast<uint32_t>(values.normals.size()));
            return;
        }

        // The file has the heights of a chunk from its base: what is told must be the two added.
        for (uint32_t i = 0; i < TERRAIN_HEIGHTS_PER_CHUNK; i++) {
            const float inFile = tile.heights[index * TERRAIN_HEIGHTS_PER_CHUNK + i];

            if (values.heights[i] != inFile + chunk.baseHeight) {
                wrong = "heights";
            }

            this->counts.heightsMovedByBase += values.heights[i] != inFile;
        }

        this->counts.chunksWithBase += chunk.baseHeight != 0.0f;

        if (memcmp(values.normals.data(), tile.normals.data() + index * TERRAIN_HEIGHTS_PER_CHUNK * 3, TERRAIN_HEIGHTS_PER_CHUNK * 3)) {
            wrong = "normals";
        }

        if (chunk.colors == TerrainChunk::NONE ? !values.colors.empty()
                : values.colors.size() != TERRAIN_HEIGHTS_PER_CHUNK || memcmp(values.colors.data(), tile.colors.data() + chunk.colors, TERRAIN_HEIGHTS_PER_CHUNK * sizeof(CImVector))) {
            wrong = "colours";
        }

        const TerrainLayerMix mix = !big ? TerrainLayerMix::Over : (CMap::s_map.flags & TerrainMap::F_BLEND_BY_HEIGHT) ? TerrainLayerMix::Heights : TerrainLayerMix::Weights;
        const bool shadow = chunk.shadows != TerrainChunk::NONE && (chunk.flags & TerrainChunk::F_SHADOWS);
        const uint32_t layerCount = std::min<uint32_t>(chunk.layerCount, TERRAIN_NOTICE_MAX_LAYERS);
        const uint32_t squares = (layerCount ? layerCount - 1 : 0) + (shadow ? 1 : 0);

        if (values.holes != chunk.holes) {
            wrong = "holes";
        } else if (values.layers.size() != layerCount) {
            wrong = "the count of layers";
        } else if (values.mix != mix) {
            wrong = "the mix";
        } else if (asked != squares && (asked || m_all)) {
            wrong = "the count of squares asked for";
        }

        if (wrong) {
            Fault("chunk %u at row %u, column %u: %s", number, values.row, values.column, wrong);
            return;
        }

        this->counts.layers += layerCount;
        this->counts.chunksOverFourLayers += chunk.layerCount > TerrainChunk::MAX_LAYERS;
        this->counts.chunksOverMostLayers += chunk.layerCount > TERRAIN_NOTICE_MAX_LAYERS;
        this->counts.chunksWithColors += !values.colors.empty();
        this->counts.chunksWithHoles += chunk.holes != TERRAIN_NO_HOLE;
        this->counts.chunksWithShadow += shadow;
        this->counts.bigNotComplete += big && !(chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE);

        const std::span<const TerrainLayer> layers = tile.Layers(chunk);

        for (uint32_t i = 0; i < layerCount; i++) {
            const TerrainLayer& layer = layers[i];
            const TerrainTexture& texture = tile.textures[layer.texture];
            const TerrainChunkLayerValues& given = values.layers[i];
            float movementX = 0.0f;
            float movementY = 0.0f;

            if (layer.flags & TerrainLayer::F_ANIMATED) {
                // The place read goes one of eight ways, 45 degrees apart from -x, turning towards +y; a way between
                // two axes is not shortened. The picture is seen going the other way.
                static constexpr int32_t WAY_X[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
                static constexpr int32_t WAY_Y[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                static constexpr float SLOWER[8] = { 64.0f, 48.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f };
                // What the programs of the old drawing add to the coordinates in a second: (1 / geoToTex / d) * 0.125.
                const float speed = 1.0f / CMapChunk::s_geoToTex * 0.125f / (SLOWER[(layer.flags >> 3) & 7] * texture.scale);
                movementX = static_cast<float>(-WAY_X[layer.flags & 7]) * speed;
                movementY = static_cast<float>(-WAY_Y[layer.flags & 7]) * speed;
                this->counts.movingLayers++;
            }

            const float heightScale = given.heights ? texture.heightScale : 0.0f;
            const float heightOffset = given.heights ? texture.heightOffset : 1.0f;
            this->counts.heightNumbersAlone += !given.heights && (texture.heightScale != 0.0f || texture.heightOffset != 1.0f);

            if (given.flags != layer.flags || given.scale != texture.scale || given.heightScale != heightScale || given.heightOffset != heightOffset || fabsf(given.movementX - movementX) > 1.0e-6f
                || fabsf(given.movementY - movementY) > 1.0e-6f || given.reflects != ((layer.flags & TerrainLayer::F_REFLECTION) != 0) || given.overbright != ((layer.flags & TerrainLayer::F_OVERBRIGHT) != 0)) {
                Fault("chunk %u at row %u, column %u: layer %u is not the file's", number, values.row, values.column, i);
                continue;
            }

            this->CheckTextures(number, i, area, tile, layer, texture, given);
        }

        if ((asked && m_gaveNone) || !squares) {
            this->counts.withoutMemory += squares != 0;

            if (!values.weights.empty() || !values.bakedShadow.empty()) {
                Fault("chunk %u: squares were given without memory for them", number);
            }

            return;
        }

        this->counts.madeBefore += !asked;
        this->counts.askedFor += asked != 0;
        const size_t weightBytes = static_cast<size_t>(layerCount ? layerCount - 1 : 0) * TERRAIN_SQUARE_BYTES;

        if (values.weights.size() != weightBytes || values.bakedShadow.size() != (shadow ? TERRAIN_SQUARE_BYTES : 0)) {
            Fault("chunk %u at row %u, column %u: %u bytes of weights and %u of shadow", number, values.row, values.column, static_cast<uint32_t>(values.weights.size()), static_cast<uint32_t>(values.bakedShadow.size()));
            return;
        }

        if (asked && ((weightBytes && values.weights.data() != m_given.data()) || (shadow && values.bakedShadow.data() != m_given.data() + weightBytes))) {
            Fault("chunk %u at row %u, column %u: the squares are not where their memory was given", number, values.row, values.column);
            return;
        }

        for (uint32_t i = 1; i < layerCount; i++) {
            WeightsApart(tile, chunk, layers[i], big, m_expected);

            if (memcmp(values.weights.data() + static_cast<size_t>(i - 1) * TERRAIN_SQUARE_BYTES, m_expected.data(), TERRAIN_SQUARE_BYTES)) {
                Fault("chunk %u at row %u, column %u: the weights of layer %u are not the file's", number, values.row, values.column, i);
                return;
            }

            this->counts.squares++;
            this->counts.squaresPacked += (layers[i].flags & TerrainLayer::F_WEIGHTS_PACKED) != 0;
            this->counts.squaresStretched += side != TERRAIN_SQUARE_SIDE;
            this->counts.placesNotZero += static_cast<uint64_t>(TERRAIN_SQUARE_BYTES - std::count(m_expected.begin(), m_expected.end(), 0));
        }

        if (shadow) {
            ShadowApart(tile, chunk, big, m_expected);

            if (memcmp(values.bakedShadow.data(), m_expected.data(), TERRAIN_SQUARE_BYTES)) {
                Fault("chunk %u at row %u, column %u: the shadow is not the file's", number, values.row, values.column);
                return;
            }
        }

        if (chunk.layerCount && chunk.layerCount <= TerrainChunk::MAX_LAYERS && side == TERRAIN_SQUARE_SIDE) {
            this->CheckPicture(values, tile, chunk, big, shadow);
        }
    }

    void CheckTextures(uint32_t number, uint32_t index, const CMapArea* area, const TerrainTile& tile, const TerrainLayer& layer, const TerrainTexture& texture, const TerrainChunkLayerValues& given) {
        char name[260] = {};
        this->counts.colorTextures++;

        if (!area || layer.texture >= area->m_textures.Count() || area->m_textures.m_data[layer.texture].m_texture != given.color) {
            Fault("chunk %u: the colour texture of layer %u is not the one its tile holds", number, index);
            return;
        }

        if (texture.name != TerrainTexture::NO_NAME) {
            SStrCopy(name, tile.Name(texture.name), sizeof(name));
        } else if (!texture.file || !WorldFileNames::Find(texture.file, "blp", name, sizeof(name))) {
            name[0] = 0;
        }

        if (!given.color) {
            this->counts.colorTexturesNull++;
        } else if (!name[0]) {
            // A texture without a file is the black one.
            this->counts.colorTexturesBlack++;
        } else {
            const char* const loaded = TextureGetFilename(given.color);
            // On this card the client asks for the file with the shine, unless the tile says there is none.
            const bool shine = texture.name != TerrainTexture::NO_NAME && !(texture.flags & TerrainTexture::F_NO_SPECULAR) && CMap::enableSpecularTerrain;
            const std::string asked = WithoutExtension(name) + (shine ? "_s.blp" : ".blp");

            if (loaded && !SStrCmpI(loaded, "SolidTexture", STORM_MAX_STR) && !SFile::FileExists(asked.c_str())) {
                this->counts.colorTexturesMissing++;
            } else if (!loaded || !SameFile(loaded, name, shine)) {
                Fault("chunk %u: layer %u has the texture %s and its file names %s", number, index, loaded ? loaded : "(none)", name);
            } else {
                this->counts.colorTexturesNamed++;
            }
        }

        const bool named = texture.heightFile && WorldFileNames::Find(texture.heightFile, "blp", name, sizeof(name));

        if (!named) {
            if (given.heights) {
                Fault("chunk %u: layer %u has a texture of heights and its file names none", number, index);
            }

            return;
        }

        this->counts.heightTextures++;

        if (!given.heights) {
            this->counts.heightTexturesNull++;

            if (SFile::FileExists(name)) {
                Fault("chunk %u: layer %u has no texture of heights and its file is there: %s", number, index, name);
            }

            return;
        }

        const char* const loaded = TextureGetFilename(given.heights);

        if (!loaded || !SameFile(loaded, name, false)) {
            Fault("chunk %u: layer %u has the heights %s and its file names %s", number, index, loaded ? loaded : "(none)", name);
        }
    }

    /** The picture the old drawing makes of the weights and the shadow of a chunk it draws whole, against what was given. */
    void CheckPicture(const TerrainChunkValues& values, const TerrainTile& tile, const TerrainChunk& chunk, bool big, bool shadow) {
        const std::span<const TerrainLayer> drawn = tile.DrawnLayers(chunk);
        CMapRenderChunk::SLayerAlpha cursors[4] = {};

        for (uint32_t i = 0; i < drawn.size(); i++) {
            cursors[i].m_alpha = (drawn[i].flags & TerrainLayer::F_HAS_WEIGHTS) ? tile.weights.data() + drawn[i].weights : nullptr;
            cursors[i].m_flags = drawn[i].flags;
        }

        const uint8_t* const shadowMap = shadow ? tile.shadows.data() + chunk.shadows : nullptr;
        const uint8_t* const weights = values.weights.data();
        const auto given = [&](uint32_t layer, size_t place) -> uint32_t {
            return layer < drawn.size() ? weights[static_cast<size_t>(layer - 1) * TERRAIN_SQUARE_BYTES + place] : 0u;
        };
        bool same = true;

        if (big) {
            std::vector<CImVector> picture(TERRAIN_SQUARE_BYTES);
            CMapRenderChunk::UnpackAlphaShadowBitsFixed8888Mip0(picture.data(), 0, TERRAIN_SQUARE_SIDE, TERRAIN_SQUARE_SIDE, cursors, 0, shadowMap);

            for (size_t i = 0; i < TERRAIN_SQUARE_BYTES; i++) {
                // The light of the picture is in its alpha.
                same = same && picture[i].r == given(1, i) && picture[i].g == given(2, i) && picture[i].b == given(3, i) && picture[i].a == (shadow ? values.bakedShadow[i] : 0xFF);
            }
        } else {
            std::vector<uint16_t> picture(TERRAIN_SQUARE_BYTES);

            if (chunk.flags & TerrainChunk::F_WEIGHTS_COMPLETE) {
                CMapRenderChunk::UnpackAlphaShadowBitsFixed4444Mip0(picture.data(), 0, TERRAIN_SQUARE_SIDE, TERRAIN_SQUARE_SIDE, cursors, shadowMap);
            } else {
                CMapRenderChunk::UnpackAlphaShadowBitsUnfixed4444Mip0(picture.data(), 0, TERRAIN_SQUARE_SIDE, TERRAIN_SQUARE_SIDE, cursors, shadowMap);
            }

            for (size_t i = 0; i < TERRAIN_SQUARE_BYTES; i++) {
                const uint32_t texel = picture[i];
                // Four bits each: the light, then the three layers. A weight given is 17 times its four bits.
                same = same && ((texel >> 8) & 0xF) * 17 == given(1, i) && ((texel >> 4) & 0xF) * 17 == given(2, i) && (texel & 0xF) * 17 == given(3, i)
                    && (texel >> 12) * 17 == (shadow ? values.bakedShadow[i] : 0xFFu);
            }
        }

        if (!same) {
            Fault("chunk %u at row %u, column %u: the weights or the shadow are not those of the picture of the old drawing", values.number, values.row, values.column);
        }

        this->counts.pictures++;
    }
};

/** A listener that does what a renderer does at a notice: it has the squares expanded and keeps them for each number. */
class Expander final : public TerrainChunkListener {
    public:
    struct Notice {
        uint32_t tile = 0;
        /// Seconds from the end of the notice before to the start of this one: the world filling the values and the squares.
        double fill = 0.0;
        /// Seconds in the listener.
        double keep = 0.0;
    };

    std::vector<Notice> notices;
    uint64_t bytes = 0;
    uint64_t made = 0;
    uint64_t gone = 0;
    double inNotices = 0.0;
    bool record = false;
    bool memory = true;

    void Start() {
        this->notices.clear();
        m_lastEnd = ClockRealSeconds();
    }

    std::span<uint8_t> Squares(uint32_t count) override {
        if (!this->memory) {
            return {};
        }

        m_squares.resize(static_cast<size_t>(count) * TERRAIN_SQUARE_BYTES);
        return m_squares;
    }

    void ChunkMade(const TerrainChunkValues& values) override {
        const double start = ClockRealSeconds();

        if (values.number >= m_memory.size()) {
            m_memory.resize(values.number + 1);
        }

        std::vector<uint8_t>& memory = m_memory[values.number];
        this->bytes -= memory.size();
        memory.assign(values.weights.begin(), values.weights.end());
        memory.insert(memory.end(), values.bakedShadow.begin(), values.bakedShadow.end());
        this->bytes += memory.size();
        m_sum += values.heights[0];
        this->made++;
        const double end = ClockRealSeconds();
        this->inNotices += end - start;

        if (this->record) {
            this->notices.push_back({ (values.row / 16) * 64 + values.column / 16, start - m_lastEnd, end - start });
        }

        // The time of the line above is nobody's.
        m_lastEnd = ClockRealSeconds();
    }

    void ChunkGone(uint32_t number) override {
        this->bytes -= m_memory[number].size();
        std::vector<uint8_t>().swap(m_memory[number]);
        this->gone++;
    }

    void Forget() {
        m_memory.clear();
        this->bytes = 0;
    }

    private:
    std::vector<std::vector<uint8_t>> m_memory;
    std::vector<uint8_t> m_squares;
    double m_lastEnd = 0.0;
    float m_sum = 0.0f;
};

int32_t s_mode;
Checker s_checker;
Expander s_expander;

struct Flight {
    bool active = false;
    std::string scene;
    C3Vector from;
    C3Vector to;
    uint32_t frames = 0;
    uint32_t frame = 0;
    uint32_t framesReading = 0;
    uint32_t mostReading = 0;
    size_t mostAhead = 0;
};

Flight s_flight;
Counts s_printed;

double Median(std::vector<double>& values) {
    if (values.empty()) {
        return 0.0;
    }

    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

unsigned long long Wide(uint64_t value) {
    return static_cast<unsigned long long>(value);
}

void PrintCounts(const char* scene, const char* when) {
    const Counts& now = s_checker.counts;
    const Counts& was = s_printed;
    printf("chunks: %s: %s: %llu made, %llu gone, %u living; %llu took a number used before, highest number %u, most living at once %u; %u tiles read apart (%u refused, %u with smaller squares)\n", scene,
        when, Wide(now.made - was.made), Wide(now.gone - was.gone), s_checker.Living(), Wide(now.reused - was.reused), now.highestNumber, now.mostLiving, now.tilesRead - was.tilesRead,
        now.tilesRefused - was.tilesRefused, now.tilesWithSmallSquares - was.tilesWithSmallSquares);
    printf("chunks: %s: %s: values: %llu chunks with a base other than 0, %llu heights that are not the file's without it; %llu layers, %llu chunks of more than four, %llu of more than %u, "
           "%llu with colours, %llu with holes, %llu with a shadow, %llu moving layers\n",
        scene, when, Wide(now.chunksWithBase - was.chunksWithBase), Wide(now.heightsMovedByBase - was.heightsMovedByBase), Wide(now.layers - was.layers),
        Wide(now.chunksOverFourLayers - was.chunksOverFourLayers), Wide(now.chunksOverMostLayers - was.chunksOverMostLayers), TERRAIN_NOTICE_MAX_LAYERS, Wide(now.chunksWithColors - was.chunksWithColors),
        Wide(now.chunksWithHoles - was.chunksWithHoles), Wide(now.chunksWithShadow - was.chunksWithShadow), Wide(now.movingLayers - was.movingLayers));
    printf("chunks: %s: %s: squares: %llu of weights the same as the files (%llu packed, %llu stretched to 64, %llu places not zero), %llu chunks the same as the picture of the old drawing, "
           "%llu chunks with squares made before their notice, %llu in the memory asked for, %llu told without memory, %llu chunks with weights of a byte not said complete\n",
        scene, when, Wide(now.squares - was.squares), Wide(now.squaresPacked - was.squaresPacked), Wide(now.squaresStretched - was.squaresStretched), Wide(now.placesNotZero - was.placesNotZero),
        Wide(now.pictures - was.pictures), Wide(now.madeBefore - was.madeBefore), Wide(now.askedFor - was.askedFor), Wide(now.withoutMemory - was.withoutMemory), Wide(now.bigNotComplete - was.bigNotComplete));
    printf("chunks: %s: %s: textures: %llu of colours (%llu of the file named, %llu of one colour as their file is not there, %llu black, %llu null), %llu of heights (%llu null), %llu layers with numbers for heights they do not have; "
           "come %llu times and told of %llu living chunks then or when all was lost; "
           "%llu checks against the world, %llu of the view with %llu chunks in it; %u chunks over the most layers said by the world; %u faults so far\n",
        scene, when, Wide(now.colorTextures - was.colorTextures), Wide(now.colorTexturesNamed - was.colorTexturesNamed), Wide(now.colorTexturesMissing - was.colorTexturesMissing), Wide(now.colorTexturesBlack - was.colorTexturesBlack),
        Wide(now.colorTexturesNull - was.colorTexturesNull), Wide(now.heightTextures - was.heightTextures), Wide(now.heightTexturesNull - was.heightTexturesNull), Wide(now.heightNumbersAlone - was.heightNumbersAlone), Wide(now.joins - was.joins),
        Wide(now.toldAgain - was.toldAgain), Wide(now.worldChecks - was.worldChecks), Wide(now.viewChecks - was.viewChecks), Wide(now.inView - was.inView), TerrainChunkNotices::ChunksOverMaxLayers(),
        s_faults);
    fflush(stdout);
    s_printed = now;
}

/** Has the listener that keeps come several times over, and prints how long each chunk and each whole tile took. */
void TimeNotices(const char* scene) {
    for (uint32_t repeat = 0; repeat <= TIMED_REPEATS; repeat++) {
        // The last time it gives no memory: what is left is the values alone.
        s_expander.memory = repeat < TIMED_REPEATS;
        s_expander.record = true;
        s_expander.Start();
        const double start = ClockRealSeconds();
        TerrainChunkNotices::Add(s_expander);
        const double all = ClockRealSeconds() - start;
        const uint64_t bytes = s_expander.bytes;
        TerrainChunkNotices::Remove(s_expander);
        s_expander.Forget();

        std::vector<double> each;
        std::vector<double> fills;
        std::vector<double> keeps;
        std::map<uint32_t, std::pair<uint32_t, double>> tiles;

        for (const Expander::Notice& notice : s_expander.notices) {
            each.push_back(notice.fill + notice.keep);
            fills.push_back(notice.fill);
            keeps.push_back(notice.keep);
            std::pair<uint32_t, double>& tile = tiles[notice.tile];
            tile.first++;
            tile.second += notice.fill + notice.keep;
        }

        std::vector<double> whole;

        for (const auto& tile : tiles) {
            if (tile.second.first == TERRAIN_CHUNKS_PER_TILE) {
                whole.push_back(tile.second.second);
            }
        }

        const double worst = each.empty() ? 0.0 : *std::max_element(each.begin(), each.end());
        const double worstTile = whole.empty() ? 0.0 : *std::max_element(whole.begin(), whole.end());
        printf("chunks: %s: time, coming %u%s: %u chunks told in %.3f ms; a chunk: median %.2f us, worst %.2f us (the world filling: median %.2f us; the listener keeping: median %.2f us); "
               "%u whole tiles: median %.3f ms, worst %.3f ms; %.1f MB kept by the listener\n",
            scene, repeat + 1, !repeat ? " (the first opens the textures of heights)" : s_expander.memory ? "" : " (no memory given: no square)", static_cast<uint32_t>(each.size()), all * 1000.0,
            Median(each) * 1.0e6, worst * 1.0e6, Median(fills) * 1.0e6, Median(keeps) * 1.0e6, static_cast<uint32_t>(whole.size()), Median(whole) * 1000.0, worstTile * 1000.0,
            static_cast<double>(bytes) / 1048576.0);
    }

    s_expander.memory = true;
    s_expander.record = false;
    fflush(stdout);
}

/** The squares of every chunk of every tile of the map, as the world makes them, against those made here from the same files. */
void CheckEveryTile(const char* scene) {
    const bool big = CMap::s_map.BigWeights();
    uint32_t tiles = 0;
    uint64_t chunks = 0;
    uint64_t squares = 0;
    uint64_t smaller = 0;
    uint64_t bytes = 0;
    uint64_t hash = 0xCBF29CE484222325;
    double seconds = 0.0;
    std::vector<uint8_t> made;
    std::vector<uint8_t> expected;

    for (uint32_t index = 0; index < TERRAIN_TILES_PER_MAP; index++) {
        const int32_t x = static_cast<int32_t>(index % TERRAIN_TILES_PER_SIDE);
        const int32_t y = static_cast<int32_t>(index / TERRAIN_TILES_PER_SIDE);

        if (!CMap::s_map.tiles[index]) {
            continue;
        }

        bool refused = false;
        const std::unique_ptr<TerrainTile> tile = ReadApart(x, y, refused);
        const uint32_t ownShift = tile->weightsShift;
        tiles++;

        // Then once more for each smaller square: the same bytes hold those too, and no map here has any.
        for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE * (4 - ownShift); i++) {
            const TerrainChunk& chunk = tile->chunks[i % TERRAIN_CHUNKS_PER_TILE];
            tile->weightsShift = ownShift + i / TERRAIN_CHUNKS_PER_TILE;
            const bool own = tile->weightsShift == ownShift;
            const uint32_t count = TerrainSquares::Count(chunk);
            const uint32_t weights = TerrainSquares::WeightCount(chunk);
            made.assign(static_cast<size_t>(count) * TERRAIN_SQUARE_BYTES, UNWRITTEN);
            const double start = ClockRealSeconds();
            TerrainSquares::Make(*tile, chunk, big, made.data());
            seconds += own ? ClockRealSeconds() - start : 0.0;
            chunks += own && count;
            squares += own ? count : 0;
            smaller += own ? 0 : count;
            bytes += own ? made.size() : 0;

            for (const uint8_t byte : made) {
                hash = (hash ^ byte) * 0x100000001B3;
            }

            for (uint32_t square = 0; square < count; square++) {
                if (square < weights) {
                    WeightsApart(*tile, chunk, tile->Layers(chunk)[square + 1], big, expected);
                } else {
                    ShadowApart(*tile, chunk, big, expected);
                }

                if (memcmp(made.data() + static_cast<size_t>(square) * TERRAIN_SQUARE_BYTES, expected.data(), TERRAIN_SQUARE_BYTES)) {
                    Fault("tile %d %d: chunk %u: square %u of %u, %u places on a side, is not the file's", x, y, i % TERRAIN_CHUNKS_PER_TILE, square, count, TERRAIN_SQUARE_SIDE >> tile->weightsShift);
                }
            }
        }
    }

    printf("chunks: %s: every tile: %u tiles, %llu chunks with squares, %llu squares made (%s a place), %.1f MB, and %llu read as smaller ones; hash %016llx; %.3f us to make those of a chunk; %u faults so far\n", scene, tiles, Wide(chunks), Wide(squares),
        big ? "a byte" : "4 bits", static_cast<double>(bytes) / 1048576.0, Wide(smaller), Wide(hash), chunks ? seconds * 1.0e6 / static_cast<double>(chunks) : 0.0, s_faults);
    fflush(stdout);
}

/// How many times the squares of a tile are made on the job thread while the main one takes them, for each scene.
constexpr uint32_t RACES = 240;
/// Seconds after which a job is not waited for any more.
constexpr double JOB_LIMIT = 10.0;

/// The tile of the last scene with the most squares, kept past the closing of its map.
std::shared_ptr<const TerrainTile> s_raceTile;
bool s_raceBig;
uint64_t s_raceTaken;
uint64_t s_raceNotThere;

uint32_t SquaresOf(const TerrainTile& tile) {
    uint32_t squares = 0;

    for (const TerrainChunk& chunk : tile.chunks) {
        squares += TerrainSquares::Count(chunk);
    }

    return squares;
}

void KeepRaceTile() {
    uint32_t most = 0;
    s_raceBig = CMap::s_map.BigWeights();
    s_raceTile.reset();

    for (CMapBaseObjLink* link = CMap::areaLinkList.Head(); link; link = CMap::areaLinkList.Next(link)) {
        const std::shared_ptr<TerrainTile>& tile = static_cast<CMapArea*>(link->owner)->tile;
        const uint32_t squares = tile ? SquaresOf(*tile) : 0;

        if (squares > most) {
            most = squares;
            s_raceTile = tile;
        }
    }
}

/** Waits until what is asked is so. False when it takes too long. */
template <class Condition>
bool WaitUntil(Condition condition, double limit) {
    const double start = ClockRealSeconds();

    for (uint32_t spins = 1; !condition(); spins++) {
        // The main thread must see a change at once, and a machine with one processor must get on.
        if (spins % 256 == 0) {
            std::this_thread::yield();

            if (ClockRealSeconds() - start > limit) {
                return false;
            }
        }
    }

    return true;
}

/** The map is closed: the jobs under way end soon, and leave no squares. */
void CheckNoSquaresLeft(const char* scene, const char* when) {
    const auto passed = std::make_shared<std::atomic<bool>>(false);
    JobThreads::Run([passed] { *passed = true; });

    if (!WaitUntil([&passed] { return passed->load(); }, JOB_LIMIT)) {
        Fault("%s: %s: the jobs do not end", scene, when);
    }

    // Who makes squares for a tile that is gone stops after a chunk: there are none left soon.
    if (!WaitUntil([] { return !TerrainSquares::AheadBytes(); }, 1.0)) {
        Fault("%s: %s: %llu bytes of squares made ahead are left", scene, when, Wide(TerrainSquares::AheadBytes()));
    }

    if (TerrainSquares::MostMadeAfterDrop() > 1) {
        Fault("%s: %s: a job has made the squares of %u chunks of a tile that was gone", scene, when, TerrainSquares::MostMadeAfterDrop());
    }
}

/**
 * Has the squares of a tile made on the job thread while this one takes them, as the world does but as tightly as can
 * be. What is taken must be whole, whenever it is; it is written over before it is let go, so that memory used again
 * does not look right. By turns: each chunk is taken as soon as it is there; the one being made after it is given up,
 * and asked for again later; the tile goes in the middle, attached or still being read.
 */
void CheckTwoThreads(const char* scene) {
    const std::shared_ptr<const TerrainTile> tile = std::exchange(s_raceTile, nullptr);

    if (!tile) {
        return;
    }

    enum TURN : uint32_t {
        TURN_TAKE,
        TURN_GIVE_UP,
        TURN_ABANDON,
        TURN_DROP,
        TURN_COUNT,
    };

    std::array<std::vector<uint8_t>, TERRAIN_CHUNKS_PER_TILE> expected;
    TerrainSquares::ChunkSet all;

    for (uint32_t chunk = 0; chunk < TERRAIN_CHUNKS_PER_TILE; chunk++) {
        expected[chunk].resize(static_cast<size_t>(TerrainSquares::Count(tile->chunks[chunk])) * TERRAIN_SQUARE_BYTES);
        TerrainSquares::Make(*tile, tile->chunks[chunk], s_raceBig, expected[chunk].data());
        all[chunk] = !expected[chunk].empty();
    }

    for (uint32_t race = 0; race < RACES; race++) {
        const uint32_t turn = race % TURN_COUNT;
        const auto squares = std::make_shared<TerrainSquares::Ahead>(tile, s_raceBig);
        const auto dropped = std::make_shared<std::atomic<bool>>(false);
        // Another place each time.
        const uint32_t goes = turn >= TURN_ABANDON ? race * 37 % TERRAIN_CHUNKS_PER_TILE : TERRAIN_CHUNKS_PER_TILE;
        TerrainSquares::ChunkSet left = all;

        const auto take = [&](uint32_t chunk) {
            const TerrainSquares::Memory memory = squares->Take(chunk);

            if (!memory) {
                s_raceNotThere++;
                return;
            }

            if (memcmp(memory.get(), expected[chunk].data(), expected[chunk].size())) {
                Fault("%s: two threads: the squares of chunk %u were taken before they were whole", scene, chunk);
            }

            memset(memory.get(), UNWRITTEN, expected[chunk].size());
            left.reset(chunk);
            s_raceTaken++;
        };

        for (uint32_t pass = 0; pass < 2 && left.any(); pass++) {
            const auto ended = std::make_shared<std::atomic<bool>>(false);
            const TerrainSquares::ChunkSet asked = squares->Ask(left);

            if (asked != left) {
                Fault("%s: two threads: %u chunks could be asked for, not %u", scene, static_cast<uint32_t>(asked.count()), static_cast<uint32_t>(left.count()));
            }

            JobThreads::Run([squares, dropped, ended, asked] {
                squares->Make(asked, dropped.get());
                *ended = true;
            });

            for (uint32_t chunk = 0; chunk < goes; chunk++) {
                if (!asked[chunk]) {
                    continue;
                }

                if (!WaitUntil([&] { return squares->IsReady(chunk) || ended->load(); }, JOB_LIMIT) || !squares->IsReady(chunk)) {
                    Fault("%s: two threads: the squares of chunk %u were not made", scene, chunk);
                    return;
                }

                take(chunk);

                if (turn == TURN_GIVE_UP && !pass) {
                    do {
                        chunk++;
                    } while (chunk < goes && !asked[chunk]);

                    if (chunk < goes) {
                        take(chunk);
                    }
                }
            }

            if (goes < TERRAIN_CHUNKS_PER_TILE) {
                // Who leaves waits for nobody: the last to let go of the squares frees them.
                if (turn == TURN_ABANDON) {
                    squares->Abandon();
                } else {
                    *dropped = true;
                }

                break;
            }

            if (!WaitUntil([&ended] { return ended->load(); }, JOB_LIMIT)) {
                Fault("%s: two threads: the job does not end", scene);
                return;
            }
        }

        if (goes == TERRAIN_CHUNKS_PER_TILE && left.any()) {
            Fault("%s: two threads: the squares of %u chunks were never there", scene, static_cast<uint32_t>(left.count()));
        }
    }

    CheckNoSquaresLeft(scene, "two threads");
}

} // namespace

void ChunksStart(int32_t mode) {
    s_mode = mode;

    if (mode == CHUNKS_FROM_START) {
        s_checker.Join();
    } else if (mode == CHUNKS_LATE) {
        s_checker.SetCameLate();
    } else if (mode == CHUNKS_EXPANDING) {
        TerrainChunkNotices::Add(s_expander);
    }
}

void ChunksSceneLoaded(const char* scene, float x, float y, float z, bool fly, float flyX, float flyY) {
    if (s_mode == CHUNKS_TIMED) {
        TimeNotices(scene);
        return;
    }

    if (s_mode == CHUNKS_EXPANDING) {
        printf("chunks: %s: loaded with a listener that keeps the squares: %llu made, %llu gone, %.1f ms in its notices, %.1f MB kept\n", scene, Wide(s_expander.made), Wide(s_expander.gone),
            s_expander.inNotices * 1000.0, static_cast<double>(s_expander.bytes) / 1048576.0);
        fflush(stdout);
    } else if (s_mode == CHUNKS_EVERY_TILE) {
        CheckEveryTile(scene);
        return;
    } else if (s_mode == CHUNKS_FROM_START || s_mode == CHUNKS_LATE) {
        if (!s_checker.attached) {
            s_checker.Join();
        }

        KeepRaceTile();
        s_checker.CheckWorld("once loaded");
        PrintCounts(scene, "loaded");
        s_checker.LoseAll();
        PrintCounts(scene, "told all again");
    } else {
        return;
    }

    if (fly) {
        s_flight = Flight();
        s_flight.active = true;
        s_flight.scene = scene;
        s_flight.from = C3Vector(x, y, z + FLIGHT_HEIGHT);
        s_flight.to = C3Vector(flyX, flyY, z + FLIGHT_HEIGHT);
        const float length = sqrtf((flyX - x) * (flyX - x) + (flyY - y) * (flyY - y));
        s_flight.frames = std::max<uint32_t>(static_cast<uint32_t>(length / (s_mode == CHUNKS_EXPANDING ? FLIGHT_STEP_TIMED : FLIGHT_STEP)), 3);
    }
}

bool ChunksFlying() {
    return s_flight.active;
}

bool ChunksFly() {
    if (s_mode != CHUNKS_EXPANDING) {
        s_checker.CheckWorld("in flight");
        s_checker.CheckView();
    }

    uint32_t reading = 0;

    for (CMapBaseObjLink* link = CMap::areaLinkList.Head(); link; link = CMap::areaLinkList.Next(link)) {
        reading += static_cast<CMapArea*>(link->owner)->asyncObject != nullptr;
    }

    s_flight.framesReading += reading != 0;
    s_flight.mostReading = std::max(s_flight.mostReading, reading);
    s_flight.mostAhead = std::max(s_flight.mostAhead, TerrainSquares::AheadBytes());

    if (s_flight.frame >= s_flight.frames) {
        s_flight.active = false;

        if (s_mode == CHUNKS_EXPANDING) {
            printf("chunks: %s: flown with a listener that keeps the squares: %llu made, %llu gone, %.1f ms in its notices\n", s_flight.scene.c_str(), Wide(s_expander.made), Wide(s_expander.gone),
                s_expander.inNotices * 1000.0);
        } else {
            PrintCounts(s_flight.scene.c_str(), "flown");
            printf("chunks: %s: flown: %u frames with tiles still being read, %u at most at once, %u as the map is closed; %.1f MB of squares made ahead at most\n", s_flight.scene.c_str(), s_flight.framesReading, s_flight.mostReading,
                reading, static_cast<double>(s_flight.mostAhead) / 1048576.0);
        }

        fflush(stdout);
        return false;
    }

    s_flight.frame++;

    if (s_mode == CHUNKS_LATE && s_flight.frame == s_flight.frames / 3) {
        s_checker.Leave();
    } else if (s_mode == CHUNKS_LATE && s_flight.frame == s_flight.frames * 2 / 3) {
        s_checker.Join();
    }

    uint32_t at = s_flight.frame;

    // Now and then the camera turns back for some frames, twice as fast: chunks it has just left behind come again.
    if (at % FLIGHT_TURN_EVERY > FLIGHT_TURN_EVERY - FLIGHT_TURN) {
        at -= 3 * (at % FLIGHT_TURN_EVERY - (FLIGHT_TURN_EVERY - FLIGHT_TURN));
    }

    float along = static_cast<float>(at) / static_cast<float>(s_flight.frames);

    if (s_mode != CHUNKS_EXPANDING && s_flight.frame + 4 >= s_flight.frames) {
        // The last frames jump: the tiles of one place are still being read when the camera is at the other, and the
        // last ones when the map is closed.
        along += (s_flight.frame & 1 ? FLIGHT_JUMP : -FLIGHT_JUMP) / (static_cast<float>(s_flight.frames) * FLIGHT_STEP);
    }

    const C3Vector position(s_flight.from.x + (s_flight.to.x - s_flight.from.x) * along, s_flight.from.y + (s_flight.to.y - s_flight.from.y) * along, s_flight.from.z);
    WorldMoveCamera(position, atan2f(s_flight.to.y - s_flight.from.y, s_flight.to.x - s_flight.from.x), -0.5f);
    return true;
}

void ChunksMapClosed(const char* scene) {
    if (s_mode == CHUNKS_OFF) {
        return;
    }

    s_flight.active = false;

    CheckNoSquaresLeft(scene, "the map is closed");
    CheckTwoThreads(scene);

    if (TerrainChunkNotices::Living() || TerrainChunkNotices::NumberEnd()) {
        Fault("%s: the map is closed and %u chunks live, numbers up to %u", scene, TerrainChunkNotices::Living(), TerrainChunkNotices::NumberEnd());
    }

    if (s_mode == CHUNKS_FROM_START || s_mode == CHUNKS_LATE) {
        if (s_checker.attached && (s_checker.Living() || s_checker.counts.made != s_checker.counts.gone)) {
            Fault("%s: the map is closed and the listener has %u chunks left, of %llu made and %llu gone", scene, s_checker.Living(), Wide(s_checker.counts.made), Wide(s_checker.counts.gone));
        }

        PrintCounts(scene, "map closed before");
    } else if (s_mode == CHUNKS_EXPANDING && s_expander.made != s_expander.gone) {
        Fault("%s: the map is closed and the listener that keeps has %llu made and %llu gone", scene, Wide(s_expander.made), Wide(s_expander.gone));
    }
}

bool ChunksEnd() {
    if (s_mode == CHUNKS_OFF) {
        return true;
    }

    if (s_mode == CHUNKS_FROM_START || s_mode == CHUNKS_LATE) {
        s_printed = Counts();
        PrintCounts("all", "the end");
        printf("chunks: all: two threads: the squares of %llu chunks taken while others were made, %llu not there yet; %u chunks at most made by a job for a tile that was gone\n", Wide(s_raceTaken), Wide(s_raceNotThere),
            TerrainSquares::MostMadeAfterDrop());

        if (!s_raceTaken) {
            Fault("no squares were taken while others were made");
        }

        if (s_checker.attached) {
            s_checker.Leave();
        }
    } else if (s_mode == CHUNKS_EXPANDING) {
        printf("chunks: all: the end: the listener that keeps heard %llu made and %llu gone, %.1f ms in its notices\n", Wide(s_expander.made), Wide(s_expander.gone), s_expander.inNotices * 1000.0);
        TerrainChunkNotices::Remove(s_expander);
    }

    printf("chunks: %s, %u faults\n", s_faults ? "FAIL" : "PASS", s_faults);
    fflush(stdout);
    return !s_faults;
}
