#include <algorithm>
#include <bit>
#include "engine/formats/layouts/BuildingChunks.h"
#include "game/world/buildings/BuildingReadParts.h"

// The reader of the newer building files: every file named by number, materials and faces with wide numbers, several
// sets of coordinates and colours, the newer lights, and groups of lower levels of detail. It fills the same
// structures as the reader of the stock files. Chunks are found by tag in any order, and the chunks of a group decide
// what it holds: the flags of its header are set to agree with them.
//
// The layouts follow the public format pages; the sizes of the records are those of the shared list of chunks.

namespace BuildingReadParts {

namespace {

namespace Layouts = Formats::Buildings;

constexpr size_t GROUP_INFO2_SIZE = 8;
constexpr size_t NEW_LIGHT_SIZE = 184;
constexpr size_t AMBIENT_VOLUME_SIZE = 48;
constexpr size_t POINT_LIGHT_SIZE = 44;
constexpr size_t POINT_LIGHT_SET_SIZE = 8;
constexpr size_t NARROW_FACE_SIZE = 2;
constexpr size_t WIDE_FACE_SIZE = 4;

/// What a group holds for no ambient colour of its own.
constexpr uint32_t NO_AMBIENT_COLOR = 0xFFFFFFFF;

constexpr uint8_t BATCH_WIDE_MATERIAL = 0x2;
/// The flags of a batch that is drawn: its high bits are the client's own while drawing.
constexpr uint8_t BATCH_FILE_FLAGS = 0x0F;
/// The flags of a batch that is held only, all but the wide material: nothing changes them.
constexpr uint8_t HELD_BATCH_FILE_FLAGS = 0xFD;

/**
 * The chunks of one block, each checked against its row of the list of known chunks.
 *
 * @return    false for a block that is damaged: a chunk that goes past its end, or one whose size its row forbids
 */
bool WalkChecked(Chunks& chunks, Bytes block, const Formats::ChunkCatalog& catalog, ReadReport& report) {
    const char* fault = nullptr;
    uint32_t faultChunk = 0;
    const bool whole = WalkChunks(block, [&](uint32_t tag, Bytes data) {
        const Formats::ChunkRule* const rule = catalog.Find(tag);

        if (!rule) {
            report.unknownChunk = report.unknownChunk ? report.unknownChunk : tag;
        } else if (const char* sizeFault = Formats::ChunkCatalog::SizeFault(*rule, data.size())) {
            faultChunk = fault ? faultChunk : tag;
            fault = fault ? fault : sizeFault;
        } else if (rule->mark == Formats::ChunkMark::NotReadYet && !data.empty()) {
            report.unreadChunk = report.unreadChunk ? report.unreadChunk : tag;
        }

        chunks.Add(tag, data);
    });

    if (fault) {
        Refuse(report, faultChunk, fault);
        return false;
    }

    if (!whole) {
        Refuse(report, 0, "a chunk goes past the end of its block");
    }

    return whole;
}

/** A number of 16 bits with a sign, an exponent of five bits and ten bits of fraction, as a float. */
float FromHalf(uint16_t half) {
    const uint32_t sign = static_cast<uint32_t>(half & 0x8000) << 16;
    const uint32_t exponent = (half >> 10) & 0x1F;
    uint32_t fraction = half & 0x3FF;

    if (exponent == 0x1F) {
        return std::bit_cast<float>(sign | 0x7F800000 | (fraction << 13));
    }

    if (!exponent) {
        if (!fraction) {
            return std::bit_cast<float>(sign);
        }

        // A number too small for its exponent: the fraction is moved up until its first bit leaves.
        uint32_t shift = 0;

        while (!(fraction & 0x400)) {
            fraction <<= 1;
            shift++;
        }

        return std::bit_cast<float>(sign | ((113 - shift) << 23) | ((fraction & 0x3FF) << 13));
    }

    return std::bit_cast<float>(sign | ((exponent + 112) << 23) | (fraction << 13));
}

BuildingAmbientVolume ReadAmbientVolume(Bytes record) {
    BuildingAmbientVolume volume;
    volume.position = Load<C3Vector>(record, 0x00);
    volume.start = Load<float>(record, 0x0C);
    volume.end = Load<float>(record, 0x10);
    volume.color1 = Load<CImVector>(record, 0x14);
    volume.color2 = Load<CImVector>(record, 0x18);
    volume.color3 = Load<CImVector>(record, 0x1C);
    volume.flags = Load<uint32_t>(record, 0x20);
    volume.doodadSet = Load<uint16_t>(record, 0x24);
    return volume;
}

std::span<BuildingAmbientVolume> PlaceAmbientVolumes(const BuildingBlock& block, size_t at, Bytes chunk) {
    const size_t count = chunk.size() / AMBIENT_VOLUME_SIZE;
    std::span<BuildingAmbientVolume> list = Place<BuildingAmbientVolume>(block, at, count);

    for (size_t i = 0; i < count; i++) {
        new (&list[i]) BuildingAmbientVolume(ReadAmbientVolume(chunk.subspan(i * AMBIENT_VOLUME_SIZE, AMBIENT_VOLUME_SIZE)));
    }

    return list;
}

/**
 * Reads a list of batches. The file has no box for them: the box of each is made from its corners when asked.
 *
 * @return    null, or why the list is refused
 */
const char* ReadBatches(std::span<BuildingBatch> out, Bytes chunk, const BuildingGroup& group, uint32_t materialCount, bool drawn) {
    const size_t cornerCount = group.faces.CornerCount();
    const size_t vertexCount = group.positions.size();

    for (size_t i = 0; i < out.size(); i++) {
        const Bytes record = chunk.subspan(i * BATCH_SIZE, BATCH_SIZE);
        BuildingBatch& batch = *new (&out[i]) BuildingBatch();
        const uint8_t flags = Load<uint8_t>(record, 0x16);
        batch.indexStart = Load<uint32_t>(record, 0x0C);
        batch.count = Load<uint16_t>(record, 0x10);
        batch.vertexStart = Load<uint16_t>(record, 0x12);
        batch.vertexEnd = Load<uint16_t>(record, 0x14);
        batch.flags = flags & (drawn ? BATCH_FILE_FLAGS : HELD_BATCH_FILE_FLAGS);
        batch.material = (flags & BATCH_WIDE_MATERIAL) ? Load<uint16_t>(record, 0x0A) : Load<uint8_t>(record, 0x17);

        if (static_cast<uint64_t>(batch.indexStart) + batch.count > cornerCount) {
            return "a batch has corners past the end of the list";
        }

        if (batch.count && (batch.vertexEnd >= vertexCount || batch.vertexStart > batch.vertexEnd)) {
            return "a batch has vertices past the end of the list";
        }

        if (batch.material >= materialCount) {
            return "a batch names a material that does not exist";
        }

        if (!drawn || !batch.count) {
            continue;
        }

        C3Vector low = group.positions[group.faces.Corner(batch.indexStart)];
        C3Vector high = low;

        for (uint32_t corner = batch.indexStart; corner < batch.indexStart + batch.count; corner++) {
            const C3Vector& position = group.positions[group.faces.Corner(corner)];
            low.x = std::min(low.x, position.x);
            low.y = std::min(low.y, position.y);
            low.z = std::min(low.z, position.z);
            high.x = std::max(high.x, position.x);
            high.y = std::max(high.y, position.y);
            high.z = std::max(high.z, position.z);
        }

        batch.box.b = low;
        batch.box.t = high;
    }

    return nullptr;
}

/** Sets or clears the bit of the flags that announces a list, from the list itself. */
void Announce(uint32_t& flags, uint32_t bit, bool held) {
    flags = held ? flags | bit : flags & ~bit;
}

/**
 * The first vertex colours of a newer group as its materials expect them: light without the ambient colour, which the
 * drawing has to add, and in the alpha how much of the light is the one of outside.
 *
 * @param inBetween    how many vertices, the first ones, belong to the batches between inside and outside
 */
void PrepareColors(std::span<CImVector> colors, size_t inBetween, bool outside, const BuildingRootFacts& root) {
    if (!(root.flags & BuildingRoot::NO_VERTEX_ALPHA_FIX)) {
        const CImVector ambient = root.flags & BuildingRoot::UNIFIED_RENDER ? CImVector() : root.ambientColor;

        for (size_t i = 0; i < colors.size(); i++) {
            CImVector& color = colors[i];
            const int32_t alpha = color.a;

            const auto prepare = [&](uint8_t value, uint8_t base) {
                const int32_t light = i < inBetween ? (value - base) * (255 - alpha) / 255 : value + value * alpha / 64 - base;
                return static_cast<uint8_t>(std::clamp(light / 2, 0, 255));
            };

            color.r = prepare(color.r, ambient.r);
            color.g = prepare(color.g, ambient.g);
            color.b = prepare(color.b, ambient.b);
        }
    }

    for (CImVector& color : colors.subspan(std::min(inBetween, colors.size()))) {
        color.a = outside ? 0xFF : 0;
    }
}

} // namespace

std::unique_ptr<BuildingRoot> ReadModernBuildingRoot(Bytes file, ReadReport& report) {
    report = {};
    Chunks chunks;

    if (!WalkChecked(chunks, file, Layouts::ROOT, report) || !ReadVersion(chunks, report)) {
        return nullptr;
    }

    const Bytes header = chunks.Find(ChunkTag("MOHD"));

    if (header.size() < HEADER_SIZE) {
        return Refuse(report, ChunkTag("MOHD"), "no header");
    }

    const Bytes groupNames = chunks.Find(ChunkTag("MOGN"));
    // Files up to 8.1 can still name their textures by text; the numbers of a material then are places in it.
    const Bytes textureNames = chunks.Find(ChunkTag("MOTX"));
    const Bytes doodadNames = chunks.Find(ChunkTag("MODN"));
    const Bytes doodadFiles = chunks.Find(ChunkTag("MODI"));
    const Bytes skyboxName = chunks.Find(ChunkTag("MOSB"));
    const Bytes skyboxFile = chunks.Find(ChunkTag("MOSI"));
    const Bytes materials = chunks.Find(ChunkTag("MOMT"));
    const Bytes groups = chunks.Find(ChunkTag("MOGI"));
    const Bytes groups2 = chunks.Find(ChunkTag("MGI2"));
    const Bytes groupFiles = chunks.Find(ChunkTag("GFID"));
    const Bytes portalVertices = chunks.Find(ChunkTag("MOPV"));
    const Bytes portals = chunks.Find(ChunkTag("MOPT"));
    const Bytes portalRefs = chunks.Find(ChunkTag("MOPR"));
    const Bytes visibleVertices = chunks.Find(ChunkTag("MOVV"));
    const Bytes visibleBlocks = chunks.Find(ChunkTag("MOVB"));
    const Bytes lights = chunks.Find(ChunkTag("MOLT"));
    const Bytes newLights = chunks.Find(ChunkTag("MNLD"));
    const Bytes globalAmbients = chunks.Find(ChunkTag("MAVG"));
    const Bytes ambients = chunks.Find(ChunkTag("MAVD"));
    const Bytes doodadSets = chunks.Find(ChunkTag("MODS"));
    const Bytes doodads = chunks.Find(ChunkTag("MODD"));
    const Bytes doodadColorScales = chunks.Find(ChunkTag("MDDI"));
    const Bytes fogs = chunks.Find(ChunkTag("MFOG"));
    const Bytes planes = chunks.Find(ChunkTag("MCVP"));

    const size_t materialCount = materials.size() / MATERIAL_SIZE;
    const size_t groupCount = groups.size() / GROUP_INFO_SIZE;
    const size_t groupFileCount = groupFiles.size() / sizeof(uint32_t);
    const size_t portalVertexCount = portalVertices.size() / sizeof(C3Vector);
    const size_t portalCount = portals.size() / PORTAL_SIZE;
    const size_t portalRefCount = portalRefs.size() / PORTAL_REF_SIZE;
    const size_t visibleVertexCount = visibleVertices.size() / sizeof(C3Vector);
    const size_t visibleBlockCount = visibleBlocks.size() / VISIBLE_BLOCK_SIZE;
    const size_t lightCount = lights.size() / LIGHT_SIZE;
    const size_t newLightCount = newLights.size() / NEW_LIGHT_SIZE;
    const size_t globalAmbientCount = globalAmbients.size() / AMBIENT_VOLUME_SIZE;
    const size_t ambientCount = ambients.size() / AMBIENT_VOLUME_SIZE;
    const size_t doodadSetCount = doodadSets.size() / DOODAD_SET_SIZE;
    const size_t doodadCount = doodads.size() / DOODAD_SIZE;
    const size_t doodadFileCount = doodadFiles.size() / sizeof(uint32_t);
    const size_t fogCount = fogs.size() / sizeof(SMOFog);
    const size_t planeCount = planes.size() / sizeof(C4Plane);

    if (!groupCount) {
        return Refuse(report, ChunkTag("MOGI"), "no group");
    }

    // The numbers of the groups are 16 bits wide in the portals and in the split families.
    if (groupCount >= BuildingGroup::NO_GROUP) {
        return Refuse(report, ChunkTag("MOGI"), "more groups than a group number can name");
    }

    // The first fog is the one of the whole building: the fog at the camera starts from it.
    if (!fogCount) {
        return Refuse(report, ChunkTag("MFOG"), "no fog");
    }

    if (!groups2.empty() && groups2.size() / GROUP_INFO2_SIZE != groupCount) {
        return Refuse(report, ChunkTag("MGI2"), "second facts for another number of groups");
    }

    if (!doodadColorScales.empty() && doodadColorScales.size() / sizeof(float) != doodadCount) {
        return Refuse(report, ChunkTag("MDDI"), "colour scales for another number of doodads");
    }

    // The levels of detail the files of the groups are named for: all the groups of the first, then of the next.
    const uint16_t headerFlags = Load<uint16_t>(header, 0x3C);
    const uint32_t headerLevels = Load<uint16_t>(header, 0x3E);
    const size_t namedLevels = groupFileCount / groupCount;
    size_t levels = (headerFlags & BuildingRoot::HAS_LEVELS) ? (headerLevels ? headerLevels : 3) : 1;

    if (!groupFiles.empty() && !namedLevels) {
        return Refuse(report, ChunkTag("GFID"), "fewer files than groups");
    }

    if (!groupFiles.empty()) {
        levels = std::min(levels, namedLevels);
    }

    if (levels > BuildingRoot::MAX_LEVELS) {
        return Refuse(report, ChunkTag("MOHD"), "more levels of detail than a group can hold");
    }

    // The texts go one after the other, each with a zero of its own after it: a name may then start at the end of
    // its text and be empty, and no name runs into the next text.
    const size_t groupNameBase = 0;
    const size_t doodadNameBase = groupNameBase + groupNames.size() + 1;
    const size_t skyboxBase = doodadNameBase + doodadNames.size() + 1;
    const size_t textureBase = skyboxBase + skyboxName.size() + 1;
    const size_t namesSize = textureBase + textureNames.size() + 1;

    Layout layout;
    const size_t namesAt = layout.Add<char>(namesSize);
    const size_t materialsAt = layout.Add<BuildingMaterial>(materialCount);
    const size_t groupsAt = layout.Add<BuildingGroupInfo>(groupCount);
    const size_t groupFileRefCount = groupFiles.empty() ? 0 : levels * groupCount;
    const size_t groupFilesAt = layout.Add<FileRef>(groupFileRefCount);
    const size_t portalVerticesAt = layout.Add<C3Vector>(portalVertexCount);
    const size_t portalsAt = layout.Add<BuildingPortal>(portalCount);
    const size_t portalRefsAt = layout.Add<BuildingPortalRef>(portalRefCount);
    const size_t visibleVerticesAt = layout.Add<C3Vector>(visibleVertexCount);
    const size_t visibleBlocksAt = layout.Add<BuildingVisibleBlock>(visibleBlockCount);
    const size_t lightsAt = layout.Add<BuildingLight>(lightCount);
    const size_t newLightsAt = layout.Add<BuildingNewLight>(newLightCount);
    const size_t globalAmbientsAt = layout.Add<BuildingAmbientVolume>(globalAmbientCount);
    const size_t ambientsAt = layout.Add<BuildingAmbientVolume>(ambientCount);
    const size_t doodadSetsAt = layout.Add<BuildingDoodadSet>(doodadSetCount);
    const size_t doodadsAt = layout.Add<BuildingDoodad>(doodadCount);
    const size_t fogsAt = layout.Add<SMOFog>(fogCount);
    const size_t planesAt = layout.Add<C4Plane>(planeCount);

    auto root = std::make_unique<BuildingRoot>();
    root->block = layout.Make();

    if (!root->block.bytes) {
        return Refuse(report, 0, "no memory");
    }

    const BuildingBlock& block = root->block;

    root->filesByNumber = true;
    root->ambientColor = Load<CImVector>(header, 0x1C);
    root->areaRootId = Load<uint32_t>(header, 0x20);
    root->bounds = Load<CAaBox>(header, 0x24);
    root->flags = headerFlags;
    root->levels = static_cast<uint8_t>(levels);

    std::span<char> names = Place<char>(block, namesAt, namesSize);
    const auto copyText = [&](size_t base, Bytes text) {
        if (!text.empty()) {
            memcpy(names.data() + base, text.data(), text.size());
        }
    };
    copyText(groupNameBase, groupNames);
    copyText(doodadNameBase, doodadNames);
    copyText(skyboxBase, skyboxName);
    copyText(textureBase, textureNames);
    root->names = names;
    root->skybox.name = static_cast<uint32_t>(skyboxBase);
    root->skybox.id = skyboxFile.size() >= sizeof(uint32_t) ? Load<uint32_t>(skyboxFile, 0) : 0;
    root->groupNamesBase = static_cast<uint32_t>(groupNameBase);
    root->groupNamesSize = static_cast<uint32_t>(groupNames.size() + 1);

    std::span<BuildingMaterial> materialList = Place<BuildingMaterial>(block, materialsAt, materialCount);

    for (size_t i = 0; i < materialCount; i++) {
        const Bytes record = materials.subspan(i * MATERIAL_SIZE, MATERIAL_SIZE);
        BuildingMaterial& material = *new (&materialList[i]) BuildingMaterial();
        material.flags = Load<uint32_t>(record, 0x00);
        material.fileShader = Load<uint32_t>(record, 0x04);
        // The seven first shaders are the ones the client has programs for.
        material.shader = material.fileShader <= static_cast<uint32_t>(BuildingMaterial::FileShader::TwoLayerDiffuse) ? material.fileShader : static_cast<uint32_t>(BuildingMaterial::FileShader::Diffuse);
        material.blendMode = Load<uint32_t>(record, 0x08);
        material.sidnColor = Load<CImVector>(record, 0x10);
        material.frameSidnColor = Load<CImVector>(record, 0x14);
        material.diffColor = Load<CImVector>(record, 0x1C);
        material.groundType = Load<uint32_t>(record, 0x20);
        material.textureCount = 3;
        material.textureFiles[0].id = Load<uint32_t>(record, 0x0C);
        material.textureFiles[1].id = Load<uint32_t>(record, 0x18);
        material.textureFiles[2].id = Load<uint32_t>(record, 0x24);

        if (material.fileShader == static_cast<uint32_t>(BuildingMaterial::FileShader::NineTextures)) {
            material.textureCount = BuildingMaterial::MAX_TEXTURES;

            for (uint32_t t = 3; t < BuildingMaterial::MAX_TEXTURES; t++) {
                material.textureFiles[t].id = Load<uint32_t>(record, 0x28 + (t - 3) * sizeof(uint32_t));
            }
        } else {
            material.color2 = Load<CImVector>(record, 0x28);
            material.flags2 = Load<uint32_t>(record, 0x2C);
        }

        for (uint32_t t = 0; !textureNames.empty() && t < material.textureCount; t++) {
            FileRef& texture = material.textureFiles[t];

            if (texture.id > textureNames.size()) {
                return Refuse(report, ChunkTag("MOMT"), "a texture name starts past the end of the names");
            }

            texture.name = static_cast<uint32_t>(textureBase + texture.id);
            texture.id = 0;
        }
    }

    root->materials = materialList;

    const bool hasSkybox = root->HasSkybox();
    std::span<BuildingGroupInfo> groupList = Place<BuildingGroupInfo>(block, groupsAt, groupCount);

    for (size_t i = 0; i < groupCount; i++) {
        const Bytes record = groups.subspan(i * GROUP_INFO_SIZE, GROUP_INFO_SIZE);
        BuildingGroupInfo& group = *new (&groupList[i]) BuildingGroupInfo();
        group.flags = Load<uint32_t>(record, 0x00);
        group.boundingBox = Load<CAaBox>(record, 0x04);
        const uint32_t name = Load<uint32_t>(record, 0x1C);

        if (name <= groupNames.size()) {
            group.name = static_cast<uint32_t>(groupNameBase + name);
        }

        if (!hasSkybox) {
            group.flags &= ~static_cast<uint32_t>(BuildingGroup::F_USE_SKYBOX);
        }

        if (!groups2.empty()) {
            group.flags2 = Load<uint32_t>(groups2, i * GROUP_INFO2_SIZE);
            group.lastLevel = Load<uint16_t>(groups2, i * GROUP_INFO2_SIZE + 4);
            group.unknownAfterLastLevel = Load<uint16_t>(groups2, i * GROUP_INFO2_SIZE + 6);
        }
    }

    const std::span<FileRef> groupFileRefs = Place<FileRef>(block, groupFilesAt, groupFileRefCount);

    for (size_t i = 0; i < groupFileRefCount; i++) {
        groupFileRefs[i] = { Load<uint32_t>(groupFiles, i * sizeof(uint32_t)), FileRef::NO_NAME };
    }

    root->groupFiles = groupFileRefs;

    root->groups = groupList;
    root->portalVertices = PlaceCopy<C3Vector>(block, portalVerticesAt, portalVertexCount, portalVertices);

    std::span<BuildingPortal> portalList = Place<BuildingPortal>(block, portalsAt, portalCount);

    if (const char* fault = FillPortals(portalList, portals, portalVertexCount)) {
        return Refuse(report, ChunkTag("MOPT"), fault);
    }

    root->portals = portalList;

    std::span<BuildingPortalRef> portalRefList = Place<BuildingPortalRef>(block, portalRefsAt, portalRefCount);

    if (const char* fault = FillPortalRefs(portalRefList, portalRefs, portalCount, groupCount)) {
        return Refuse(report, ChunkTag("MOPR"), fault);
    }

    root->portalRefs = portalRefList;
    root->visibleBlockVertices = PlaceCopy<C3Vector>(block, visibleVerticesAt, visibleVertexCount, visibleVertices);

    std::span<BuildingVisibleBlock> visibleBlockList = Place<BuildingVisibleBlock>(block, visibleBlocksAt, visibleBlockCount);
    FillVisibleBlocks(visibleBlockList, visibleBlocks);
    root->visibleBlocks = visibleBlockList;

    std::span<BuildingLight> lightList = Place<BuildingLight>(block, lightsAt, lightCount);
    FillLights(lightList, lights);
    root->lights = lightList;

    std::span<BuildingNewLight> newLightList = Place<BuildingNewLight>(block, newLightsAt, newLightCount);

    for (size_t i = 0; i < newLightCount; i++) {
        const Bytes record = newLights.subspan(i * NEW_LIGHT_SIZE, NEW_LIGHT_SIZE);
        BuildingNewLight& light = *new (&newLightList[i]) BuildingNewLight();
        light.type = static_cast<BuildingNewLight::Kind>(Load<uint32_t>(record, 0x00));
        light.lightIndex = Load<int32_t>(record, 0x04);
        light.flags = Load<uint32_t>(record, 0x08);
        light.doodadSet = Load<int32_t>(record, 0x0C);
        light.innerColor = Load<CImVector>(record, 0x10);
        light.position = Load<C3Vector>(record, 0x14);
        light.rotation = Load<C3Vector>(record, 0x20);
        light.attenStart = Load<float>(record, 0x2C);
        light.attenEnd = Load<float>(record, 0x30);
        light.intensity = Load<float>(record, 0x34);
        light.outerColor = Load<CImVector>(record, 0x38);
        light.blendStart = Load<float>(record, 0x3C);
        light.blendEnd = Load<float>(record, 0x40);
        light.flickerIntensity = Load<float>(record, 0x48);
        light.flickerSpeed = Load<float>(record, 0x4C);
        light.flickerMode = static_cast<BuildingNewLight::Flicker>(Load<uint32_t>(record, 0x50));
        light.cookie.id = Load<uint32_t>(record, 0x64);
        light.falloff = Load<float>(record, 0x7C);
        light.innerAngle = Load<float>(record, 0x80);
        light.outerAngle = Load<float>(record, 0x84);
        light.scale = FromHalf(Load<uint16_t>(record, 0x88));
        const float multiplier = FromHalf(Load<uint16_t>(record, 0x8A));
        light.intensityMultiplier = multiplier == 0.0f ? 1.0f : multiplier;
    }

    root->newLights = newLightList;
    root->globalAmbients = PlaceAmbientVolumes(block, globalAmbientsAt, globalAmbients);
    root->ambients = PlaceAmbientVolumes(block, ambientsAt, ambients);

    std::span<BuildingDoodadSet> doodadSetList = Place<BuildingDoodadSet>(block, doodadSetsAt, doodadSetCount);

    if (const char* fault = FillDoodadSets(doodadSetList, doodadSets, doodadCount)) {
        return Refuse(report, ChunkTag("MODS"), fault);
    }

    root->doodadSets = doodadSetList;

    std::span<BuildingDoodad> doodadList = Place<BuildingDoodad>(block, doodadsAt, doodadCount);

    for (size_t i = 0; i < doodadCount; i++) {
        const Bytes record = doodads.subspan(i * DOODAD_SIZE, DOODAD_SIZE);
        BuildingDoodad& doodad = *new (&doodadList[i]) BuildingDoodad();
        const uint32_t nameAndFlags = Load<uint32_t>(record, 0x00);
        const uint32_t name = nameAndFlags & 0x00FFFFFF;
        doodad.flags = nameAndFlags >> 24;
        doodad.pos = Load<C3Vector>(record, 0x04);
        doodad.rot = Load<C4Quaternion>(record, 0x10);
        doodad.scale = Load<float>(record, 0x20);
        doodad.color = Load<CImVector>(record, 0x24);
        doodad.colorScale = doodadColorScales.empty() ? 1.0f : Load<float>(doodadColorScales, i * sizeof(float));

        // With a list of numbers the doodad names a place in it; else it names the start of a text.
        if (!doodadFiles.empty()) {
            if (name >= doodadFileCount) {
                return Refuse(report, ChunkTag("MODD"), "a doodad names a file past the end of the list");
            }

            doodad.model.id = Load<uint32_t>(doodadFiles, name * sizeof(uint32_t));
        } else if (name > doodadNames.size()) {
            return Refuse(report, ChunkTag("MODD"), "a doodad's name starts past the end of the names");
        } else {
            doodad.model.name = static_cast<uint32_t>(doodadNameBase + name);
        }
    }

    root->doodads = doodadList;
    root->fogs = PlaceCopy<SMOFog>(block, fogsAt, fogCount, fogs);
    root->convexVolumePlanes = PlaceCopy<C4Plane>(block, planesAt, planeCount, planes);
    return root;
}

std::unique_ptr<BuildingGroup> ReadModernBuildingGroup(Bytes file, const BuildingRootFacts& root, uint8_t level, ReadReport& report) {
    report = {};
    Chunks frame;

    if (!WalkChecked(frame, file, Layouts::GROUP_TOP, report) || !ReadVersion(frame, report)) {
        return nullptr;
    }

    const Bytes body = frame.Find(ChunkTag("MOGP"));

    if (body.size() < GROUP_HEADER_SIZE) {
        return Refuse(report, ChunkTag("MOGP"), "no group header");
    }

    Chunks chunks;

    if (!WalkChecked(chunks, body.subspan(GROUP_HEADER_SIZE), Layouts::GROUP, report)) {
        return nullptr;
    }

    const Bytes narrowFaces = chunks.Find(ChunkTag("MOPY"));
    const Bytes wideFaces = chunks.Find(ChunkTag("MPY2"));
    const Bytes groundTypeStart = chunks.Find(ChunkTag("MOGX"));
    const Bytes groundTypes = chunks.Find(ChunkTag("MOQG"));
    const Bytes narrowIndices = chunks.Find(ChunkTag("MOVI"));
    const Bytes wideIndices = chunks.Find(ChunkTag("MOVX"));
    const Bytes positions = chunks.Find(ChunkTag("MOVT"));
    const Bytes normals = chunks.Find(ChunkTag("MONR"));
    const Bytes batches = chunks.Find(ChunkTag("MOBA"));
    const Bytes shadowBatches = chunks.Find(ChunkTag("MOBS"));
    const Bytes prepassBatches = chunks.Find(ChunkTag("MOPB"));
    const Bytes lights = chunks.Find(ChunkTag("MOLR"));
    const Bytes newLights = chunks.Find(ChunkTag("MNLR"));
    const Bytes pointLights = chunks.Find(ChunkTag("MOLP"));
    const Bytes pointLightSets = chunks.Find(ChunkTag("MLSP"));
    const Bytes fogVolumes = chunks.Find(ChunkTag("MFVR"));
    const Bytes doodads = chunks.Find(ChunkTag("MODR"));
    const Bytes nodes = chunks.Find(ChunkTag("MOBN"));
    const Bytes nodeFaces = chunks.Find(ChunkTag("MOBR"));
    const Bytes layerColors = chunks.Find(ChunkTag("MOC2"));
    const Bytes ambientColor = chunks.Find(ChunkTag("MDAL"));
    const Bytes liquid = chunks.Find(ChunkTag("MLIQ"));
    const uint32_t texCoordSets = chunks.Count(ChunkTag("MOTV"));
    const uint32_t colorSets = chunks.Count(ChunkTag("MOCV"));

    const uint32_t fileFlags = Load<uint32_t>(body, 0x08);
    const bool hasWideFaces = !wideFaces.empty();
    const bool hasFaceFacts = hasWideFaces || !narrowFaces.empty();
    const bool hasWideIndices = !wideIndices.empty();
    const size_t faceSize = hasWideFaces ? WIDE_FACE_SIZE : NARROW_FACE_SIZE;
    const Bytes faces = hasWideFaces ? wideFaces : narrowFaces;
    const Bytes indices = hasWideIndices ? wideIndices : narrowIndices;
    const size_t indexCount = indices.size() / (hasWideIndices ? sizeof(uint32_t) : sizeof(uint16_t));
    const size_t vertexCount = positions.size() / sizeof(C3Vector);

    if (positions.empty() || indices.empty()) {
        return Refuse(report, ChunkTag("MOGP"), "no vertex or no corner");
    }

    // The group itself has the facts of its faces; its files of lower detail are only drawn and have none.
    if (!level && !hasFaceFacts) {
        return Refuse(report, ChunkTag("MOPY"), "no list of faces");
    }

    // Three corners for each face are kept, and no more: the batches and the buffers of the device count on it.
    const size_t faceCount = hasFaceFacts ? faces.size() / faceSize : indexCount / 3;
    const size_t cornerCount = faceCount * 3;

    if (indexCount < cornerCount) {
        return Refuse(report, hasWideIndices ? ChunkTag("MOVX") : ChunkTag("MOVI"), "fewer corners than three for each face");
    }

    if (normals.size() / sizeof(C3Vector) < vertexCount) {
        return Refuse(report, ChunkTag("MONR"), "fewer normals than vertices");
    }

    if (texCoordSets > BuildingGroup::MAX_TEXTURE_COORDS) {
        return Refuse(report, ChunkTag("MOTV"), "more sets of texture coordinates than a group can hold");
    }

    for (uint32_t set = 0; set < texCoordSets; set++) {
        if (chunks.Find(ChunkTag("MOTV"), set).size() / sizeof(C2Vector) < vertexCount) {
            return Refuse(report, ChunkTag("MOTV"), "fewer texture coordinates than vertices");
        }
    }

    if (colorSets > 2) {
        return Refuse(report, ChunkTag("MOCV"), "more sets of vertex colours than a group can hold");
    }

    // One set alone is the second kind when the header says the group has that kind and not the first.
    const bool onlySecondColors = colorSets == 1 && (fileFlags & BuildingGroup::F_HAS_EXTRA_COLOR_VERTICES) && !(fileFlags & BuildingGroup::F_HAS_VERTEX_COLORS);
    const Bytes colors = colorSets && !onlySecondColors ? chunks.Find(ChunkTag("MOCV")) : Bytes();
    const Bytes colors2 = onlySecondColors ? chunks.Find(ChunkTag("MOCV")) : colorSets == 2 ? chunks.Find(ChunkTag("MOCV"), 1) : Bytes();
    const size_t colorCount = colors.size() / sizeof(CImVector);
    const size_t color2Count = colors2.size() / sizeof(CImVector);

    if ((!colors.empty() && colorCount < vertexCount) || (!colors2.empty() && color2Count < vertexCount) || (!layerColors.empty() && layerColors.size() / sizeof(CImVector) < vertexCount)) {
        return Refuse(report, ChunkTag("MOCV"), "fewer vertex colours than vertices");
    }

    const bool hasNodes = hasFaceFacts && !nodes.empty();
    const bool hasLiquid = liquid.size() >= LIQUID_HEADER_SIZE;
    const size_t batchCount = batches.size() / BATCH_SIZE;
    const size_t shadowBatchCount = shadowBatches.size() / BATCH_SIZE;
    const size_t prepassBatchCount = prepassBatches.size() / BATCH_SIZE;
    const size_t lightCount = lights.size() / sizeof(uint16_t);
    const size_t newLightCount = newLights.size() / sizeof(uint16_t);
    const size_t pointLightCount = pointLights.size() / POINT_LIGHT_SIZE;
    const size_t pointLightSetCount = pointLightSets.size() / POINT_LIGHT_SET_SIZE;
    const size_t fogVolumeCount = fogVolumes.size() / sizeof(uint16_t);
    const size_t doodadCount = doodads.size() / sizeof(uint16_t);
    const size_t nodeCount = hasNodes ? nodes.size() / sizeof(CAaBspNode) : 0;
    const size_t nodeFaceCount = hasNodes ? nodeFaces.size() / sizeof(uint16_t) : 0;
    const size_t groundTypeCount = hasWideFaces ? groundTypes.size() / sizeof(uint32_t) : 0;
    // Corners as wide as the vertices need: a file may have wide ones for a group that 16 bits can name.
    const bool keepWideCorners = vertexCount > 0x10000;

    LiquidSides liquidSides;

    if (hasLiquid) {
        if (const char* fault = MeasureLiquid(liquid, liquidSides)) {
            return Refuse(report, ChunkTag("MLIQ"), fault);
        }
    }

    Layout layout;
    const size_t positionsAt = layout.Add<C3Vector>(vertexCount);
    const size_t normalsAt = layout.Add<C3Vector>(vertexCount);
    size_t texCoordsAt[BuildingGroup::MAX_TEXTURE_COORDS] = {};

    for (uint32_t set = 0; set < texCoordSets; set++) {
        texCoordsAt[set] = layout.Add<C2Vector>(vertexCount);
    }

    const size_t colorsAt = layout.Add<CImVector>(colorCount);
    const size_t colors2At = layout.Add<CImVector>(color2Count);
    const size_t layerColorsAt = layout.Add<CImVector>(layerColors.empty() ? 0 : vertexCount);
    const size_t indices16At = layout.Add<uint16_t>(keepWideCorners ? 0 : cornerCount);
    const size_t indices32At = layout.Add<uint32_t>(keepWideCorners ? cornerCount : 0);
    const size_t faceFlagsAt = layout.Add<uint16_t>(hasFaceFacts ? faceCount : 0);
    const size_t faceMaterialsAt = layout.Add<uint16_t>(hasFaceFacts ? faceCount : 0);
    const size_t groundTypesAt = layout.Add<uint32_t>(groundTypeCount);
    const size_t nodesAt = layout.Add<CAaBspNode>(nodeCount);
    const size_t nodeFacesAt = layout.Add<uint16_t>(nodeFaceCount);
    const size_t batchesAt = layout.Add<BuildingBatch>(batchCount);
    const size_t shadowBatchesAt = layout.Add<BuildingBatch>(shadowBatchCount);
    const size_t prepassBatchesAt = layout.Add<BuildingBatch>(prepassBatchCount);
    const size_t lightsAt = layout.Add<uint16_t>(lightCount);
    const size_t newLightsAt = layout.Add<uint16_t>(newLightCount);
    const size_t pointLightsAt = layout.Add<BuildingPointLight>(pointLightCount);
    const size_t pointLightSetsAt = layout.Add<BuildingPointLightSet>(pointLightSetCount);
    const size_t fogVolumesAt = layout.Add<uint16_t>(fogVolumeCount);
    const size_t doodadsAt = layout.Add<uint16_t>(doodadCount);
    const size_t liquidVerticesAt = layout.Add<BuildingLiquidVertex>(liquidSides.vertexCount);
    const size_t liquidTilesAt = layout.Add<BuildingLiquidTile>(liquidSides.tileCount);
    const size_t liquidPositionsAt = layout.Add<C3Vector>(liquidSides.vertexCount);

    auto group = std::make_unique<BuildingGroup>();
    group->block = layout.Make();

    if (!group->block.bytes) {
        return Refuse(report, 0, "no memory");
    }

    const BuildingBlock& block = group->block;

    group->level = level;
    group->flags2 = Load<uint32_t>(body, 0x3C);
    group->bounds = Load<CAaBox>(body, 0x0C);
    group->portalStart = Load<uint16_t>(body, 0x24);
    group->portalCount = Load<uint16_t>(body, 0x26);
    group->transBatchCount = Load<uint16_t>(body, 0x28);
    group->intBatchCount = Load<uint16_t>(body, 0x2A);
    group->extBatchCount = Load<uint16_t>(body, 0x2C);
    memcpy(group->fogs, body.data() + 0x30, sizeof(group->fogs));

    // Fog 0 is the root's own, and what a group names when it names none.
    for (uint8_t& fog : group->fogs) {
        if (fog >= root.fogCount) {
            fog = 0;
        }
    }

    group->groupLiquid = Load<uint32_t>(body, 0x34);
    group->areaGroupId = Load<uint32_t>(body, 0x38);

    const uint32_t name = Load<uint32_t>(body, 0x00);
    group->name = name < root.groupNamesSize ? root.groupNamesBase + name : FileRef::NO_NAME;

    if (static_cast<uint64_t>(group->portalStart) + group->portalCount > root.portalRefCount) {
        return Refuse(report, ChunkTag("MOGP"), "portals past the end of the root's list");
    }

    if (static_cast<size_t>(group->transBatchCount) + group->intBatchCount + group->extBatchCount > batchCount) {
        return Refuse(report, ChunkTag("MOBA"), "fewer batches than the header counts");
    }

    // The two numbers of a split family: a parent names its first child, a child its parent and the next child.
    if (group->flags2 & (BuildingGroup::F2_SPLIT_PARENT | BuildingGroup::F2_SPLIT_CHILD)) {
        const int16_t first = Load<int16_t>(body, 0x40);
        const int16_t next = Load<int16_t>(body, 0x42);

        if ((first >= 0 && static_cast<uint32_t>(first) >= root.groupCount) || (next >= 0 && static_cast<uint32_t>(next) >= root.groupCount)) {
            return Refuse(report, ChunkTag("MOGP"), "a split family with a group that does not exist");
        }

        group->splitParentOrFirstChild = first >= 0 ? static_cast<uint16_t>(first) : BuildingGroup::NO_GROUP;
        group->splitNextChild = next >= 0 ? static_cast<uint16_t>(next) : BuildingGroup::NO_GROUP;
    }

    if (ambientColor.size() >= sizeof(CImVector) && Load<uint32_t>(ambientColor, 0) != NO_AMBIENT_COLOR) {
        group->hasAmbientColor = true;
        group->ambientColor = Load<CImVector>(ambientColor, 0);
    }

    group->positions = PlaceCopy<C3Vector>(block, positionsAt, vertexCount, positions);
    group->normals = PlaceCopy<C3Vector>(block, normalsAt, vertexCount, normals);

    for (uint32_t set = 0; set < texCoordSets; set++) {
        group->texCoords[set] = PlaceCopy<C2Vector>(block, texCoordsAt[set], vertexCount, chunks.Find(ChunkTag("MOTV"), set));
    }

    group->colors = PlaceCopy<CImVector>(block, colorsAt, colorCount, colors);
    group->colors2 = PlaceCopy<CImVector>(block, colors2At, color2Count, colors2);
    group->layerColors = PlaceCopy<CImVector>(block, layerColorsAt, layerColors.empty() ? 0 : vertexCount, layerColors);

    std::span<uint16_t> corners16 = Place<uint16_t>(block, indices16At, keepWideCorners ? 0 : cornerCount);
    std::span<uint32_t> corners32 = Place<uint32_t>(block, indices32At, keepWideCorners ? cornerCount : 0);

    for (size_t i = 0; i < cornerCount; i++) {
        const uint32_t vertex = hasWideIndices ? Load<uint32_t>(indices, i * sizeof(uint32_t)) : Load<uint16_t>(indices, i * sizeof(uint16_t));

        if (vertex >= vertexCount) {
            return Refuse(report, hasWideIndices ? ChunkTag("MOVX") : ChunkTag("MOVI"), "a corner names a vertex that does not exist");
        }

        if (keepWideCorners) {
            corners32[i] = vertex;
        } else {
            corners16[i] = static_cast<uint16_t>(vertex);
        }
    }

    group->faces.indices16 = corners16;
    group->faces.indices32 = corners32;

    if (hasFaceFacts) {
        std::span<uint16_t> faceFlags = Place<uint16_t>(block, faceFlagsAt, faceCount);
        std::span<uint16_t> faceMaterials = Place<uint16_t>(block, faceMaterialsAt, faceCount);

        for (size_t i = 0; i < faceCount; i++) {
            const uint16_t flags = hasWideFaces ? Load<uint16_t>(faces, i * WIDE_FACE_SIZE) : Load<uint8_t>(faces, i * NARROW_FACE_SIZE);
            const uint16_t material = hasWideFaces ? Load<uint16_t>(faces, i * WIDE_FACE_SIZE + 2) : Load<uint8_t>(faces, i * NARROW_FACE_SIZE + 1);
            const bool none = material == (hasWideFaces ? 0xFFFF : 0xFF);
            // The bit a query sets while it runs is not the file's to set.
            faceFlags[i] = flags & ~static_cast<uint16_t>(BuildingFace::F_COLLIDE_HIT);
            faceMaterials[i] = none ? BuildingFace::NO_MATERIAL : material;

            if (!none && material >= root.materialCount) {
                return Refuse(report, hasWideFaces ? ChunkTag("MPY2") : ChunkTag("MOPY"), "a face names a material that does not exist");
            }
        }

        group->faces.flags = faceFlags;
        group->faces.material = faceMaterials;
        group->faces.groundTypes = PlaceCopy<uint32_t>(block, groundTypesAt, groundTypeCount, groundTypes);
        group->faces.groundTypeStart = hasWideFaces && groundTypeStart.size() >= sizeof(uint32_t) ? Load<uint32_t>(groundTypeStart, 0) : 0;
    }

    std::span<BuildingBatch> batchList = Place<BuildingBatch>(block, batchesAt, batchCount);
    std::span<BuildingBatch> shadowBatchList = Place<BuildingBatch>(block, shadowBatchesAt, shadowBatchCount);
    std::span<BuildingBatch> prepassBatchList = Place<BuildingBatch>(block, prepassBatchesAt, prepassBatchCount);

    if (const char* fault = ReadBatches(batchList, batches, *group, root.materialCount, true)) {
        return Refuse(report, ChunkTag("MOBA"), fault);
    }

    if (const char* fault = ReadBatches(shadowBatchList, shadowBatches, *group, root.materialCount, false)) {
        return Refuse(report, ChunkTag("MOBS"), fault);
    }

    if (const char* fault = ReadBatches(prepassBatchList, prepassBatches, *group, root.materialCount, false)) {
        return Refuse(report, ChunkTag("MOPB"), fault);
    }

    group->batches = batchList;
    group->shadowBatches = shadowBatchList;
    group->prepassBatches = prepassBatchList;

    if (group->transBatchCount && batchList[group->transBatchCount - 1].vertexEnd >= vertexCount) {
        return Refuse(report, ChunkTag("MOBA"), "a batch has vertices past the end of the list");
    }

    const size_t inBetween = group->transBatchCount ? size_t{ batchList[group->transBatchCount - 1].vertexEnd } + 1 : 0;
    PrepareColors(group->colors, inBetween, fileFlags & BuildingGroup::F_EXTERIOR, root);

    std::span<uint16_t> lightList = PlaceCopy<uint16_t>(block, lightsAt, lightCount, lights);
    std::span<uint16_t> newLightList = PlaceCopy<uint16_t>(block, newLightsAt, newLightCount, newLights);
    std::span<uint16_t> fogVolumeList = PlaceCopy<uint16_t>(block, fogVolumesAt, fogVolumeCount, fogVolumes);
    std::span<uint16_t> doodadList = PlaceCopy<uint16_t>(block, doodadsAt, doodadCount, doodads);

    for (const uint16_t light : lightList) {
        if (light >= root.lightCount) {
            return Refuse(report, ChunkTag("MOLR"), "a light the root does not have");
        }
    }

    for (const uint16_t light : newLightList) {
        if (light >= root.newLightCount) {
            return Refuse(report, ChunkTag("MNLR"), "a light of the newer kind the root does not have");
        }
    }

    for (const uint16_t fog : fogVolumeList) {
        if (fog >= root.fogCount) {
            return Refuse(report, ChunkTag("MFVR"), "a fog the root does not have");
        }
    }

    for (const uint16_t doodad : doodadList) {
        if (doodad >= root.doodadCount) {
            return Refuse(report, ChunkTag("MODR"), "a doodad the root does not have");
        }
    }

    group->lights = lightList;
    group->newLights = newLightList;
    group->fogVolumes = fogVolumeList;
    group->doodads = doodadList;

    std::span<BuildingPointLight> pointLightList = Place<BuildingPointLight>(block, pointLightsAt, pointLightCount);

    for (size_t i = 0; i < pointLightCount; i++) {
        const Bytes record = pointLights.subspan(i * POINT_LIGHT_SIZE, POINT_LIGHT_SIZE);
        BuildingPointLight& light = *new (&pointLightList[i]) BuildingPointLight();
        light.color = Load<CImVector>(record, 0x04);
        light.position = Load<C3Vector>(record, 0x08);
        light.attenStart = Load<float>(record, 0x14);
        light.attenEnd = Load<float>(record, 0x18);
        light.intensity = Load<float>(record, 0x1C);
    }

    std::span<BuildingPointLightSet> pointLightSetList = Place<BuildingPointLightSet>(block, pointLightSetsAt, pointLightSetCount);

    for (size_t i = 0; i < pointLightSetCount; i++) {
        BuildingPointLightSet& set = *new (&pointLightSetList[i]) BuildingPointLightSet();
        set.first = Load<uint32_t>(pointLightSets, i * POINT_LIGHT_SET_SIZE);
        set.count = Load<uint32_t>(pointLightSets, i * POINT_LIGHT_SET_SIZE + 4);

        if (static_cast<uint64_t>(set.first) + set.count > pointLightCount) {
            return Refuse(report, ChunkTag("MLSP"), "a set of lights past the end of the lights of the group");
        }
    }

    group->pointLights = pointLightList;
    group->pointLightSets = pointLightSetList;

    std::span<CAaBspNode> nodeList = PlaceCopy<CAaBspNode>(block, nodesAt, nodeCount, nodes);
    std::span<uint16_t> nodeFaceList = PlaceCopy<uint16_t>(block, nodeFacesAt, nodeFaceCount, nodeFaces);

    for (const uint16_t face : nodeFaceList) {
        if (face >= faceCount) {
            return Refuse(report, ChunkTag("MOBR"), "the tree names a face that does not exist");
        }
    }

    if (const char* fault = CheckTree(nodeList, nodeFaceCount)) {
        return Refuse(report, ChunkTag("MOBN"), fault);
    }

    group->nodes = nodeList;
    group->nodeFaces16 = nodeFaceList;

    if (hasLiquid) {
        FillLiquid(group->liquid, liquid, liquidSides, root.materialCount, block, liquidVerticesAt, liquidTilesAt, liquidPositionsAt);
    }

    // The bits that announce a list say what was read, whatever the header said.
    uint32_t flags = fileFlags;
    Announce(flags, BuildingGroup::F_HAS_BSP_TREE, nodeCount != 0);
    Announce(flags, BuildingGroup::F_HAS_VERTEX_COLORS, colorCount != 0);
    Announce(flags, BuildingGroup::F_HAS_EXTRA_COLOR_VERTICES, color2Count != 0);
    Announce(flags, BuildingGroup::F_HAS_SECOND_TEXTURE_COORDS, texCoordSets >= 2);
    Announce(flags, BuildingGroup::F_HAS_THIRD_TEXTURE_COORDS, texCoordSets >= 3);
    Announce(flags, BuildingGroup::F_HAS_LIGHT_REFS, lightCount != 0);
    Announce(flags, BuildingGroup::F_HAS_DOODAD_REFS, doodadCount != 0);
    Announce(flags, BuildingGroup::F_HAS_LIQUID, hasLiquid);
    group->flags = flags;
    return group;
}

} // namespace BuildingReadParts
