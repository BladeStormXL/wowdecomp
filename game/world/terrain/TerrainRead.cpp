#include "game/world/terrain/TerrainRead.h"
#include "game/world/terrain/TerrainReadParts.h"

// See TerrainRead.h.

using namespace TerrainReadParts;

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
        case MAID:
        case MWMO:
        case MODF:
            return ChunkUse::Held;

        // The client finds no path itself.
        case MANM:
            return ChunkUse::NotNeeded;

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

        // The level of the sea and what is seen from far in the newer files: nothing reads them yet.
        case MAOE:
        case MLDD:
        case MLDX:
        case MLMD:
        case MLMX:
        case MLMB:
            return ChunkUse::NotNeeded;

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
        new (&textures[i]) TerrainTexture();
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
        chunk.firstDrawnLayer = chunk.firstLayer;
        chunk.drawnLayerCount = chunk.layerCount;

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

    if (building.flags & PLACED_BUILDING_SCALED) {
        const uint16_t scale = Load<uint16_t>(in, 62);
        building.scale = scale ? scale * 0.0009765625f : 1.0f;
    }
}

std::unique_ptr<TerrainMap> ReadTerrainMap(Bytes file, ReadReport& report) {
    report = ReadReport();
    Found version, header, tiles, tileFiles, buildingName, building;

    const bool whole = WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        switch (tag) {
            case MVER: version.Set(bytes, file.data()); break;
            case MPHD: header.Set(bytes, file.data()); break;
            case MAIN: tiles.Set(bytes, file.data()); break;
            case MAID: tileFiles.Set(bytes, file.data()); break;
            case MWMO: buildingName.Set(bytes, file.data()); break;
            case MODF: building.Set(bytes, file.data()); break;

            default:
                if (!report.unknownChunk && TerrainMapChunkUse(tag) == ChunkUse::Unknown) {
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

    // A map with the list of the numbers of its files names them all so: a tile is then there when it has ground.
    if (tileFiles.there) {
        if (tileFiles.bytes.size() < TERRAIN_TILES_PER_MAP * MAP_TILE_FILES_SIZE) {
            return Refuse(report, MAID, "a map without the files of all its tiles");
        }

        map->filesByNumber = true;
    }

    for (uint32_t i = 0; i < TERRAIN_TILES_PER_MAP; i++) {
        map->tiles[i] = (Load<uint32_t>(tiles.bytes, static_cast<size_t>(i) * 8) & 0x1) != 0;

        if (map->filesByNumber) {
            const size_t at = static_cast<size_t>(i) * MAP_TILE_FILES_SIZE;
            TerrainMap::TileFiles& ids = map->tileFiles[i];
            ids.root = Load<uint32_t>(tileFiles.bytes, at);
            ids.objects = Load<uint32_t>(tileFiles.bytes, at + 4);
            ids.farObjects = Load<uint32_t>(tileFiles.bytes, at + 8);
            ids.textures = Load<uint32_t>(tileFiles.bytes, at + 12);
            ids.coarseGround = Load<uint32_t>(tileFiles.bytes, at + 16);
            ids.farPicture = Load<uint32_t>(tileFiles.bytes, at + 20);
            ids.farNormals = Load<uint32_t>(tileFiles.bytes, at + 24);
            map->tiles[i] = map->tiles[i] && ids.root != 0;
        }
    }

    if (map->flags & TerrainMap::F_GLOBAL_BUILDING) {
        if (!building.there || building.bytes.size() < PLACED_BUILDING_SIZE) {
            return Refuse(report, MODF, "a map of one building without its place");
        }

        FillBuilding(map->globalBuilding, building.bytes);

        if (map->globalBuilding.flags & PLACED_BUILDING_BY_NUMBER) {
            map->globalBuilding.file = Load<uint32_t>(building.bytes, 0);
            map->globalBuilding.name = BuildingPlacement::NO_NAME;
        } else {
            if (!buildingName.there || buildingName.bytes.size() >= sizeof(map->globalBuildingName) || !EndsAfter(buildingName.bytes, 0)) {
                return Refuse(report, MWMO, "a map of one building without its name");
            }

            memcpy(map->globalBuildingName, buildingName.bytes.data(), buildingName.bytes.size());
        }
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
        // The level of the sea of a newer file lies between the heights of a tile and its holes.
        const bool followsHeights = afterHeights;
        afterHeights = afterHeights && tag == MAOE;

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
                if (!report.unknownChunk && LowDetailTerrainChunkUse(tag) == ChunkUse::Unknown) {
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
