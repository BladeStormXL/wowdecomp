#include <algorithm>
#include <array>
#include "engine/formats/layouts/TerrainChunks.h"
#include "game/world/terrain/TerrainReadParts.h"

// The reader of the newer tiles: the ground, its textures and what is set on it each in a file of their own, every
// file named by number, a hole for each cell, any number of layers, textures with a scale and a height, buildings
// with a size. It fills the same structure as the reader of the stock tiles. Chunks are found by tag in any order;
// the grounds of the files of textures and of placements have no header, and are those of the root in its order.
//
// The layouts follow the public format pages; the sizes of the records are those of the shared list of chunks.

using namespace TerrainReadParts;

namespace {

namespace Layouts = Formats::Terrain;

constexpr uint32_t MAMP = ChunkTag("MAMP");
constexpr uint32_t MDID = ChunkTag("MDID");
constexpr uint32_t MHID = ChunkTag("MHID");
constexpr uint32_t MTXP = ChunkTag("MTXP");
constexpr uint32_t MCRD = ChunkTag("MCRD");
constexpr uint32_t MCRW = ChunkTag("MCRW");
constexpr uint32_t MPTX = ChunkTag("MPTX");

constexpr size_t TEXTURE_SETTING_SIZE = 16;
constexpr uint32_t TEXTURE_SCALE_SHIFT = 4;
constexpr uint32_t TEXTURE_SCALE_MASK = 0xF;
constexpr uint32_t GROUND_FINE_HOLES = 0x10000;
constexpr uint16_t DOODAD_BY_NUMBER = 0x40;
constexpr size_t PREDOMINANT_HIGH_ROWS = TERRAIN_CELLS_PER_SIDE;
/// A layer is numbered in four bits where a chunk says which one shows most.
constexpr uint32_t MAX_LAYERS_HELD = 16;

/** What the first pass keeps of the three grounds of one chunk. */
struct ModernGround : GroundParts {
    Bytes doodadRefs;
    Bytes buildingRefs;
    Bytes predominantHigh;
    bool hasPredominantHigh = false;
    /// The layers the drawing blends, by their place among those of the chunk.
    std::array<uint8_t, TerrainChunk::MAX_LAYERS> drawn = {};
};

/** One file being walked: which one it is in a reason, and where the first fault goes. */
struct Walk {
    ReadReport& report;
    const char* fault = nullptr;
    uint32_t faultChunk = 0;

    void Fail(uint32_t chunk, const char* reason) {
        if (!this->fault) {
            this->fault = reason;
            this->faultChunk = chunk;
        }
    }

    /** Checks a chunk against its row of the list of known chunks; false for a chunk no row knows. */
    bool Check(const Formats::ChunkCatalog& catalog, uint32_t tag, Bytes data, const char* sizeReason) {
        const Formats::ChunkRule* const rule = catalog.Find(tag);

        if (!rule) {
            this->report.unknownChunk = this->report.unknownChunk ? this->report.unknownChunk : tag;
            return false;
        }

        if (Formats::ChunkCatalog::SizeFault(*rule, data.size())) {
            this->Fail(tag, sizeReason);
        } else if (rule->mark == Formats::ChunkMark::NotReadYet && !data.empty()) {
            this->report.unreadChunk = this->report.unreadChunk ? this->report.unreadChunk : tag;
        }

        return true;
    }
};

/**
 * Adds up the weights of a layer, as the drawing reads them. The reader checked that they are all there.
 */
uint64_t SumWeights(Bytes weights, size_t at, uint32_t side, bool big, bool packed) {
    uint64_t sum = 0;

    if (!big) {
        for (size_t i = 0; i < static_cast<size_t>(side) * (side >> 1); i++) {
            const uint32_t pair = static_cast<uint8_t>(weights[at + i]);
            sum += ((pair & 0xF) + (pair >> 4)) * 17;
        }

        return sum;
    }

    if (!packed) {
        for (size_t i = 0; i < static_cast<size_t>(side) * side; i++) {
            sum += static_cast<uint8_t>(weights[at + i]);
        }

        return sum;
    }

    size_t in = at;

    for (uint32_t row = 0; row < side; row++) {
        uint32_t out = 0;

        while (out < side) {
            const uint8_t head = static_cast<uint8_t>(weights[in++]);
            const uint32_t run = head & 0x7F;
            const uint32_t used = std::min(run, side - out);

            if (head & 0x80) {
                sum += static_cast<uint64_t>(static_cast<uint8_t>(weights[in++])) * used;
            } else {
                for (uint32_t i = 0; i < run; i++) {
                    sum += i < used ? static_cast<uint8_t>(weights[in + i]) : 0;
                }

                in += run;
            }

            out += run;
        }
    }

    return sum;
}

} // namespace

