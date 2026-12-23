#include "engine/formats/layouts/BuildingChunks.h"
#include "engine/formats/survey/Survey.h"

namespace Formats {

namespace {

using namespace Buildings;

bool Refuse(ReadReport& report, uint32_t chunk, std::string reason) {
    return report.Refuse(std::move(reason), ReadReport::NOWHERE, chunk);
}

bool SurveyRoot(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    Bytes header, materials, textureNames, groupInfo, groupIds, doodadIds, doodadDefs, doodadSets, portals, lights, newLights, skybox;
    bool hasVersion = false, hasAmbientVolumes = false;
    const bool walked = WalkCatalog(file, 0, ROOT, &census, report, [&](const Chunk& chunk) {
        switch (chunk.tag) {
            case Tag("MVER"):
                hasVersion = true;
                if (Load<uint32_t>(chunk.data) != FILE_VERSION) {
                    return Refuse(report, chunk.tag, "building root: version " + std::to_string(Load<uint32_t>(chunk.data)) + ", and the reader knows " + std::to_string(FILE_VERSION));
                }
                break;
            case Tag("MOHD"): header = chunk.data; break;
            case Tag("MOMT"): materials = chunk.data; break;
            case Tag("MOTX"): textureNames = chunk.data; break;
            case Tag("MOGI"): groupInfo = chunk.data; break;
            case Tag("GFID"): groupIds = chunk.data; break;
            case Tag("MODI"): doodadIds = chunk.data; break;
            case Tag("MODD"): doodadDefs = chunk.data; break;
            case Tag("MODS"): doodadSets = chunk.data; break;
            case Tag("MOPT"): portals = chunk.data; break;
            case Tag("MOLT"): lights = chunk.data; break;
            case Tag("MNLD"): newLights = chunk.data; break;
            case Tag("MOSI"): skybox = chunk.data; break;
            case Tag("MAVG"):
            case Tag("MAVD"): hasAmbientVolumes = hasAmbientVolumes || !chunk.data.empty(); break;
            default: break;
        }
        return true;
    });
    if (!walked) {
        return false;
    }
    if (!hasVersion || header.empty()) {
        return Refuse(report, Tag("MOHD"), "building root: no version or no header");
    }

    survey[Fact::Roots] += 1;
    const uint32_t groups = Load<uint32_t>(header, HEADER_GROUPS);
    const uint32_t levels = Load<uint16_t>(header, HEADER_LEVELS);
    // The counts of the header against the chunks they count. A reader sizes its lists from the chunks; a header that
    // says otherwise is told, not followed.
    const bool countsOff = materials.size() / MATERIAL_SIZE != Load<uint32_t>(header, HEADER_TEXTURES) || groupInfo.size() / 32 != groups || portals.size() / 20 != Load<uint32_t>(header, HEADER_PORTALS) ||
                           doodadDefs.size() / 40 != Load<uint32_t>(header, HEADER_DOODAD_DEFS) || doodadSets.size() / 32 != Load<uint32_t>(header, HEADER_DOODAD_SETS) ||
                           (!groupIds.empty() && groupIds.size() / 4 != static_cast<uint64_t>(groups) * (levels > 1 ? levels : 1));
    survey[Fact::RootHeaderCountsOff] += countsOff ? 1 : 0;

    // Without a block of names, the textures of a material are FileDataIDs.
    const bool byName = !textureNames.empty();
    survey[Fact::RootsWithTextureNames] += byName ? 1 : 0;
    const Records<std::array<uint32_t, 16>> materialList(materials);
    survey[Fact::Materials] += materialList.size();
    for (size_t i = 0; i < materialList.size(); ++i) {
        const Bytes material = materials.subspan(i * MATERIAL_SIZE, MATERIAL_SIZE);
        const uint32_t shader = Load<uint32_t>(material, MATERIAL_SHADER);
        survey.buildingShaders[shader] += 1;
        if (byName) {
            continue;
        }
        for (const size_t at : MATERIAL_TEXTURES) {
            survey.Use(Load<uint32_t>(material, at), UseKind::BuildingTexture);
        }
        if (shader == MATERIAL_SHADER_NINE_TEXTURES) {
            for (const size_t at : MATERIAL_MORE_TEXTURES) {
                survey.Use(Load<uint32_t>(material, at), UseKind::BuildingTexture);
            }
        }
    }
    const Records<uint32_t> groupFiles(groupIds);
    for (size_t i = 0; i < groupFiles.size(); ++i) {
        survey.Use(groupFiles[i], UseKind::BuildingGroup);
    }
    const Records<uint32_t> doodadFiles(doodadIds);
    for (size_t i = 0; i < doodadFiles.size(); ++i) {
        survey.Use(doodadFiles[i], UseKind::BuildingModel);
    }
    if (skybox.size() >= 4) {
        survey.Use(Load<uint32_t>(skybox), UseKind::BuildingModel);
    }
    survey[Fact::Lights] += lights.size() / 48;
    survey[Fact::NewLights] += newLights.size() / 184;
    survey[Fact::RootsWithNewLights] += newLights.empty() ? 0 : 1;
    survey[Fact::RootsWithAmbientVolumes] += hasAmbientVolumes ? 1 : 0;
    return true;
}

bool SurveyGroup(bool lowLevel, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    Bytes group;
    uint64_t groupPlace = 0;
    bool hasVersion = false;
    if (!WalkCatalog(file, 0, GROUP_TOP, &census, report, [&](const Chunk& chunk) {
            if (chunk.tag == Tag("MVER")) {
                hasVersion = true;
                if (Load<uint32_t>(chunk.data) != FILE_VERSION) {
                    return Refuse(report, chunk.tag, "building group: version " + std::to_string(Load<uint32_t>(chunk.data)) + ", and the reader knows " + std::to_string(FILE_VERSION));
                }
            } else if (chunk.tag == Tag("MOGP")) {
                group = chunk.data;
                groupPlace = chunk.place;
            }
            return true;
        })) {
        return false;
    }
    if (!hasVersion || group.size() < GROUP_HEADER_SIZE) {
        return Refuse(report, Tag("MOGP"), "building group: no version, or no group chunk with its whole header");
    }

    uint64_t batches = 0, wideBatches = 0, coordinateSets = 0, colourSets = 0, faces = 0, vertices = 0;
    bool layerColours = false, wideIndices = false, wideFaces = false, pointLights = false;
    if (!WalkCatalog(group, GROUP_HEADER_SIZE, GROUP, &census, report, [&](const Chunk& chunk) {
            switch (chunk.tag) {
                case Tag("MOBA"):
                    batches += chunk.data.size() / 24;
                    for (size_t at = 0; at + 24 <= chunk.data.size(); at += 24) {
                        wideBatches += (Load<uint8_t>(chunk.data, at + BATCH_FLAGS) & BATCH_FLAG_WIDE_MATERIAL) != 0 ? 1 : 0;
                    }
                    break;
                case Tag("MOTV"): coordinateSets += 1; break;
                case Tag("MOCV"): colourSets += 1; break;
                case Tag("MOC2"): layerColours = true; break;
                case Tag("MOVX"): wideIndices = true; break;
                case Tag("MOPY"): faces = chunk.data.size() / 2; break;
                case Tag("MPY2"):
                    wideFaces = true;
                    faces = chunk.data.size() / 4;
                    break;
                case Tag("MOVT"): vertices = chunk.data.size() / 12; break;
                case Tag("MOLP"): pointLights = pointLights || !chunk.data.empty(); break;
                default: break;
            }
            return true;
        }, groupPlace)) {
        return false;
    }

    if (lowLevel) {
        survey[Fact::LowGroups] += 1;
        survey[Fact::LowGroupBatches] += batches;
        survey[Fact::LowGroupBatchesWideMaterial] += wideBatches;
        return true;
    }
    survey[Fact::Groups] += 1;
    survey[Fact::GroupBatches] += batches;
    survey[Fact::GroupBatchesWideMaterial] += wideBatches;
    survey[Fact::GroupsTwoCoordinates] += coordinateSets >= 2 ? 1 : 0;
    survey[Fact::GroupsThreeCoordinates] += coordinateSets >= 3 ? 1 : 0;
    survey[Fact::GroupsFourCoordinates] += coordinateSets >= 4 ? 1 : 0;
    survey[Fact::GroupsTwoColours] += colourSets >= 2 ? 1 : 0;
    survey[Fact::GroupsLayerColours] += layerColours ? 1 : 0;
    survey[Fact::GroupsWideIndices] += wideIndices ? 1 : 0;
    survey[Fact::GroupsWideFaces] += wideFaces ? 1 : 0;
    survey[Fact::GroupsWithPointLights] += pointLights ? 1 : 0;
    survey.Raise(Peak::FacesInGroup, faces);
    survey.Raise(Peak::VerticesInGroup, vertices);
    const uint64_t headerBatches = static_cast<uint64_t>(Load<uint16_t>(group, GROUP_HEADER_BATCH_COUNTS)) + Load<uint16_t>(group, GROUP_HEADER_BATCH_COUNTS + 2) + Load<uint16_t>(group, GROUP_HEADER_BATCH_COUNTS + 4);
    survey[Fact::GroupBatchCountsOff] += headerBatches != batches ? 1 : 0;
    const uint32_t flags = Load<uint32_t>(group, GROUP_HEADER_FLAGS);
    survey[Fact::GroupsFlaggedTwoCoordinates] += (flags & GROUP_FLAG_TWO_COORDINATES) != 0 ? 1 : 0;
    survey[Fact::GroupsFlaggedThreeCoordinates] += (flags & GROUP_FLAG_THREE_COORDINATES) != 0 ? 1 : 0;
    survey[Fact::GroupsFlaggedTwoColours] += (flags & GROUP_FLAG_TWO_COLOURS) != 0 ? 1 : 0;
    const uint32_t flags2 = Load<uint32_t>(group, GROUP_HEADER_FLAGS2);
    for (uint32_t bit = 0; bit < 32; ++bit) {
        if ((flags2 >> bit & 1) != 0) {
            survey.groupFlags2[1u << bit] += 1;
        }
    }
    return true;
}

} // namespace

bool SurveyBuilding(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    // What the chunks say wins over the name: after its version, a root has its header and a group its group chunk.
    ChunkWalk walk(file);
    Chunk first, second;
    if (walk.Next(first) && walk.Next(second) && second.tag == Tag("MOGP") && kind == FileKind::BuildingRoot) {
        kind = FileKind::BuildingGroup;
    }
    if (kind == FileKind::BuildingRoot) {
        return SurveyRoot(file, census, survey, report);
    }
    return SurveyGroup(kind == FileKind::BuildingLowGroup, file, census, survey, report);
}

} // namespace Formats
