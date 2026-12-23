#ifndef ENGINE_FORMATS_SURVEY_SURVEY_H
#define ENGINE_FORMATS_SURVEY_SURVEY_H

#include "engine/formats/Chunks.h"

#include <array>
#include <map>
#include <string_view>
#include <vector>

/**
 * The first reading of the modern files: the walk of their chunks with sizes and counts checked, the files they name
 * by FileDataID, and counts of what they use. It fills no structure of the world: the readers of buildings, terrain
 * and models come after it, each in its own folder, and take its place file kind by file kind. What stays is the
 * rule: a reader walks a catalog, so every chunk it meets is counted, and a damaged file is refused whole.
 */
namespace Formats {

enum class FileKind : uint8_t {
    Unknown,
    Table,
    BuildingRoot,
    BuildingGroup,
    BuildingLowGroup, ///< a group of a lower level of detail
    TileRoot,
    TileTextures,
    TileObjects,
    TileFarObjects,
    TileLod,
    Map,
    LowMap,
    MapOcclusion,
    MapLights,
    MapFogs,
    MapParticulates,
    MapPreload,
    MapTextures,
    Model,
    Skin,
    Skeleton,
    Animation,
    BoneSet,
    Physics,
    Count,
};

const char* FileKindName(FileKind kind);
/// The kind the name of a file gives, in any letter case; Unknown for a file that is none of them.
FileKind FileKindOf(std::string_view name);

/// What a file is named for by another file.
enum class UseKind : uint8_t { Model, Texture, Building, BuildingGroup, Skin, Animation, Skeleton, BoneSet, Physics, Tile, MapPart, MapTextures, LowMap, MapPhysics, TerrainTexture, BuildingTexture, MapTexture, BuildingModel, Count };

const char* UseKindName(UseKind kind);
/// The extension of the fallback name of such a file.
const char* UseKindExtension(UseKind kind);

struct FileUse {
    uint32_t id;
    UseKind kind;
};

/// A count over all files. The text of each is in FactName.
enum class Fact : uint16_t {
    // Terrain
    Tiles, Cells, CellsWithFineHolesFlag, CellsWithFineHoles, CellsWithCoarseHoles, TextureSettings, TextureSettingsWithHeight, TextureSettingsWithScale, TilesWithHeight,
    BuildingPlacements, BuildingPlacementsScaled, BuildingPlacementsByName, DoodadPlacements, DoodadPlacementsByName, FarBuildingPlacements, FarDoodadPlacements,
    WaterInstances, WaterInstancesByObject, TilesWithBlendMeshes, BlendMeshes, BlendMeshBatches, BlendMeshVertices, CellsOverFourLayers, TileCellCountsOff,
    // Buildings
    Roots, RootsWithTextureNames, Materials, RootsWithNewLights, NewLights, Lights, RootsWithAmbientVolumes, RootHeaderCountsOff,
    Groups, GroupBatches, GroupBatchesWideMaterial, GroupsTwoCoordinates, GroupsThreeCoordinates, GroupsFourCoordinates, GroupsTwoColours, GroupsLayerColours, GroupsWideIndices,
    GroupsWideFaces, GroupsWithPointLights, GroupBatchCountsOff, GroupsFlaggedTwoCoordinates, GroupsFlaggedThreeCoordinates, GroupsFlaggedTwoColours,
    LowGroups, LowGroupBatches, LowGroupBatchesWideMaterial,
    // Models
    Models, ModelsWithoutChunks, ModelsOver256Bones, ModelsOver65535Vertices, ModelVertices, ModelsWithParticles, Particles, ParticlesSeveralTextures, ModelsWithRibbons, Ribbons,
    RibbonsSeveralTextures, MaterialsBlend7, ModelTextureCountsOff, ModelsWithSkeleton,
    Skins, SkinsOver65535Indices, SkinsWithHighStarts, SkinsWithVertexStart, SkinsWithHighVertexStart, Sections, SectionsOver75Bones, SectionsStartingHigh, Batches, BatchesWithEffect, BatchesTwoTextures, BatchesThreeTextures,
    BatchesMoreTextures,
    Skeletons, Animations, AnimationsWithoutChunks, BoneSets,
    Count,
};

/// A largest value over all files.
enum class Peak : uint8_t { BonesInModel, BonesInSkeleton, VerticesInModel, VerticesInSkin, IndicesInSkin, BonesInSection, FacesInGroup, VerticesInGroup, LayersInCell, TexturesInBatch, WaterLayersInCell, Count };

const char* FactName(Fact fact);
const char* PeakName(Peak peak);

struct Survey {
    std::array<uint64_t, static_cast<size_t>(Fact::Count)> facts{};
    std::array<uint64_t, static_cast<size_t>(Peak::Count)> peaks{};
    std::map<uint32_t, uint64_t> buildingShaders; ///< materials by shader
    std::map<uint32_t, uint64_t> groupFlags2;     ///< groups by each bit of their second flags
    std::map<uint32_t, uint64_t> liquidTypes;     ///< water instances by type
    std::map<uint32_t, uint64_t> liquidObjects;   ///< water instances by object, or by vertex format under 42
    std::map<uint32_t, uint64_t> modelVersions;
    std::vector<FileUse> uses;

    uint64_t& operator[](Fact fact) { return this->facts[static_cast<size_t>(fact)]; }
    uint64_t operator[](Fact fact) const { return this->facts[static_cast<size_t>(fact)]; }
    void Raise(Peak peak, uint64_t value) {
        uint64_t& held = this->peaks[static_cast<size_t>(peak)];
        held = value > held ? value : held;
    }
    void Use(uint32_t id, UseKind kind) {
        if (id != 0) {
            this->uses.push_back({ id, kind });
        }
    }
    void Merge(const Survey& other);
};

/// Reads one file of a kind other than Table. False when it is refused: the report has the chunk and the reason, and
/// nothing of the file is counted in the survey (its chunks walked before the fault stay in the census).
bool SurveyFile(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report);

// One reader for each family, in its own file: the readers that fill the structures of the world replace them.
bool SurveyBuilding(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report);
bool SurveyTerrain(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report);
bool SurveyModel(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report);

} // namespace Formats

#endif
