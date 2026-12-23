#include "engine/formats/survey/Survey.h"

#include <string>

namespace Formats {

namespace {

constexpr const char* FILE_KIND_NAMES[] = {
    "unknown", "table (db2)", "building root (wmo)", "building group (wmo)", "building group of a lower level (wmo)", "tile root (adt)", "tile textures (tex0.adt)", "tile objects (obj0.adt)",
    "tile far objects (obj1.adt)", "tile distance terrain (lod.adt)", "map (wdt)", "low-detail map (wdl)", "map occlusion (_occ.wdt)", "map lights (_lgt.wdt)", "map fogs (_fogs.wdt)",
    "map particulates (_mpv.wdt)", "map preload (_preload.wdt)", "map textures (tex)", "model (m2)", "skin", "skeleton (skel)", "animation (anim)", "bone set (bone)", "physics (phys)",
};
static_assert(sizeof(FILE_KIND_NAMES) / sizeof(FILE_KIND_NAMES[0]) == static_cast<size_t>(FileKind::Count));

constexpr const char* USE_KIND_NAMES[] = { "model on terrain", "texture of a model", "building", "building group", "skin", "animation", "skeleton", "bone set", "physics", "tile", "map part", "map textures", "low-detail map", "map physics", "texture of terrain", "texture of a building", "texture of a map", "model in a building" };
constexpr const char* USE_KIND_EXTENSIONS[] = { "m2", "blp", "wmo", "wmo", "skin", "anim", "skel", "bone", "phys", "adt", "wdt", "tex", "wdl", "pd4", "blp", "blp", "blp", "m2" };
static_assert(sizeof(USE_KIND_NAMES) / sizeof(USE_KIND_NAMES[0]) == static_cast<size_t>(UseKind::Count));
static_assert(sizeof(USE_KIND_EXTENSIONS) / sizeof(USE_KIND_EXTENSIONS[0]) == static_cast<size_t>(UseKind::Count));

constexpr const char* FACT_NAMES[] = {
    "tiles", "cells", "cells flagged for 8 x 8 holes", "cells with 8 x 8 holes", "cells with 4 x 4 holes", "texture settings", "texture settings with blending by height", "texture settings with a scale",
    "tiles with blending by height",
    "building placements", "building placements at a size other than 1", "building placements by name", "doodad placements", "doodad placements by name", "far building placements",
    "far doodad placements",
    "water instances", "water instances by LiquidObject", "tiles with blend meshes", "blend meshes", "blend mesh batches", "blend mesh vertices", "cells with more than four layers",
    "tile files without 256 cells",
    "building roots", "building roots with texture names", "materials", "building roots with new lights (MNLD)", "new lights (MNLD)", "lights (MOLT)", "building roots with ambient volumes",
    "building roots whose header counts differ from their chunks",
    "groups", "batches", "batches with a 16-bit material", "groups with a second set of coordinates", "groups with a third set", "groups with a fourth set", "groups with a second set of colours",
    "groups with layer colours (MOC2)", "groups with 32-bit indices (MOVX)", "groups with wide faces (MPY2)", "groups with point lights (MOLP)", "groups whose header batch counts differ from their batches",
    "groups whose flags say a second set of coordinates", "groups whose flags say a third set of coordinates", "groups whose flags say a second set of colours",
    "groups of a lower level", "batches of the lower levels", "batches of the lower levels with a 16-bit material",
    "models", "models without chunks", "models over 256 bones", "models over 65,535 vertices", "model vertices", "models with particle emitters", "particle emitters",
    "particle emitters with several textures", "models with ribbons", "ribbons", "ribbons with several textures", "materials with blend mode 7",
    "models whose texture ids do not match their textures", "models with a skeleton file",
    "skins", "skins over 65,535 indices", "skins with a section that starts past index 65,535", "skins of a lower level (their vertices start inside the model)", "skins whose vertices start past vertex 65,535", "sections", "sections over 75 bones", "sections that start past index 65,535", "batches of skins",
    "batches with a modern effect number", "batches with two textures", "batches with three textures", "batches with more textures",
    "skeletons", "animations", "animations without chunks", "bone sets",
};
static_assert(sizeof(FACT_NAMES) / sizeof(FACT_NAMES[0]) == static_cast<size_t>(Fact::Count));

constexpr const char* PEAK_NAMES[] = { "most bones in a model", "most bones in a skeleton file", "most vertices in a model", "most vertices in a skin", "most indices in a skin", "most bones in a section",
                                       "most faces in a group", "most vertices in a group", "most layers in a cell", "most textures in a batch", "most layers of water in a cell" };
static_assert(sizeof(PEAK_NAMES) / sizeof(PEAK_NAMES[0]) == static_cast<size_t>(Peak::Count));

bool EndsWith(std::string_view name, std::string_view suffix) {
    if (name.size() < suffix.size()) {
        return false;
    }
    for (size_t i = 0; i < suffix.size(); ++i) {
        char letter = name[name.size() - suffix.size() + i];
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
        if (letter != suffix[i]) {
            return false;
        }
    }
    return true;
}

bool Digits(std::string_view text) {
    for (const char letter : text) {
        if (letter < '0' || letter > '9') {
            return false;
        }
    }
    return !text.empty();
}

} // namespace

const char* FileKindName(FileKind kind) { return FILE_KIND_NAMES[static_cast<size_t>(kind)]; }
const char* UseKindName(UseKind kind) { return USE_KIND_NAMES[static_cast<size_t>(kind)]; }
const char* UseKindExtension(UseKind kind) { return USE_KIND_EXTENSIONS[static_cast<size_t>(kind)]; }
const char* FactName(Fact fact) { return FACT_NAMES[static_cast<size_t>(fact)]; }
const char* PeakName(Peak peak) { return PEAK_NAMES[static_cast<size_t>(peak)]; }

FileKind FileKindOf(std::string_view name) {
    static constexpr struct {
        std::string_view suffix;
        FileKind kind;
    } SUFFIXES[] = {
        { ".db2", FileKind::Table },           { "_tex0.adt", FileKind::TileTextures },     { "_obj0.adt", FileKind::TileObjects },    { "_obj1.adt", FileKind::TileFarObjects },
        { "_lod.adt", FileKind::TileLod },     { "_tex1.adt", FileKind::Unknown },          { ".adt", FileKind::TileRoot },            { "_occ.wdt", FileKind::MapOcclusion },
        { "_lgt.wdt", FileKind::MapLights },   { "_fogs.wdt", FileKind::MapFogs },          { "_mpv.wdt", FileKind::MapParticulates }, { "_preload.wdt", FileKind::MapPreload },
        { ".wdt", FileKind::Map },             { ".wdl", FileKind::LowMap },                { ".tex", FileKind::MapTextures },         { ".m2", FileKind::Model },
        { ".skin", FileKind::Skin },           { ".skel", FileKind::Skeleton },             { ".anim", FileKind::Animation },          { ".bone", FileKind::BoneSet },
    };
    for (const auto& entry : SUFFIXES) {
        if (EndsWith(name, entry.suffix)) {
            return entry.kind;
        }
    }
    if (EndsWith(name, ".wmo")) {
        // name_NNN_lodN.wmo is a group of a lower level, name_NNN.wmo a group, another name a root.
        const std::string_view stem = name.substr(0, name.size() - 4);
        if (stem.size() >= 9 && EndsWith(stem.substr(0, stem.size() - 1), "_lod") && Digits(stem.substr(stem.size() - 1)) && stem[stem.size() - 9] == '_' && Digits(stem.substr(stem.size() - 8, 3))) {
            return FileKind::BuildingLowGroup;
        }
        if (stem.size() >= 4 && stem[stem.size() - 4] == '_' && Digits(stem.substr(stem.size() - 3))) {
            return FileKind::BuildingGroup;
        }
        return FileKind::BuildingRoot;
    }
    return FileKind::Unknown;
}

void Survey::Merge(const Survey& other) {
    for (size_t i = 0; i < this->facts.size(); ++i) {
        this->facts[i] += other.facts[i];
    }
    for (size_t i = 0; i < this->peaks.size(); ++i) {
        this->peaks[i] = other.peaks[i] > this->peaks[i] ? other.peaks[i] : this->peaks[i];
    }
    const auto add = [](std::map<uint32_t, uint64_t>& mine, const std::map<uint32_t, uint64_t>& theirs) {
        for (const auto& [key, count] : theirs) {
            mine[key] += count;
        }
    };
    add(this->buildingShaders, other.buildingShaders);
    add(this->groupFlags2, other.groupFlags2);
    add(this->liquidTypes, other.liquidTypes);
    add(this->liquidObjects, other.liquidObjects);
    add(this->modelVersions, other.modelVersions);
    this->uses.insert(this->uses.end(), other.uses.begin(), other.uses.end());
}

bool SurveyFile(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    // A file is counted whole or not at all: it is read into a survey of its own, merged when the file is accepted.
    Survey own;
    bool read = false;
    switch (kind) {
        case FileKind::BuildingRoot:
        case FileKind::BuildingGroup:
        case FileKind::BuildingLowGroup:
            read = SurveyBuilding(kind, file, census, own, report);
            break;
        case FileKind::TileRoot:
        case FileKind::TileTextures:
        case FileKind::TileObjects:
        case FileKind::TileFarObjects:
        case FileKind::TileLod:
        case FileKind::Map:
        case FileKind::LowMap:
        case FileKind::MapOcclusion:
        case FileKind::MapLights:
        case FileKind::MapFogs:
        case FileKind::MapParticulates:
        case FileKind::MapPreload:
        case FileKind::MapTextures:
            read = SurveyTerrain(kind, file, census, own, report);
            break;
        case FileKind::Model:
        case FileKind::Skin:
        case FileKind::Skeleton:
        case FileKind::Animation:
        case FileKind::BoneSet:
            read = SurveyModel(kind, file, census, own, report);
            break;
        default:
            report.Refuse(std::string(FileKindName(kind)) + ": this kind of file has no reader");
            break;
    }
    if (read) {
        survey.Merge(own);
    } else {
        report.Refuse("refused without a reason");
    }
    return read;
}

} // namespace Formats
