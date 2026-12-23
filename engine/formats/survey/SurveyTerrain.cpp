#include "engine/formats/layouts/TerrainChunks.h"
#include "engine/formats/survey/Survey.h"

namespace Formats {

namespace {

using namespace Terrain;

// A cell of a root file: its flags, and its holes in 8 x 8 or in 4 x 4.
constexpr size_t CELL_FLAGS = 0x00;
constexpr size_t CELL_FINE_HOLES = 0x14;
constexpr size_t CELL_COARSE_HOLES = 0x3C;
constexpr uint32_t CELL_FLAG_FINE_HOLES = 0x10000;

// The settings of a texture: flags with the scale in four bits, the scale of the height texture and its offset. The
// two values of a texture that blends without height are 0 and 1.
constexpr size_t TEXTURE_SETTING_SIZE = 16;
constexpr uint32_t TEXTURE_FLAG_SCALE_SHIFT = 4;
constexpr uint32_t TEXTURE_FLAG_SCALE_MASK = 0xF;

// A placed doodad and a placed building: the name or the FileDataID, and the flags that say which; the size of a
// building, where 1024 is 1.
constexpr size_t DOODAD_SIZE = 36;
constexpr size_t DOODAD_FLAGS = 0x22;
constexpr uint16_t DOODAD_FLAG_BY_ID = 0x40;
constexpr size_t BUILDING_SIZE = 64;
constexpr size_t BUILDING_FLAGS = 0x38;
constexpr size_t BUILDING_SCALE = 0x3E;
constexpr uint16_t BUILDING_FLAG_SCALED = 0x4;
constexpr uint16_t BUILDING_FLAG_BY_ID = 0x8;
// A building placed far has the same record without its box.
constexpr size_t FAR_BUILDING_SIZE = 40;
constexpr size_t FAR_BUILDING_FLAGS = 0x20;

// Water: 256 headers of three words, then instances of 24 bytes where the headers say.
constexpr size_t WATER_HEADER_SIZE = 12;
constexpr size_t WATER_INSTANCE_SIZE = 24;
constexpr uint32_t WATER_FIRST_OBJECT = 42;

// The map: eight FileDataIDs for each of its 64 x 64 tiles, and seven in its header after the flags.
constexpr size_t MAP_TILE_IDS = 8;

bool Refuse(ReadReport& report, uint32_t chunk, std::string reason) {
    return report.Refuse(std::move(reason), ReadReport::NOWHERE, chunk);
}

struct Version {
    uint32_t tag = Tag("MVER");
    uint32_t lowest = FILE_VERSION;
    uint32_t highest = FILE_VERSION;
    bool seen = false;