bool IsModernTerrainRoot(Bytes file) {
    bool ground = false;
    bool lists = false;

    WalkChunks(file, [&](uint32_t tag, Bytes) {
        ground = ground || tag == MCNK;
        lists = lists || tag == MCIN || tag == MTEX || tag == MDDF || tag == MODF;
    });

    return ground && !lists;
}

std::unique_ptr<TerrainTile> ReadModernTerrainTile(const TerrainTileFiles& files, const TerrainMapFacts& map, ReadReport& report, TerrainReadNotes* notes) {
    report = ReadReport();

    std::vector<ModernGround> ground(TERRAIN_CHUNKS_PER_TILE);
    Walk walk{ report };

    // The root: the ground itself, its liquids, where a flying thing may go.
    Found version, liquids, flightBounds;

    const bool rootWhole = WalkChunks(files.root, [&](uint32_t tag, Bytes bytes) {
        if (!walk.Check(Layouts::ROOT, tag, bytes, "root: a chunk of a size its kind does not have")) {
            return;
        }

        switch (tag) {
            case MVER: version.Set(bytes, files.root.data()); break;
            case MH2O: liquids.Set(bytes, files.root.data()); break;
            case MFBO: flightBounds.Set(bytes, files.root.data()); break;

            case MCNK: {
                if (bytes.size() < GROUND_HEADER_SIZE) {
                    walk.Fail(MCNK, "root: ground shorter than its header");
                    return;
                }

                const uint32_t x = Load<uint32_t>(bytes, 0x04);
                const uint32_t y = Load<uint32_t>(bytes, 0x08);

                if (x >= TERRAIN_CHUNKS_PER_SIDE || y >= TERRAIN_CHUNKS_PER_SIDE) {
                    walk.Fail(MCNK, "root: ground at a place the tile does not have");
                    return;
                }

                ModernGround& parts = ground[y * TERRAIN_CHUNKS_PER_SIDE + x];

                if (parts.there) {
                    walk.Fail(MCNK, "root: two grounds at one place");
                    return;
                }

                parts.there = true;
                parts.header = bytes.first(GROUND_HEADER_SIZE);

                const bool whole = WalkChunks(bytes.subspan(GROUND_HEADER_SIZE), [&](uint32_t subTag, Bytes sub) {
                    if (!walk.Check(Layouts::ROOT_CELL, subTag, sub, "root: a chunk of ground of a size its kind does not have")) {
                        return;
                    }

                    switch (subTag) {
                        case MCVT: parts.heights = sub; break;
                        case MCNR: parts.normals = sub; break;
                        case MCSE: parts.emitters = sub; break;
                        case MCCV: parts.colors = sub; parts.hasColors = true; break;
                        case MPTX: parts.predominantHigh = sub; parts.hasPredominantHigh = true; break;
                        default: break;
                    }
                });

                if (!whole) {
                    walk.Fail(MCNK, "root: a chunk that goes on past the end of its ground");
                }

                break;
            }

            default:
                break;
        }
    });

    if (walk.fault) {
        return Refuse(report, walk.faultChunk, walk.fault);
    }

    if (!rootWhole) {
        return Refuse(report, 0, "root: a chunk that goes on past the end of the file");
    }

    if (!version.there || version.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(version.bytes, 0) != TERRAIN_FILE_VERSION) {
        return Refuse(report, MVER, "root: not a tile of this version");
    }

    // The textures: their files, their settings, and for each ground its layers, their weights and its baked shadows.
    Found textureVersion, weightsScale, textureFiles, heightFiles, textureSettings, textureNames, textureFlags;
    uint32_t texturedGrounds = 0;

    const bool texturesWhole = WalkChunks(files.textures, [&](uint32_t tag, Bytes bytes) {
        if (!walk.Check(Layouts::TEXTURES, tag, bytes, "textures: a chunk of a size its kind does not have")) {
            return;
        }

        switch (tag) {
            case MVER: textureVersion.Set(bytes, files.textures.data()); break;
            case MAMP: weightsScale.Set(bytes, files.textures.data()); break;
            case MDID: textureFiles.Set(bytes, files.textures.data()); break;
            case MHID: heightFiles.Set(bytes, files.textures.data()); break;
            case MTXP: textureSettings.Set(bytes, files.textures.data()); break;
            case MTEX: textureNames.Set(bytes, files.textures.data()); break;
            case MTXF: textureFlags.Set(bytes, files.textures.data()); break;

            case MCNK: {
                if (texturedGrounds >= TERRAIN_CHUNKS_PER_TILE) {
                    walk.Fail(MCNK, "textures: more grounds than a tile has");
                    return;
                }

                ModernGround& parts = ground[texturedGrounds++];

                const bool whole = WalkChunks(bytes, [&](uint32_t subTag, Bytes sub) {
                    if (!walk.Check(Layouts::TEXTURES_CELL, subTag, sub, "textures: a chunk of ground of a size its kind does not have")) {
                        return;
                    }

                    switch (subTag) {
                        case MCLY: parts.layers = sub; break;
                        case MCSH: parts.shadows = sub; parts.hasShadows = true; break;
                        case MCAL: parts.weights = sub; parts.hasWeights = true; break;
                        default: break;
                    }
                });

                if (!whole) {
                    walk.Fail(MCNK, "textures: a chunk that goes on past the end of its ground");
                }

                break;
            }

            default:
                break;
        }
    });

    if (walk.fault) {
        return Refuse(report, walk.faultChunk, walk.fault);
    }

    if (!texturesWhole) {
        return Refuse(report, 0, "textures: a chunk that goes on past the end of the file");
    }

    if (!textureVersion.there || textureVersion.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(textureVersion.bytes, 0) != TERRAIN_FILE_VERSION) {
        return Refuse(report, MVER, "textures: not a tile of this version");
    }

    if (texturedGrounds != TERRAIN_CHUNKS_PER_TILE) {
        return Refuse(report, MCNK, "textures: a tile without all its grounds");
    }

    // What is set on the ground.
    Found objectsVersion, doodadNames, doodadNameAt, buildingNames, buildingNameAt, doodads, buildings;
    uint32_t objectGrounds = 0;

    const bool objectsWhole = WalkChunks(files.objects, [&](uint32_t tag, Bytes bytes) {
        if (!walk.Check(Layouts::OBJECTS, tag, bytes, "objects: a chunk of a size its kind does not have")) {
            return;
        }

        switch (tag) {
            case MVER: objectsVersion.Set(bytes, files.objects.data()); break;
            case MMDX: doodadNames.Set(bytes, files.objects.data()); break;
            case MMID: doodadNameAt.Set(bytes, files.objects.data()); break;
            case MWMO: buildingNames.Set(bytes, files.objects.data()); break;
            case MWID: buildingNameAt.Set(bytes, files.objects.data()); break;
            case MDDF: doodads.Set(bytes, files.objects.data()); break;
            case MODF: buildings.Set(bytes, files.objects.data()); break;

            case MCNK: {
                if (objectGrounds >= TERRAIN_CHUNKS_PER_TILE) {
                    walk.Fail(MCNK, "objects: more grounds than a tile has");
                    return;
                }

                ModernGround& parts = ground[objectGrounds++];

                const bool whole = WalkChunks(bytes, [&](uint32_t subTag, Bytes sub) {
                    if (!walk.Check(Layouts::OBJECTS_CELL, subTag, sub, "objects: a chunk of ground of a size its kind does not have")) {
                        return;
                    }

                    switch (subTag) {
                        case MCRD: parts.doodadRefs = sub; break;
                        case MCRW: parts.buildingRefs = sub; break;
                        default: break;
                    }
                });

                if (!whole) {
                    walk.Fail(MCNK, "objects: a chunk that goes on past the end of its ground");
                }

                break;
            }

            default:
                break;
        }
    });

    if (walk.fault) {
        return Refuse(report, walk.faultChunk, walk.fault);
    }

    if (!objectsWhole) {
        return Refuse(report, 0, "objects: a chunk that goes on past the end of the file");
    }

    // A tile without this file has nothing set on it. A file that is there is whole.
    if (!files.objects.empty()) {
        if (!objectsVersion.there || objectsVersion.bytes.size() < sizeof(uint32_t) || Load<uint32_t>(objectsVersion.bytes, 0) != TERRAIN_FILE_VERSION) {
            return Refuse(report, MVER, "objects: not a tile of this version");
        }

        if (objectGrounds != TERRAIN_CHUNKS_PER_TILE) {
            return Refuse(report, MCNK, "objects: a tile without all its grounds");
        }
    }

    // What is seen from far: nothing draws it yet, so nothing of it is held. The file is walked all the same, so
    // that a damaged one refuses its tile, and a chunk nobody knows is said.
    if (!files.farObjects.empty()) {
        const bool farWhole = WalkChunks(files.farObjects, [&](uint32_t tag, Bytes bytes) {
            walk.Check(Layouts::FAR_OBJECTS, tag, bytes, "far objects: a chunk of a size its kind does not have");
        });

        if (walk.fault) {
            return Refuse(report, walk.faultChunk, walk.fault);
        }

        if (!farWhole) {
            return Refuse(report, 0, "far objects: a chunk that goes on past the end of the file");
        }
    }

    const uint32_t weightsShift = weightsScale.there && !weightsScale.bytes.empty() ? Load<uint8_t>(weightsScale.bytes, 0) : 0;

    if (weightsShift > 3) {
        return Refuse(report, MAMP, "textures: weights smaller than the client draws");
    }

    const bool useFlightBounds = flightBounds.there && flightBounds.bytes.size() >= TerrainTile::FLIGHT_BOUNDS_SIZE * sizeof(int16_t);
    const bool hasLiquids = liquids.there && !liquids.bytes.empty();

    if (hasLiquids && liquids.bytes.size() < TERRAIN_CHUNKS_PER_TILE * LIQUID_CHUNK_SIZE) {
        return Refuse(report, MH2O, "root: liquids shorter than their header");
    }

    // The textures are named by number, or by their texts as in an older file of this kind; never by both.
    std::vector<uint32_t> textureAt;
    const size_t textureFileCount = textureFiles.bytes.size() / sizeof(uint32_t);

    if (!textureFileCount) {
        for (size_t at = 0; at < textureNames.bytes.size();) {
            if (!EndsAfter(textureNames.bytes, at)) {
                return Refuse(report, MTEX, "textures: a name that is not closed");
            }

            textureAt.push_back(static_cast<uint32_t>(at));

            while (textureNames.bytes[at] != std::byte(0)) {
                at++;
            }

            at++;
        }
    }

    const size_t textureCount = textureFileCount ? textureFileCount : textureAt.size();
    const size_t heightFileCount = heightFiles.bytes.size() / sizeof(uint32_t);
    const size_t settingCount = textureSettings.bytes.size() / TEXTURE_SETTING_SIZE;
    const size_t textureFlagCount = textureFlags.bytes.size() / sizeof(uint32_t);
    const size_t doodadCount = doodads.bytes.size() / PLACED_DOODAD_SIZE;
    const size_t buildingCount = buildings.bytes.size() / PLACED_BUILDING_SIZE;
    const size_t doodadNameCount = doodadNameAt.bytes.size() / sizeof(uint32_t);
    const size_t buildingNameCount = buildingNameAt.bytes.size() / sizeof(uint32_t);
    const uint32_t side = 64u >> weightsShift;
    const size_t shadowSize = static_cast<size_t>(side) * (side >> 3);

    // Where each thing of the liquids starts: the vertices of one end where the next thing starts.
    std::vector<uint32_t> liquidPlaces;

    if (hasLiquids) {
        for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
            const size_t entry = static_cast<size_t>(i) * LIQUID_CHUNK_SIZE;
            const uint32_t instancesAt = Load<uint32_t>(liquids.bytes, entry);
            const uint32_t count = Load<uint32_t>(liquids.bytes, entry + 4);
            liquidPlaces.push_back(instancesAt);
            liquidPlaces.push_back(Load<uint32_t>(liquids.bytes, entry + 8));

            if (count > MAX_LIQUIDS_PER_CHUNK || instancesAt > liquids.bytes.size() || count > (liquids.bytes.size() - instancesAt) / LIQUID_INSTANCE_SIZE) {
                // MeasureLiquids refuses it below, with its reason.
                continue;
            }

            for (uint32_t l = 0; l < count; l++) {
                const size_t at = instancesAt + static_cast<size_t>(l) * LIQUID_INSTANCE_SIZE;
                liquidPlaces.push_back(Load<uint32_t>(liquids.bytes, at + 16));
                liquidPlaces.push_back(Load<uint32_t>(liquids.bytes, at + 20));
            }
        }

        std::sort(liquidPlaces.begin(), liquidPlaces.end());
    }

    size_t layerCount = 0;
    size_t drawnLayerCount = 0;
    size_t colorCount = 0;
    size_t shadowBytes = 0;
    size_t weightBytes = 0;
    size_t refCount = 0;
    size_t emitterCount = 0;
    size_t predominantHighCount = 0;
    std::vector<LiquidParts> liquidParts;
    LiquidSizes liquidSizes;

    for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
        ModernGround& parts = ground[i];

        if (!parts.there) {
            return Refuse(report, MCNK, "root: a tile without all its grounds");
        }

        if (parts.heights.size() < TERRAIN_HEIGHTS_PER_CHUNK * sizeof(float)) {
            return Refuse(report, MCVT, "root: ground without all its heights");
        }

        if (parts.normals.size() < NORMALS_SIZE) {
            return Refuse(report, MCNR, "root: ground without all its normals");
        }

        if (parts.hasColors && parts.colors.size() < TERRAIN_HEIGHTS_PER_CHUNK * sizeof(uint32_t)) {
            return Refuse(report, MCCV, "root: ground without all its colours");
        }

        if (parts.hasPredominantHigh && parts.predominantHigh.size() < PREDOMINANT_HIGH_ROWS * sizeof(uint16_t)) {
            return Refuse(report, MPTX, "root: ground without all the bits of its main layers");
        }

        parts.layerCount = static_cast<uint32_t>(parts.layers.size() / LAYER_SIZE);
        parts.doodadCount = static_cast<uint32_t>(parts.doodadRefs.size() / sizeof(uint32_t));
        parts.buildingCount = static_cast<uint32_t>(parts.buildingRefs.size() / sizeof(uint32_t));
        parts.emitterCount = Load<uint32_t>(parts.header, 0x5C);

        if (parts.layerCount > MAX_LAYERS_HELD) {
            return Refuse(report, MCLY, "textures: more layers than a chunk can number");
        }

        std::array<uint64_t, MAX_LAYERS_HELD> weight = {};
        uint64_t weighted = 0;

        for (uint32_t layer = 0; layer < parts.layerCount; layer++) {
            const size_t at = static_cast<size_t>(layer) * LAYER_SIZE;
            const uint32_t layerFlags = Load<uint32_t>(parts.layers, at + 4);

            if (Load<uint32_t>(parts.layers, at) >= textureCount) {
                return Refuse(report, MCLY, "textures: a layer with a texture the tile does not have");
            }

            if (!(layerFlags & TerrainLayer::F_HAS_WEIGHTS)) {
                continue;
            }

            if (!parts.hasWeights) {
                return Refuse(report, MCAL, "textures: a layer with weights in ground that has none");
            }

            const uint32_t weightsAt = Load<uint32_t>(parts.layers, at + 8);
            const bool packed = (layerFlags & TerrainLayer::F_WEIGHTS_PACKED) != 0;

            if (const char* reason = WeightsFault(parts.weights, weightsAt, side, map.bigWeights, packed)) {
                return Refuse(report, MCAL, reason);
            }

            if (parts.layerCount > TerrainChunk::MAX_LAYERS) {
                weight[layer] = SumWeights(parts.weights, weightsAt, side, map.bigWeights, packed);
                weighted += weight[layer];
            }
        }

        if (parts.layerCount > TerrainChunk::MAX_LAYERS) {
            // The layers without weights of their own show where the others do not: the lowest one takes what is
            // left of the whole chunk. The heaviest are drawn, in the order the file has them.
            const uint64_t all = static_cast<uint64_t>(side) * side * 0xFF;
            std::array<uint8_t, MAX_LAYERS_HELD> order = {};

            for (uint32_t layer = 0; layer < parts.layerCount; layer++) {
                order[layer] = static_cast<uint8_t>(layer);
            }

            weight[0] = weight[0] ? weight[0] : (all > weighted ? all - weighted : 0);
            std::stable_sort(order.begin(), order.begin() + parts.layerCount, [&](uint8_t a, uint8_t b) { return weight[a] > weight[b]; });
            std::sort(order.begin(), order.begin() + TerrainChunk::MAX_LAYERS);
            std::copy_n(order.begin(), TerrainChunk::MAX_LAYERS, parts.drawn.begin());
            drawnLayerCount += TerrainChunk::MAX_LAYERS;

            if (notes) {
                notes->chunksOverDrawnLayers++;
            }
        }

        for (uint32_t ref = 0; ref < parts.doodadCount; ref++) {
            if (Load<uint32_t>(parts.doodadRefs, static_cast<size_t>(ref) * sizeof(uint32_t)) >= doodadCount) {
                return Refuse(report, MCRD, "objects: a model the tile does not have");
            }
        }

        for (uint32_t ref = 0; ref < parts.buildingCount; ref++) {
            if (Load<uint32_t>(parts.buildingRefs, static_cast<size_t>(ref) * sizeof(uint32_t)) >= buildingCount) {
                return Refuse(report, MCRW, "objects: a building the tile does not have");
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
            return Refuse(report, MCSH, "textures: baked shadows shorter than their square");
        }

        if (hasLiquids) {
            const size_t before = liquidParts.size();
            parts.liquidsAt = before;

            if (const char* reason = MeasureLiquids(liquids.bytes, i, liquidParts, liquidSizes, notes, &liquidPlaces)) {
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
        predominantHighCount += parts.hasPredominantHigh ? PREDOMINANT_HIGH_ROWS : 0;
    }

    // The text of the tile: the names of the textures, of the models and of the buildings an older file of this
    // kind has, each part closed by a zero of its own.
    const size_t doodadNamesBase = textureNames.bytes.size() + 1;
    const size_t buildingNamesBase = doodadNamesBase + doodadNames.bytes.size() + 1;
    const size_t namesSize = buildingNamesBase + buildingNames.bytes.size() + 1;

    Layout layout;
    const size_t chunksAt = AddList<TerrainChunk>(layout, TERRAIN_CHUNKS_PER_TILE);
    const size_t heightsAt = AddList<float>(layout, TERRAIN_CHUNKS_PER_TILE * TERRAIN_HEIGHTS_PER_CHUNK);
    const size_t colorsAt = AddList<CImVector>(layout, colorCount * TERRAIN_HEIGHTS_PER_CHUNK);
    const size_t liquidFloatsAt = AddList<float>(layout, liquidSizes.floats);
    const size_t texturesAt = AddList<TerrainTexture>(layout, textureCount);
    const size_t layersAt = AddList<TerrainLayer>(layout, layerCount + drawnLayerCount);
    const size_t doodadsAt = AddList<DoodadPlacement>(layout, doodadCount);
    const size_t buildingsAt = AddList<BuildingPlacement>(layout, buildingCount);
    const size_t refsAt = AddList<uint32_t>(layout, refCount);
    const size_t liquidsAt = AddList<TerrainLiquid>(layout, liquidParts.size());
    const size_t emittersAt = AddList<TerrainSoundEmitter>(layout, emitterCount);
    const size_t liquidWordsAt = AddList<uint16_t>(layout, liquidSizes.words);
    const size_t predominantHighAt = AddList<uint16_t>(layout, predominantHighCount);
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

    if (!textureNames.bytes.empty()) {
        memcpy(names.data(), textureNames.bytes.data(), textureNames.bytes.size());
    }

    if (!doodadNames.bytes.empty()) {
        memcpy(names.data() + doodadNamesBase, doodadNames.bytes.data(), doodadNames.bytes.size());
    }

    if (!buildingNames.bytes.empty()) {
        memcpy(names.data() + buildingNamesBase, buildingNames.bytes.data(), buildingNames.bytes.size());
    }

    tile->names = names;

    std::span<TerrainTexture> textures = Place<TerrainTexture>(block, texturesAt, textureCount);

    for (size_t i = 0; i < textureCount; i++) {
        TerrainTexture& texture = *new (&textures[i]) TerrainTexture();

        if (textureFileCount) {
            texture.name = TerrainTexture::NO_NAME;
            texture.file = Load<uint32_t>(textureFiles.bytes, i * sizeof(uint32_t));
            texture.heightFile = i < heightFileCount ? Load<uint32_t>(heightFiles.bytes, i * sizeof(uint32_t)) : 0;
        } else {
            texture.name = textureAt[i];
        }

        // The settings carry the flags too; an older file has the flags alone.
        uint32_t flags = i < textureFlagCount ? Load<uint32_t>(textureFlags.bytes, i * sizeof(uint32_t)) : 0;

        if (i < settingCount) {
            const size_t at = i * TEXTURE_SETTING_SIZE;
            flags = Load<uint32_t>(textureSettings.bytes, at);
            texture.heightScale = Load<float>(textureSettings.bytes, at + 4);
            texture.heightOffset = Load<float>(textureSettings.bytes, at + 8);
        }

        texture.flags = flags & TerrainTexture::F_NO_SPECULAR;
        texture.scale = static_cast<float>(1u << ((flags >> TEXTURE_SCALE_SHIFT) & TEXTURE_SCALE_MASK));
    }

    tile->textures = textures;

    const auto nameOf = [](uint32_t nameId, Bytes offsets, size_t offsetCount, Bytes text, size_t base) {
        if (nameId >= offsetCount) {
            return DoodadPlacement::NO_NAME;
        }

        const uint32_t at = Load<uint32_t>(offsets, static_cast<size_t>(nameId) * sizeof(uint32_t));
        return EndsAfter(text, at) ? static_cast<uint32_t>(base + at) : DoodadPlacement::NO_NAME;
    };

    std::span<DoodadPlacement> placedDoodads = Place<DoodadPlacement>(block, doodadsAt, doodadCount);

    for (size_t i = 0; i < doodadCount; i++) {
        const size_t at = i * PLACED_DOODAD_SIZE;
        DoodadPlacement& doodad = *new (&placedDoodads[i]) DoodadPlacement();
        const uint32_t named = Load<uint32_t>(doodads.bytes, at);
        doodad.flags = Load<uint16_t>(doodads.bytes, at + 34);
        doodad.name = DoodadPlacement::NO_NAME;

        if (doodad.flags & DOODAD_BY_NUMBER) {
            doodad.file = named;
        } else {
            doodad.name = nameOf(named, doodadNameAt.bytes, doodadNameCount, doodadNames.bytes, doodadNamesBase);
        }

        doodad.uniqueId = Load<uint32_t>(doodads.bytes, at + 4);
        doodad.position = Load<C3Vector>(doodads.bytes, at + 8);
        doodad.rotation = Load<C3Vector>(doodads.bytes, at + 20);
        doodad.scale = Load<uint16_t>(doodads.bytes, at + 32) * 0.0009765625f;

        if (notes && !doodad.file && doodad.name == DoodadPlacement::NO_NAME) {
            notes->placementsWithoutFile++;
        }
    }

    tile->doodads = placedDoodads;

    std::span<BuildingPlacement> placedBuildings = Place<BuildingPlacement>(block, buildingsAt, buildingCount);

    for (size_t i = 0; i < buildingCount; i++) {
        const size_t at = i * PLACED_BUILDING_SIZE;
        BuildingPlacement& building = *new (&placedBuildings[i]) BuildingPlacement();
        const uint32_t named = Load<uint32_t>(buildings.bytes, at);
        building.flags = Load<uint16_t>(buildings.bytes, at + 56);
        building.name = BuildingPlacement::NO_NAME;

        if (building.flags & PLACED_BUILDING_BY_NUMBER) {
            building.file = named;
        } else {
            building.name = nameOf(named, buildingNameAt.bytes, buildingNameCount, buildingNames.bytes, buildingNamesBase);
        }

        building.uniqueId = Load<uint32_t>(buildings.bytes, at + 4);
        building.position = Load<C3Vector>(buildings.bytes, at + 8);
        building.rotation = Load<C3Vector>(buildings.bytes, at + 20);
        building.extents = Load<CAaBox>(buildings.bytes, at + 32);
        building.doodadSet = Load<uint16_t>(buildings.bytes, at + 58);
        building.nameSet = Load<uint16_t>(buildings.bytes, at + 60);

        if (building.flags & PLACED_BUILDING_SCALED) {
            const uint16_t scale = Load<uint16_t>(buildings.bytes, at + 62);

            // A building of no size is a fault of its record, not a building to hide: it keeps the size of its file.
            building.scale = scale ? scale * 0.0009765625f : 1.0f;
        }

        if (notes && !building.file && building.name == BuildingPlacement::NO_NAME) {
            notes->placementsWithoutFile++;
        }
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
    std::span<TerrainLayer> layers = Place<TerrainLayer>(block, layersAt, layerCount + drawnLayerCount);
    std::span<uint32_t> refs = Place<uint32_t>(block, refsAt, refCount);
    std::span<TerrainLiquid> allLiquids = Place<TerrainLiquid>(block, liquidsAt, liquidParts.size());
    std::span<TerrainSoundEmitter> emitters = Place<TerrainSoundEmitter>(block, emittersAt, emitterCount);
    std::span<float> liquidFloats = Place<float>(block, liquidFloatsAt, liquidSizes.floats);
    std::span<uint8_t> liquidBytes = Place<uint8_t>(block, liquidBytesAt, liquidSizes.bytes);
    std::span<uint16_t> liquidWords = Place<uint16_t>(block, liquidWordsAt, liquidSizes.words);
    std::span<uint16_t> predominantHigh = Place<uint16_t>(block, predominantHighAt, predominantHighCount);

    uint32_t nextLayer = 0;
    uint32_t nextDrawnLayer = static_cast<uint32_t>(layerCount);
    uint32_t nextColors = 0;
    uint32_t nextShadows = 0;
    uint32_t nextWeights = 0;
    uint32_t nextRef = 0;
    uint32_t nextLiquid = 0;
    uint32_t nextEmitter = 0;
    uint32_t nextPredominantHigh = 0;
    size_t nextFloat = 0;
    size_t nextByte = 0;
    size_t nextWord = 0;

    for (uint32_t i = 0; i < TERRAIN_CHUNKS_PER_TILE; i++) {
        const ModernGround& parts = ground[i];
        TerrainChunk& chunk = chunks[i];
        new (&chunk) TerrainChunk();
        const uint32_t flags = Load<uint32_t>(parts.header, 0x00);

        chunk.flags = flags & (TerrainChunk::F_SHADOWS | TerrainChunk::F_IMPASSABLE | TerrainChunk::F_WEIGHTS_COMPLETE);
        chunk.area = Load<uint32_t>(parts.header, 0x34);

        // The eight bytes of the fine holes are a row each, the first cell in the lowest bit: read as one number of
        // the file they are the holes as the client holds them.
        chunk.holes = (flags & GROUND_FINE_HOLES) ? Load<uint64_t>(parts.header, 0x14) : WidenHoles(Load<uint16_t>(parts.header, 0x3C));
        memcpy(chunk.predominantLayer, parts.header.data() + 0x40, sizeof(chunk.predominantLayer));
        memcpy(&chunk.noGrass, parts.header.data() + 0x50, sizeof(chunk.noGrass));
        chunk.baseHeight = Load<float>(parts.header, 0x70);

        memcpy(heights.data() + static_cast<size_t>(i) * TERRAIN_HEIGHTS_PER_CHUNK, parts.heights.data(), TERRAIN_HEIGHTS_PER_CHUNK * sizeof(float));
        memcpy(normals.data() + static_cast<size_t>(i) * NORMALS_SIZE, parts.normals.data(), NORMALS_SIZE);

        if (parts.hasPredominantHigh) {
            chunk.predominantLayerHigh = nextPredominantHigh;
            memcpy(predominantHigh.data() + nextPredominantHigh, parts.predominantHigh.data(), PREDOMINANT_HIGH_ROWS * sizeof(uint16_t));
            nextPredominantHigh += PREDOMINANT_HIGH_ROWS;
        }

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

        chunk.firstDrawnLayer = chunk.firstLayer;
        chunk.drawnLayerCount = chunk.layerCount;

        if (parts.layerCount > TerrainChunk::MAX_LAYERS) {
            chunk.firstDrawnLayer = nextDrawnLayer;
            chunk.drawnLayerCount = TerrainChunk::MAX_LAYERS;

            const uint32_t firstDrawn = nextDrawnLayer;

            for (const uint8_t drawn : parts.drawn) {
                layers[nextDrawnLayer++] = layers[chunk.firstLayer + drawn];
            }

            // The first layer drawn is the base: it shows where the others leave room, what the layers that are not
            // drawn had included. Weights of its own would be taken for those of a layer over a base.
            layers[firstDrawn].flags &= ~static_cast<uint32_t>(TerrainLayer::F_HAS_WEIGHTS | TerrainLayer::F_WEIGHTS_PACKED);
            layers[firstDrawn].weights = 0;
        }

        nextWeights += static_cast<uint32_t>(parts.weights.size());

        // A placement without a file is left out of its chunks: nothing else is lost with it.
        chunk.firstRef = nextRef;

        for (uint32_t ref = 0; ref < parts.doodadCount; ref++) {
            const uint32_t placement = Load<uint32_t>(parts.doodadRefs, static_cast<size_t>(ref) * sizeof(uint32_t));

            if (placedDoodads[placement].file || placedDoodads[placement].name != DoodadPlacement::NO_NAME) {
                refs[nextRef++] = placement;
                chunk.doodadCount++;
            }
        }

        for (uint32_t ref = 0; ref < parts.buildingCount; ref++) {
            const uint32_t placement = Load<uint32_t>(parts.buildingRefs, static_cast<size_t>(ref) * sizeof(uint32_t));

            if (placedBuildings[placement].file || placedBuildings[placement].name != BuildingPlacement::NO_NAME) {
                refs[nextRef++] = placement;
                chunk.buildingCount++;
            }
        }

        chunk.firstEmitter = nextEmitter;
        chunk.emitterCount = parts.emitterCount;

        if (parts.emitterCount) {
            memcpy(static_cast<void*>(emitters.data() + nextEmitter), parts.emitters.data(), parts.emitterCount * sizeof(TerrainSoundEmitter));
            nextEmitter += parts.emitterCount;
        }

        chunk.firstLiquid = nextLiquid;
        chunk.liquidCount = parts.liquidCount;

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
    tile->predominantLayerHigh = predominantHigh;
    tile->refs = refs.first(nextRef);
    tile->liquids = allLiquids;
    tile->emitters = emitters;
    return tile;
}