    bool Check(const Chunk& chunk, const ChunkCatalog& catalog, ReadReport& report) {
        if (chunk.tag != this->tag) {
            return true;
        }
        this->seen = true;
        if (chunk.data.size() < sizeof(uint32_t)) {
            return Refuse(report, chunk.tag, std::string(catalog.format) + ": a version of " + std::to_string(chunk.data.size()) + " bytes");
        }
        const uint32_t version = Load<uint32_t>(chunk.data);
        if (version < this->lowest || version > this->highest) {
            return Refuse(report, chunk.tag, std::string(catalog.format) + ": version " + std::to_string(version) + ", and the reader knows " + std::to_string(this->lowest) + " to " + std::to_string(this->highest));
        }
        return true;
    }
};

bool SurveyWater(const Chunk& chunk, Survey& survey, ReadReport& report) {
    const Bytes data = chunk.data;
    if (data.empty()) {
        return true;
    }
    if (data.size() < CELLS_PER_TILE * WATER_HEADER_SIZE) {
        return Refuse(report, chunk.tag, "tile root: the water has fewer than 256 headers");
    }
    // The layers of all cells, counted first: cells that name the same layers again and again would make a small
    // chunk cost any amount of reading, so the layers a chunk names are at most those it has bytes for.
    uint64_t allLayers = 0;
    for (size_t cell = 0; cell < CELLS_PER_TILE; ++cell) {
        allLayers += Load<uint32_t>(data, cell * WATER_HEADER_SIZE + 4);
    }
    if (allLayers * WATER_INSTANCE_SIZE > data.size()) {
        return report.Refuse("tile root: the water names " + std::to_string(allLayers) + " layers, more than its chunk holds", chunk.place, chunk.tag);
    }
    for (size_t cell = 0; cell < CELLS_PER_TILE; ++cell) {
        const uint32_t instancesAt = Load<uint32_t>(data, cell * WATER_HEADER_SIZE);
        const uint32_t layers = Load<uint32_t>(data, cell * WATER_HEADER_SIZE + 4);
        if (layers == 0) {
            continue;
        }
        survey.Raise(Peak::WaterLayersInCell, layers);
        if (!Fits(data.size(), instancesAt, static_cast<uint64_t>(layers) * WATER_INSTANCE_SIZE)) {
            return report.Refuse("tile root: the water of cell " + std::to_string(cell) + " runs past the end of its chunk", chunk.place + cell * WATER_HEADER_SIZE, chunk.tag);
        }
        for (uint32_t layer = 0; layer < layers; ++layer) {
            const size_t at = instancesAt + layer * WATER_INSTANCE_SIZE;
            const uint16_t object = Load<uint16_t>(data, at + 2);
            survey[Fact::WaterInstances] += 1;
            survey[Fact::WaterInstancesByObject] += object >= WATER_FIRST_OBJECT ? 1 : 0;
            survey.liquidTypes[Load<uint16_t>(data, at)] += 1;
            survey.liquidObjects[object] += 1;
        }
    }
    return true;
}

bool SurveyRoot(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    Version version;
    uint64_t cells = 0;
    bool blendMeshes = false;
    if (!WalkCatalog(file, 0, ROOT, &census, report, [&](const Chunk& chunk) {
            if (!version.Check(chunk, ROOT, report)) {
                return false;
            }
            switch (chunk.tag) {
                case Tag("MCNK"): {
                    if (chunk.data.size() < ROOT_CELL_HEADER_SIZE) {
                        return Refuse(report, chunk.tag, "tile root: a cell is shorter than its header");
                    }
                    cells += 1;
                    const uint32_t flags = Load<uint32_t>(chunk.data, CELL_FLAGS);
                    const bool fine = (flags & CELL_FLAG_FINE_HOLES) != 0;
                    survey[Fact::CellsWithFineHolesFlag] += fine ? 1 : 0;
                    survey[Fact::CellsWithFineHoles] += fine && Load<uint64_t>(chunk.data, CELL_FINE_HOLES) != 0 ? 1 : 0;
                    survey[Fact::CellsWithCoarseHoles] += !fine && Load<uint16_t>(chunk.data, CELL_COARSE_HOLES) != 0 ? 1 : 0;
                    return WalkCatalog(chunk.data, ROOT_CELL_HEADER_SIZE, ROOT_CELL, &census, report, [&](const Chunk& inner) {
                        survey[Fact::BlendMeshBatches] += inner.tag == Tag("MCBB") ? inner.data.size() / 20 : 0;
                        return true;
                    }, chunk.place);
                }
                case Tag("MH2O"): return SurveyWater(chunk, survey, report);
                case Tag("MBMH"):
                    blendMeshes = blendMeshes || !chunk.data.empty();
                    survey[Fact::BlendMeshes] += chunk.data.size() / 28;
                    break;
                case Tag("MBNV"): survey[Fact::BlendMeshVertices] += chunk.data.size() / 44; break;
                default: break;
            }
            return true;
        })) {
        return false;
    }
    if (!version.seen) {
        return Refuse(report, Tag("MVER"), "tile root: no version");
    }
    survey[Fact::Tiles] += 1;
    survey[Fact::Cells] += cells;
    survey[Fact::TileCellCountsOff] += cells != CELLS_PER_TILE ? 1 : 0;
    survey[Fact::TilesWithBlendMeshes] += blendMeshes ? 1 : 0;
    return true;
}

bool SurveyTextures(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    Version version;
    uint64_t cells = 0;
    bool height = false;
    if (!WalkCatalog(file, 0, TEXTURES, &census, report, [&](const Chunk& chunk) {
            if (!version.Check(chunk, TEXTURES, report)) {
                return false;
            }
            switch (chunk.tag) {
                case Tag("MCNK"):
                    cells += 1;
                    return WalkCatalog(chunk.data, 0, TEXTURES_CELL, &census, report, [&](const Chunk& inner) {
                        if (inner.tag == Tag("MCLY")) {
                            const uint64_t layers = inner.data.size() / 16;
                            survey[Fact::CellsOverFourLayers] += layers > 4 ? 1 : 0;
                            survey.Raise(Peak::LayersInCell, layers);
                        }
                        return true;
                    }, chunk.place);
                case Tag("MDID"):
                case Tag("MHID"): {
                    const Records<uint32_t> ids(chunk.data);
                    for (size_t i = 0; i < ids.size(); ++i) {
                        survey.Use(ids[i], UseKind::TerrainTexture);
                    }
                    break;
                }
                case Tag("MTXP"):
                    for (size_t at = 0; at + TEXTURE_SETTING_SIZE <= chunk.data.size(); at += TEXTURE_SETTING_SIZE) {
                        const uint32_t flags = Load<uint32_t>(chunk.data, at);
                        const bool withHeight = Load<float>(chunk.data, at + 4) != 0.0f || Load<float>(chunk.data, at + 8) != 1.0f;
                        survey[Fact::TextureSettings] += 1;
                        survey[Fact::TextureSettingsWithHeight] += withHeight ? 1 : 0;
                        survey[Fact::TextureSettingsWithScale] += (flags >> TEXTURE_FLAG_SCALE_SHIFT & TEXTURE_FLAG_SCALE_MASK) != 0 ? 1 : 0;
                        height = height || withHeight;
                    }
                    break;
                default: break;
            }
            return true;
        })) {
        return false;
    }
    if (!version.seen) {
        return Refuse(report, Tag("MVER"), "tile textures: no version");
    }
    survey[Fact::TilesWithHeight] += height ? 1 : 0;
    survey[Fact::TileCellCountsOff] += cells != CELLS_PER_TILE ? 1 : 0;
    return true;
}

void SurveyDoodads(Bytes data, bool far, Survey& survey) {
    for (size_t at = 0; at + DOODAD_SIZE <= data.size(); at += DOODAD_SIZE) {
        const bool byId = (Load<uint16_t>(data, at + DOODAD_FLAGS) & DOODAD_FLAG_BY_ID) != 0;
        survey[far ? Fact::FarDoodadPlacements : Fact::DoodadPlacements] += 1;
        if (byId) {
            survey.Use(Load<uint32_t>(data, at), UseKind::Model);
        } else if (!far) {
            survey[Fact::DoodadPlacementsByName] += 1;
        }
    }
}

bool SurveyObjects(bool far, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    const ChunkCatalog& catalog = far ? FAR_OBJECTS : OBJECTS;
    Version version;
    uint64_t cells = 0;
    if (!WalkCatalog(file, 0, catalog, &census, report, [&](const Chunk& chunk) {
            if (!version.Check(chunk, catalog, report)) {
                return false;
            }
            switch (chunk.tag) {
                case Tag("MCNK"):
                    cells += 1;
                    return far ? true : WalkCatalog(chunk.data, 0, OBJECTS_CELL, &census, report, [](const Chunk&) { return true; }, chunk.place);
                case Tag("MDDF"): SurveyDoodads(chunk.data, false, survey); break;
                case Tag("MLDD"): SurveyDoodads(chunk.data, true, survey); break;
                case Tag("MODF"):
                    for (size_t at = 0; at + BUILDING_SIZE <= chunk.data.size(); at += BUILDING_SIZE) {
                        const uint16_t flags = Load<uint16_t>(chunk.data, at + BUILDING_FLAGS);
                        survey[Fact::BuildingPlacements] += 1;
                        survey[Fact::BuildingPlacementsScaled] += (flags & BUILDING_FLAG_SCALED) != 0 && Load<uint16_t>(chunk.data, at + BUILDING_SCALE) != 1024 ? 1 : 0;
                        if ((flags & BUILDING_FLAG_BY_ID) != 0) {
                            survey.Use(Load<uint32_t>(chunk.data, at), UseKind::Building);
                        } else {
                            survey[Fact::BuildingPlacementsByName] += 1;
                        }
                    }
                    break;
                case Tag("MLMD"):
                    for (size_t at = 0; at + FAR_BUILDING_SIZE <= chunk.data.size(); at += FAR_BUILDING_SIZE) {
                        survey[Fact::FarBuildingPlacements] += 1;
                        if ((Load<uint16_t>(chunk.data, at + FAR_BUILDING_FLAGS) & BUILDING_FLAG_BY_ID) != 0) {
                            survey.Use(Load<uint32_t>(chunk.data, at), UseKind::Building);
                        }
                    }
                    break;
                default: break;
            }
            return true;
        })) {
        return false;
    }
    if (!version.seen) {
        return Refuse(report, Tag("MVER"), std::string(catalog.format) + ": no version");
    }
    survey[Fact::TileCellCountsOff] += !far && cells != CELLS_PER_TILE ? 1 : 0;
    return true;
}

bool SurveyMap(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    Version version;
    if (!WalkCatalog(file, 0, MAP, &census, report, [&](const Chunk& chunk) {
            if (!version.Check(chunk, MAP, report)) {
                return false;
            }
            if (chunk.tag == Tag("MAID")) {
                static constexpr UseKind KINDS[MAP_TILE_IDS] = { UseKind::Tile, UseKind::Tile, UseKind::Tile, UseKind::Tile, UseKind::Tile, UseKind::MapTexture, UseKind::MapTexture, UseKind::MapTexture };
                const Records<uint32_t> ids(chunk.data);
                for (size_t i = 0; i < ids.size(); ++i) {
                    survey.Use(ids[i], KINDS[i % MAP_TILE_IDS]);
                }
            } else if (chunk.tag == Tag("MPHD")) {
                static constexpr UseKind KINDS[] = { UseKind::MapPart, UseKind::MapPart, UseKind::MapPart, UseKind::MapPart, UseKind::MapTextures, UseKind::LowMap, UseKind::MapPhysics };
                for (size_t i = 0; i < 7; ++i) {
                    survey.Use(Load<uint32_t>(chunk.data, 4 + i * 4), KINDS[i]);
                }
            }
            return true;
        })) {
        return false;
    }
    return version.seen ? true : Refuse(report, Tag("MVER"), "map: no version");
}

bool SurveyPlain(const ChunkCatalog& catalog, Version version, Bytes file, ChunkCensus& census, ReadReport& report) {
    if (!WalkCatalog(file, 0, catalog, &census, report, [&](const Chunk& chunk) { return version.Check(chunk, catalog, report); })) {
        return false;
    }
    return version.seen ? true : Refuse(report, version.tag, std::string(catalog.format) + ": no version");
}

} // namespace

bool SurveyTerrain(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    switch (kind) {
        case FileKind::TileRoot: {
            // A file with the name of a root whose second chunk is the header of the distance terrain is one of those.
            ChunkWalk walk(file);
            Chunk first, second;
            if (walk.Next(first) && walk.Next(second) && second.tag == Tag("MLHD")) {
                return SurveyPlain(LOD, {}, file, census, report);
            }
            return SurveyRoot(file, census, survey, report);
        }
        case FileKind::TileTextures: return SurveyTextures(file, census, survey, report);
        case FileKind::TileObjects: return SurveyObjects(false, file, census, survey, report);
        case FileKind::TileFarObjects: return SurveyObjects(true, file, census, survey, report);
        case FileKind::TileLod: return SurveyPlain(LOD, {}, file, census, report);
        case FileKind::Map: return SurveyMap(file, census, survey, report);
        case FileKind::LowMap: return SurveyPlain(LOW_MAP, {}, file, census, report);
        case FileKind::MapOcclusion: return SurveyPlain(MAP_OCCLUSION, {}, file, census, report);
        // The lights of a map: version 18 is a file with its version alone, 20 the one with lights.
        case FileKind::MapLights: return SurveyPlain(MAP_LIGHTS, { Tag("MVER"), 18, 20 }, file, census, report);
        case FileKind::MapFogs: return SurveyPlain(MAP_FOGS, { Tag("MVER"), 1, 2 }, file, census, report);
        case FileKind::MapParticulates: return SurveyPlain(MAP_PARTICULATES, { Tag("MVER"), 3, 4 }, file, census, report);
        case FileKind::MapPreload: return SurveyPlain(MAP_PRELOAD, { Tag("MVER"), 1, 1 }, file, census, report);
        case FileKind::MapTextures: return SurveyPlain(MAP_TEXTURES, { Tag("TXVR"), 0, 1 }, file, census, report);
        default: return Refuse(report, 0, "not a terrain file");
    }
}

} // namespace Formats
