#include "game/world/buildings/BuildingRead.h"
#include <cmath>
#include <cstring>
#include <malloc.h>
#include <type_traits>
#include <vector>
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/map/MapDefs.h"

// See BuildingRead.h. This file is the only place that knows how the stock files are laid out.

namespace {

constexpr uint32_t STOCK_VERSION = 17;

constexpr uint32_t MVER = ChunkTag("MVER");
// The root file.
constexpr uint32_t MOHD = ChunkTag("MOHD");
constexpr uint32_t MOTX = ChunkTag("MOTX");
constexpr uint32_t MOMT = ChunkTag("MOMT");
constexpr uint32_t MOGN = ChunkTag("MOGN");
constexpr uint32_t MOGI = ChunkTag("MOGI");
constexpr uint32_t MOSB = ChunkTag("MOSB");
constexpr uint32_t MOPV = ChunkTag("MOPV");
constexpr uint32_t MOPT = ChunkTag("MOPT");
constexpr uint32_t MOPR = ChunkTag("MOPR");
constexpr uint32_t MOVV = ChunkTag("MOVV");
constexpr uint32_t MOVB = ChunkTag("MOVB");
constexpr uint32_t MOLT = ChunkTag("MOLT");
constexpr uint32_t MODS = ChunkTag("MODS");
constexpr uint32_t MODN = ChunkTag("MODN");
constexpr uint32_t MODD = ChunkTag("MODD");
constexpr uint32_t MFOG = ChunkTag("MFOG");
constexpr uint32_t MCVP = ChunkTag("MCVP");
// A group file.
constexpr uint32_t MOGP = ChunkTag("MOGP");
constexpr uint32_t MOPY = ChunkTag("MOPY");
constexpr uint32_t MOVI = ChunkTag("MOVI");
constexpr uint32_t MOVT = ChunkTag("MOVT");
constexpr uint32_t MONR = ChunkTag("MONR");
constexpr uint32_t MOTV = ChunkTag("MOTV");
constexpr uint32_t MOBA = ChunkTag("MOBA");
constexpr uint32_t MOLR = ChunkTag("MOLR");
constexpr uint32_t MODR = ChunkTag("MODR");
constexpr uint32_t MOBN = ChunkTag("MOBN");
constexpr uint32_t MOBR = ChunkTag("MOBR");
constexpr uint32_t MPBV = ChunkTag("MPBV");
constexpr uint32_t MPBP = ChunkTag("MPBP");
constexpr uint32_t MPBI = ChunkTag("MPBI");
constexpr uint32_t MPBG = ChunkTag("MPBG");
constexpr uint32_t MOCV = ChunkTag("MOCV");
constexpr uint32_t MLIQ = ChunkTag("MLIQ");
constexpr uint32_t MORI = ChunkTag("MORI");
constexpr uint32_t MORB = ChunkTag("MORB");

// The sizes of the records of the stock files.
constexpr size_t HEADER_SIZE = 64;
constexpr size_t MATERIAL_SIZE = 64;
constexpr size_t GROUP_INFO_SIZE = 32;
constexpr size_t PORTAL_SIZE = 20;
constexpr size_t PORTAL_REF_SIZE = 8;
constexpr size_t VISIBLE_BLOCK_SIZE = 4;
constexpr size_t LIGHT_SIZE = 48;
constexpr size_t DOODAD_SET_SIZE = 32;
constexpr size_t DOODAD_SIZE = 40;
constexpr size_t GROUP_HEADER_SIZE = 68;
constexpr size_t BATCH_SIZE = 24;
constexpr size_t LIQUID_HEADER_SIZE = 30;

static_assert(sizeof(C3Vector) == 12 && sizeof(C2Vector) == 8 && sizeof(CImVector) == 4 && sizeof(C4Plane) == 16);
static_assert(sizeof(C4Quaternion) == 16 && sizeof(CAaBox) == 24 && sizeof(CAaBspNode) == 16 && sizeof(SMOFog) == 48);
static_assert(sizeof(BuildingLiquidVertex) == 8 && sizeof(BuildingLiquidTile) == 1);

/** A value of the file at an offset the caller has checked. */
template <class T>
T Load(Bytes bytes, size_t offset) {
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    memcpy(static_cast<void*>(&value), bytes.data() + offset, sizeof(T));
    return value;
}

struct Chunk {
    uint32_t tag;
    Bytes bytes;
};

class Chunks {
    public:
    bool Walk(Bytes bytes) {
        return WalkChunks(bytes, [this](uint32_t tag, Bytes data) { m_chunks.push_back({ tag, data }); });
    }

    /** The bytes of the chunk with this tag, the first one or a later one; empty for none. */
    Bytes Find(uint32_t tag, uint32_t occurrence = 0) const {
        for (const Chunk& chunk : m_chunks) {
            if (chunk.tag == tag && !occurrence--) {
                return chunk.bytes;
            }
        }

        return {};
    }

    bool Has(uint32_t tag, uint32_t occurrence = 0) const {
        for (const Chunk& chunk : m_chunks) {
            if (chunk.tag == tag && !occurrence--) {
                return true;
            }
        }

        return false;
    }

    template <class Use>
    uint32_t FirstUnknown(Use&& use) const {
        for (const Chunk& chunk : m_chunks) {
            if (use(chunk.tag) == ChunkUse::Unknown) {
                return chunk.tag;
            }
        }

        return 0;
    }

    private:
    std::vector<Chunk> m_chunks;
};

/** Where each list of a block goes: all the sizes are added first, then the block is made in one piece. */
class Layout {
    public:
    template <class T>
    size_t Add(size_t count) {
        m_size = (m_size + ALIGNMENT - 1) & ~(ALIGNMENT - 1);
        const size_t offset = m_size;
        m_size += count * sizeof(T);
        return offset;
    }

    BuildingBlock Make() const {
        BuildingBlock block;
        block.size = m_size ? m_size : ALIGNMENT;
        block.bytes.reset(static_cast<std::byte*>(_aligned_malloc(block.size, ALIGNMENT)));

        if (block.bytes) {
            memset(block.bytes.get(), 0, block.size);
        }

        return block;
    }

    private:
    /// Wide loops read the lists of floats eight at a time.
    static constexpr size_t ALIGNMENT = 32;
    size_t m_size = 0;
};

template <class T>
std::span<T> Place(const BuildingBlock& block, size_t offset, size_t count) {
    // The one place where raw storage of the block becomes a list: its records are then made in place, or copied
    // in as bytes.
    void* const storage = block.bytes.get() + offset;
    return { static_cast<T*>(storage), count };
}

/** Copies records that have the same bytes in the file and in memory. */
template <class T>
std::span<T> PlaceCopy(const BuildingBlock& block, size_t offset, size_t count, Bytes source) {
    std::span<T> list = Place<T>(block, offset, count);

    if (count) {
        memcpy(static_cast<void*>(list.data()), source.data(), count * sizeof(T));
    }

    return list;
}

std::nullptr_t Refuse(ReadReport& report, uint32_t chunk, const char* reason) {
    report.chunk = chunk;
    report.reason = reason;
    return nullptr;
}

bool ReadVersion(const Chunks& chunks, ReadReport& report) {
    const Bytes version = chunks.Find(MVER);

    if (version.size() < sizeof(uint32_t) || Load<uint32_t>(version, 0) != STOCK_VERSION) {
        Refuse(report, MVER, "not a building file of version 17");
        return false;
    }

    return true;
}

/** The vertex colours as the client draws them: see the root's NO_VERTEX_ALPHA_FIX. */
void FixColorAlpha(std::span<CImVector> colors, uint32_t firstExterior) {
    for (uint32_t i = 0; i < colors.size(); i++) {
        CImVector& color = colors[i];

        if (i >= firstExterior) {
            const uint32_t alpha = color.a;
            const uint32_t r = (color.r + ((alpha * color.r) >> 6)) >> 1;
            const uint32_t g = (color.g + ((alpha * color.g) >> 6)) >> 1;
            const uint32_t b = (color.b + ((alpha * color.b) >> 6)) >> 1;
            color.r = r > 0xFF ? 0xFF : static_cast<uint8_t>(r);
            color.g = g > 0xFF ? 0xFF : static_cast<uint8_t>(g);
            color.b = b > 0xFF ? 0xFF : static_cast<uint8_t>(b);
            color.a = 0xFF;
        } else {
            color.r >>= 1;
            color.g >>= 1;
            color.b >>= 1;
        }
    }
}

/** Whether the walk from the first node meets each node once at most: the walks of the queries then end. */
bool IsTree(std::span<const CAaBspNode> nodes) {
    if (nodes.empty()) {
        return true;
    }

    std::vector<bool> met(nodes.size());
    std::vector<uint32_t> waiting = { 0 };

    while (!waiting.empty()) {
        const uint32_t at = waiting.back();
        waiting.pop_back();

        if (met[at]) {
            return false;
        }

        met[at] = true;
        const CAaBspNode& node = nodes[at];

        if (node.flags & CAaBspNode::Flag_Leaf) {
            continue;
        }

        // The children were checked against the length of the list.
        if (node.negChild != CAaBspNode::Flag_NoChild) {
            waiting.push_back(static_cast<uint32_t>(node.negChild));
        }

        if (node.posChild != CAaBspNode::Flag_NoChild) {
            waiting.push_back(static_cast<uint32_t>(node.posChild));
        }
    }

    return true;
}

} // namespace

void BuildingBlock::Free::operator()(std::byte* bytes) const {
    _aligned_free(bytes);
}

BuildingRootFacts::BuildingRootFacts(const BuildingRoot& root)
    : flags(root.flags)
    , materialCount(static_cast<uint32_t>(root.materials.size()))
    , portalRefCount(static_cast<uint32_t>(root.portalRefs.size()))
    , lightCount(static_cast<uint32_t>(root.lights.size()))
    , doodadCount(static_cast<uint32_t>(root.doodads.size()))
    , fogCount(static_cast<uint32_t>(root.fogs.size()))
    , groupNamesBase(root.groupNamesBase)
    , groupNamesSize(root.groupNamesSize) {
}

ChunkUse BuildingRootChunkUse(uint32_t tag) {
    switch (tag) {
        case MVER: case MOHD: case MOTX: case MOMT: case MOGN: case MOGI: case MOSB: case MOPV: case MOPT: case MOPR:
        case MOVV: case MOVB: case MOLT: case MODS: case MODN: case MODD: case MFOG: case MCVP:
            return ChunkUse::Held;

        default:
            return ChunkUse::Unknown;
    }
}

ChunkUse BuildingGroupChunkUse(uint32_t tag) {
    switch (tag) {
        case MVER: case MOGP: case MOPY: case MOVI: case MOVT: case MONR: case MOTV: case MOBA: case MOLR: case MODR:
        case MOBN: case MOBR: case MOCV: case MLIQ:
            return ChunkUse::Held;

        // Bounding planes: nothing in the client reads them.
        case MPBV: case MPBP: case MPBI: case MPBG:
        // Triangle strips: the client draws the triangle lists only.
        case MORI: case MORB:
            return ChunkUse::NotNeeded;

        default:
            return ChunkUse::Unknown;
    }
}

std::unique_ptr<BuildingRoot> ReadBuildingRoot(Bytes file, ReadReport& report) {
    report = {};
    Chunks chunks;

    if (!chunks.Walk(file)) {
        return Refuse(report, 0, "a chunk goes past the end of the file");
    }

    if (!ReadVersion(chunks, report)) {
        return nullptr;
    }

    report.unknownChunk = chunks.FirstUnknown(BuildingRootChunkUse);

    const Bytes header = chunks.Find(MOHD);

    if (header.size() < HEADER_SIZE) {
        return Refuse(report, MOHD, "no header");
    }

    const Bytes textureNames = chunks.Find(MOTX);
    const Bytes groupNames = chunks.Find(MOGN);
    const Bytes doodadNames = chunks.Find(MODN);
    const Bytes skyboxName = chunks.Find(MOSB);
    const Bytes materials = chunks.Find(MOMT);
    const Bytes groups = chunks.Find(MOGI);
    const Bytes portalVertices = chunks.Find(MOPV);
    const Bytes portals = chunks.Find(MOPT);
    const Bytes portalRefs = chunks.Find(MOPR);
    const Bytes visibleVertices = chunks.Find(MOVV);
    const Bytes visibleBlocks = chunks.Find(MOVB);
    const Bytes lights = chunks.Find(MOLT);
    const Bytes doodadSets = chunks.Find(MODS);
    const Bytes doodads = chunks.Find(MODD);
    const Bytes fogs = chunks.Find(MFOG);
    const Bytes planes = chunks.Find(MCVP);

    const size_t materialCount = materials.size() / MATERIAL_SIZE;
    const size_t groupCount = groups.size() / GROUP_INFO_SIZE;
    const size_t portalVertexCount = portalVertices.size() / sizeof(C3Vector);
    const size_t portalCount = portals.size() / PORTAL_SIZE;
    const size_t portalRefCount = portalRefs.size() / PORTAL_REF_SIZE;
    const size_t visibleVertexCount = visibleVertices.size() / sizeof(C3Vector);
    const size_t visibleBlockCount = visibleBlocks.size() / VISIBLE_BLOCK_SIZE;
    const size_t lightCount = lights.size() / LIGHT_SIZE;
    const size_t doodadSetCount = doodadSets.size() / DOODAD_SET_SIZE;
    const size_t doodadCount = doodads.size() / DOODAD_SIZE;
    const size_t fogCount = fogs.size() / sizeof(SMOFog);
    const size_t planeCount = planes.size() / sizeof(C4Plane);

    if (!groupCount) {
        return Refuse(report, MOGI, "no group");
    }

    // The first fog is the one of the whole building: the fog at the camera starts from it.
    if (!fogCount) {
        return Refuse(report, MFOG, "no fog");
    }

    // The four texts go one after the other, each with a zero of its own after it: a name may then start at the end
    // of its text and be empty, and no name runs into the next text.
    const size_t textureBase = 0;
    const size_t groupNameBase = textureBase + textureNames.size() + 1;
    const size_t doodadNameBase = groupNameBase + groupNames.size() + 1;
    const size_t skyboxBase = doodadNameBase + doodadNames.size() + 1;
    const size_t namesSize = skyboxBase + skyboxName.size() + 1;

    Layout layout;
    const size_t namesAt = layout.Add<char>(namesSize);
    const size_t materialsAt = layout.Add<BuildingMaterial>(materialCount);
    const size_t groupsAt = layout.Add<BuildingGroupInfo>(groupCount);
    const size_t portalVerticesAt = layout.Add<C3Vector>(portalVertexCount);
    const size_t portalsAt = layout.Add<BuildingPortal>(portalCount);
    const size_t portalRefsAt = layout.Add<BuildingPortalRef>(portalRefCount);
    const size_t visibleVerticesAt = layout.Add<C3Vector>(visibleVertexCount);
    const size_t visibleBlocksAt = layout.Add<BuildingVisibleBlock>(visibleBlockCount);
    const size_t lightsAt = layout.Add<BuildingLight>(lightCount);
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

    root->ambientColor = Load<CImVector>(header, 0x1C);
    root->areaRootId = Load<uint32_t>(header, 0x20);
    root->bounds = Load<CAaBox>(header, 0x24);
    root->flags = Load<uint16_t>(header, 0x3C);
    root->levels = 1;

    std::span<char> names = Place<char>(block, namesAt, namesSize);
    const auto copyText = [&](size_t base, Bytes text) {
        if (!text.empty()) {
            memcpy(names.data() + base, text.data(), text.size());
        }
    };
    copyText(textureBase, textureNames);
    copyText(groupNameBase, groupNames);
    copyText(doodadNameBase, doodadNames);
    copyText(skyboxBase, skyboxName);
    root->names = names;
    root->skybox.name = static_cast<uint32_t>(skyboxBase);
    root->groupNamesBase = static_cast<uint32_t>(groupNameBase);
    root->groupNamesSize = static_cast<uint32_t>(groupNames.size() + 1);

    std::span<BuildingMaterial> materialList = Place<BuildingMaterial>(block, materialsAt, materialCount);

    for (size_t i = 0; i < materialCount; i++) {
        const Bytes record = materials.subspan(i * MATERIAL_SIZE, MATERIAL_SIZE);
        BuildingMaterial& material = *new (&materialList[i]) BuildingMaterial();
        material.flags = Load<uint32_t>(record, 0x00);
        material.shader = Load<uint32_t>(record, 0x04);
        material.blendMode = Load<uint32_t>(record, 0x08);
        material.sidnColor = Load<CImVector>(record, 0x10);
        material.frameSidnColor = Load<CImVector>(record, 0x14);
        material.diffColor = Load<CImVector>(record, 0x1C);
        material.groundType = Load<uint32_t>(record, 0x20);
        material.color2 = Load<CImVector>(record, 0x28);
        material.flags2 = Load<uint32_t>(record, 0x2C);

        const uint32_t textures[3] = { Load<uint32_t>(record, 0x0C), Load<uint32_t>(record, 0x18), Load<uint32_t>(record, 0x24) };
        material.textureCount = 3;

        for (uint32_t t = 0; t < 3; t++) {
            if (textures[t] <= textureNames.size()) {
                material.textureFiles[t].name = static_cast<uint32_t>(textureBase + textures[t]);
            } else if (t < 2) {
                return Refuse(report, MOMT, "a texture name starts past the end of the names");
            }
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
    }

    root->groups = groupList;
    root->portalVertices = PlaceCopy<C3Vector>(block, portalVerticesAt, portalVertexCount, portalVertices);

    std::span<BuildingPortal> portalList = Place<BuildingPortal>(block, portalsAt, portalCount);

    for (size_t i = 0; i < portalCount; i++) {
        const Bytes record = portals.subspan(i * PORTAL_SIZE, PORTAL_SIZE);
        BuildingPortal& portal = *new (&portalList[i]) BuildingPortal();
        portal.startVertex = Load<uint16_t>(record, 0x00);
        portal.count = Load<uint16_t>(record, 0x02);
        portal.plane = Load<C4Plane>(record, 0x04);

        if (static_cast<size_t>(portal.startVertex) + portal.count > portalVertexCount) {
            return Refuse(report, MOPT, "a portal has vertices past the end of the list");
        }

        // A plane that is not a number faces up, far away: nothing is ever behind it.
        if (std::isnan(static_cast<double>(portal.plane.d))) {
            portal.plane.n.x = 0.0f;
            portal.plane.n.y = 0.0f;
            portal.plane.n.z = 1.0f;
            portal.plane.d = 800000.0f;
        }
    }

    root->portals = portalList;

    std::span<BuildingPortalRef> portalRefList = Place<BuildingPortalRef>(block, portalRefsAt, portalRefCount);

    for (size_t i = 0; i < portalRefCount; i++) {
        const Bytes record = portalRefs.subspan(i * PORTAL_REF_SIZE, PORTAL_REF_SIZE);
        BuildingPortalRef& ref = *new (&portalRefList[i]) BuildingPortalRef();
        ref.portalIndex = Load<uint16_t>(record, 0x00);
        ref.groupIndex = Load<uint16_t>(record, 0x02);
        ref.side = Load<int16_t>(record, 0x04);

        if (ref.portalIndex >= portalCount || ref.groupIndex >= groupCount) {
            return Refuse(report, MOPR, "a portal reference names a portal or a group that does not exist");
        }
    }

    root->portalRefs = portalRefList;
    root->visibleBlockVertices = PlaceCopy<C3Vector>(block, visibleVerticesAt, visibleVertexCount, visibleVertices);

    std::span<BuildingVisibleBlock> visibleBlockList = Place<BuildingVisibleBlock>(block, visibleBlocksAt, visibleBlockCount);

    for (size_t i = 0; i < visibleBlockCount; i++) {
        visibleBlockList[i].firstVertex = Load<uint16_t>(visibleBlocks, i * VISIBLE_BLOCK_SIZE);
        visibleBlockList[i].count = Load<uint16_t>(visibleBlocks, i * VISIBLE_BLOCK_SIZE + 2);
    }

    root->visibleBlocks = visibleBlockList;

    std::span<BuildingLight> lightList = Place<BuildingLight>(block, lightsAt, lightCount);

    for (size_t i = 0; i < lightCount; i++) {
        const Bytes record = lights.subspan(i * LIGHT_SIZE, LIGHT_SIZE);
        BuildingLight& light = *new (&lightList[i]) BuildingLight();
        light.type = static_cast<BuildingLight::Kind>(Load<uint8_t>(record, 0x00));
        light.atten = Load<uint8_t>(record, 0x01) != 0;
        light.color = Load<CImVector>(record, 0x04);
        light.position = Load<C3Vector>(record, 0x08);
        light.intensity = Load<float>(record, 0x14);
        light.rotation = Load<C4Quaternion>(record, 0x18);
        light.attenStart = Load<float>(record, 0x28);
        light.attenEnd = Load<float>(record, 0x2C);
    }

    root->lights = lightList;

    std::span<BuildingDoodadSet> doodadSetList = Place<BuildingDoodadSet>(block, doodadSetsAt, doodadSetCount);

    for (size_t i = 0; i < doodadSetCount; i++) {
        const Bytes record = doodadSets.subspan(i * DOODAD_SET_SIZE, DOODAD_SET_SIZE);
        BuildingDoodadSet& set = *new (&doodadSetList[i]) BuildingDoodadSet();
        memcpy(set.name, record.data(), sizeof(set.name));
        set.startIndex = Load<uint32_t>(record, 0x14);
        set.count = Load<uint32_t>(record, 0x18);

        if (static_cast<uint64_t>(set.startIndex) + set.count > doodadCount) {
            return Refuse(report, MODS, "a doodad set has doodads past the end of the list");
        }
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

        if (name > doodadNames.size()) {
            return Refuse(report, MODD, "a doodad's name starts past the end of the names");
        }

        doodad.model.name = static_cast<uint32_t>(doodadNameBase + name);
    }

    root->doodads = doodadList;
    root->fogs = PlaceCopy<SMOFog>(block, fogsAt, fogCount, fogs);
    root->convexVolumePlanes = PlaceCopy<C4Plane>(block, planesAt, planeCount, planes);
    return root;
}

std::unique_ptr<BuildingGroup> ReadBuildingGroup(Bytes file, const BuildingRootFacts& root, ReadReport& report) {
    report = {};
    Chunks frame;

    if (!frame.Walk(file)) {
        return Refuse(report, 0, "a chunk goes past the end of the file");
    }

    if (!ReadVersion(frame, report)) {
        return nullptr;
    }

    const Bytes body = frame.Find(MOGP);

    if (body.size() < GROUP_HEADER_SIZE) {
        return Refuse(report, MOGP, "no group header");
    }

    Chunks chunks;

    if (!chunks.Walk(body.subspan(GROUP_HEADER_SIZE))) {
        return Refuse(report, MOGP, "a chunk goes past the end of the group");
    }

    report.unknownChunk = frame.FirstUnknown(BuildingGroupChunkUse);

    if (!report.unknownChunk) {
        report.unknownChunk = chunks.FirstUnknown(BuildingGroupChunkUse);
    }

    const uint32_t flags = Load<uint32_t>(body, 0x08);
    const Bytes faces = chunks.Find(MOPY);
    const Bytes indices = chunks.Find(MOVI);
    const Bytes positions = chunks.Find(MOVT);
    const Bytes normals = chunks.Find(MONR);
    const Bytes texCoords = chunks.Find(MOTV);
    const Bytes batches = chunks.Find(MOBA);

    if (!chunks.Has(MOPY) || !chunks.Has(MOVI) || !chunks.Has(MOVT) || !chunks.Has(MONR) || !chunks.Has(MOTV) || !chunks.Has(MOBA)) {
        return Refuse(report, MOGP, "one of the six chunks every group has is missing");
    }

    // What the header's flags announce. A chunk the flags do not announce is not read, as it never was.
    const bool hasColors = (flags & BuildingGroup::F_HAS_VERTEX_COLORS) != 0;
    const bool hasColors2 = (flags & BuildingGroup::F_HAS_EXTRA_COLOR_VERTICES) != 0;
    const bool hasTexCoords2 = (flags & BuildingGroup::F_HAS_SECOND_TEXTURE_COORDS) != 0;
    const bool hasNodes = (flags & BuildingGroup::F_HAS_BSP_TREE) != 0;
    const bool hasLiquid = (flags & BuildingGroup::F_HAS_LIQUID) != 0;
    const bool hasLights = (flags & BuildingGroup::F_HAS_LIGHT_REFS) != 0;
    const bool hasDoodads = (flags & BuildingGroup::F_HAS_DOODAD_REFS) != 0;

    if (hasLights && !chunks.Has(MOLR)) {
        return Refuse(report, MOLR, "the header announces lights, the chunk is missing");
    }

    if (hasDoodads && !chunks.Has(MODR)) {
        return Refuse(report, MODR, "the header announces doodads, the chunk is missing");
    }

    if (hasNodes && (!chunks.Has(MOBN) || !chunks.Has(MOBR))) {
        return Refuse(report, MOBN, "the header announces a tree of faces, a chunk of it is missing");
    }

    if (hasColors && !chunks.Has(MOCV)) {
        return Refuse(report, MOCV, "the header announces vertex colours, the chunk is missing");
    }

    if (hasColors2 && !chunks.Has(MOCV, hasColors ? 1 : 0)) {
        return Refuse(report, MOCV, "the header announces second vertex colours, the chunk is missing");
    }

    if (hasTexCoords2 && !chunks.Has(MOTV, 1)) {
        return Refuse(report, MOTV, "the header announces second texture coordinates, the chunk is missing");
    }

    if (hasLiquid && chunks.Find(MLIQ).size() < LIQUID_HEADER_SIZE) {
        return Refuse(report, MLIQ, "the header announces a liquid, the chunk is missing");
    }

    const Bytes lights = hasLights ? chunks.Find(MOLR) : Bytes();
    const Bytes doodads = hasDoodads ? chunks.Find(MODR) : Bytes();
    const Bytes nodes = hasNodes ? chunks.Find(MOBN) : Bytes();
    const Bytes nodeFaces = hasNodes ? chunks.Find(MOBR) : Bytes();
    const Bytes colors = hasColors ? chunks.Find(MOCV) : Bytes();
    const Bytes colors2 = hasColors2 ? chunks.Find(MOCV, hasColors ? 1 : 0) : Bytes();
    const Bytes texCoords2 = hasTexCoords2 ? chunks.Find(MOTV, 1) : Bytes();
    const Bytes liquid = hasLiquid ? chunks.Find(MLIQ) : Bytes();

    const size_t faceCount = faces.size() / 2;
    const size_t indexCount = indices.size() / sizeof(uint16_t);
    const size_t vertexCount = positions.size() / sizeof(C3Vector);
    const size_t batchCount = batches.size() / BATCH_SIZE;
    const size_t lightCount = lights.size() / sizeof(uint16_t);
    const size_t doodadCount = doodads.size() / sizeof(uint16_t);
    const size_t nodeCount = nodes.size() / sizeof(CAaBspNode);
    const size_t nodeFaceCount = nodeFaces.size() / sizeof(uint16_t);
    const size_t colorCount = colors.size() / sizeof(CImVector);
    const size_t color2Count = colors2.size() / sizeof(CImVector);

    if (normals.size() / sizeof(C3Vector) < vertexCount || texCoords.size() / sizeof(C2Vector) < vertexCount) {
        return Refuse(report, MOVT, "fewer normals or texture coordinates than vertices");
    }

    if (hasTexCoords2 && texCoords2.size() / sizeof(C2Vector) < vertexCount) {
        return Refuse(report, MOTV, "fewer second texture coordinates than vertices");
    }

    if ((hasColors && colorCount < vertexCount) || (hasColors2 && color2Count < vertexCount)) {
        return Refuse(report, MOCV, "fewer vertex colours than vertices");
    }

    // Three corners for each face are kept, and no more: the batches and the buffers of the device count on it.
    const size_t cornerCount = faceCount * 3;

    if (indexCount < cornerCount) {
        return Refuse(report, MOVI, "fewer corners than three for each face");
    }

    uint32_t liquidVertsX = 0;
    uint32_t liquidVertsY = 0;
    uint32_t liquidTilesX = 0;
    uint32_t liquidTilesY = 0;
    size_t liquidVertexCount = 0;
    size_t liquidTileCount = 0;

    if (hasLiquid) {
        liquidVertsX = Load<uint32_t>(liquid, 0x00);
        liquidVertsY = Load<uint32_t>(liquid, 0x04);
        liquidTilesX = Load<uint32_t>(liquid, 0x08);
        liquidTilesY = Load<uint32_t>(liquid, 0x0C);

        // A side is counted in tiles of about four yards: far below this bound in any file that makes sense.
        constexpr uint32_t MAX_SIDE = 0x4000;

        if (liquidVertsX > MAX_SIDE || liquidVertsY > MAX_SIDE || liquidTilesX > MAX_SIDE || liquidTilesY > MAX_SIDE) {
            return Refuse(report, MLIQ, "a liquid with a side that makes no sense");
        }

        liquidVertexCount = static_cast<size_t>(liquidVertsX) * liquidVertsY;
        liquidTileCount = static_cast<size_t>(liquidTilesX) * liquidTilesY;

        if (liquid.size() - LIQUID_HEADER_SIZE < liquidVertexCount * sizeof(BuildingLiquidVertex) + liquidTileCount) {
            return Refuse(report, MLIQ, "a liquid larger than its chunk");
        }

        if (liquidTileCount && (liquidVertsX <= liquidTilesX || liquidVertsY <= liquidTilesY)) {
            return Refuse(report, MLIQ, "a liquid with fewer vertices than its tiles need");
        }
    }

    Layout layout;
    const size_t positionsAt = layout.Add<C3Vector>(vertexCount);
    const size_t normalsAt = layout.Add<C3Vector>(vertexCount);
    const size_t texCoordsAt = layout.Add<C2Vector>(vertexCount);
    const size_t texCoords2At = layout.Add<C2Vector>(hasTexCoords2 ? vertexCount : 0);
    const size_t colorsAt = layout.Add<CImVector>(colorCount);
    const size_t colors2At = layout.Add<CImVector>(color2Count);
    const size_t indicesAt = layout.Add<uint16_t>(cornerCount);
    const size_t faceFlagsAt = layout.Add<uint16_t>(faceCount);
    const size_t faceMaterialsAt = layout.Add<uint16_t>(faceCount);
    const size_t nodesAt = layout.Add<CAaBspNode>(nodeCount);
    const size_t nodeFacesAt = layout.Add<uint16_t>(nodeFaceCount);
    const size_t batchesAt = layout.Add<BuildingBatch>(batchCount);
    const size_t lightsAt = layout.Add<uint16_t>(lightCount);
    const size_t doodadsAt = layout.Add<uint16_t>(doodadCount);
    const size_t liquidVerticesAt = layout.Add<BuildingLiquidVertex>(liquidVertexCount);
    const size_t liquidTilesAt = layout.Add<BuildingLiquidTile>(liquidTileCount);
    const size_t liquidPositionsAt = layout.Add<C3Vector>(liquidVertexCount);

    auto group = std::make_unique<BuildingGroup>();
    group->block = layout.Make();

    if (!group->block.bytes) {
        return Refuse(report, 0, "no memory");
    }

    const BuildingBlock& block = group->block;

    group->flags = flags;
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

    // The names of the groups come second in the root's names, after the textures' and their closing zero. The
    // root's reader is the one that knows where; a name the root cannot hold is no name.
    const uint32_t name = Load<uint32_t>(body, 0x00);
    group->name = name < root.groupNamesSize ? root.groupNamesBase + name : FileRef::NO_NAME;

    if (static_cast<uint64_t>(group->portalStart) + group->portalCount > root.portalRefCount) {
        return Refuse(report, MOGP, "portals past the end of the root's list");
    }

    if (static_cast<size_t>(group->transBatchCount) + group->intBatchCount + group->extBatchCount > batchCount) {
        return Refuse(report, MOBA, "fewer batches than the header counts");
    }

    group->positions = PlaceCopy<C3Vector>(block, positionsAt, vertexCount, positions);
    group->normals = PlaceCopy<C3Vector>(block, normalsAt, vertexCount, normals);
    group->texCoords[0] = PlaceCopy<C2Vector>(block, texCoordsAt, vertexCount, texCoords);

    if (hasTexCoords2) {
        group->texCoords[1] = PlaceCopy<C2Vector>(block, texCoords2At, vertexCount, texCoords2);
    }

    group->colors = PlaceCopy<CImVector>(block, colorsAt, colorCount, colors);
    group->colors2 = PlaceCopy<CImVector>(block, colors2At, color2Count, colors2);

    const std::span<uint16_t> indexList = PlaceCopy<uint16_t>(block, indicesAt, cornerCount, indices);

    for (const uint16_t index : indexList) {
        if (index >= vertexCount) {
            return Refuse(report, MOVI, "a corner names a vertex that does not exist");
        }
    }

    group->faces.indices16 = indexList;

    std::span<uint16_t> faceFlags = Place<uint16_t>(block, faceFlagsAt, faceCount);
    std::span<uint16_t> faceMaterials = Place<uint16_t>(block, faceMaterialsAt, faceCount);

    for (size_t i = 0; i < faceCount; i++) {
        const uint8_t material = Load<uint8_t>(faces, i * 2 + 1);
        faceFlags[i] = Load<uint8_t>(faces, i * 2);
        faceMaterials[i] = material == 0xFF ? BuildingFace::NO_MATERIAL : material;

        if (material != 0xFF && material >= root.materialCount) {
            return Refuse(report, MOPY, "a face names a material that does not exist");
        }
    }

    group->faces.flags = faceFlags;
    group->faces.material = faceMaterials;

    std::span<BuildingBatch> batchList = Place<BuildingBatch>(block, batchesAt, batchCount);

    for (size_t i = 0; i < batchCount; i++) {
        const Bytes record = batches.subspan(i * BATCH_SIZE, BATCH_SIZE);
        BuildingBatch& batch = *new (&batchList[i]) BuildingBatch();
        batch.box.b = C3Vector(Load<int16_t>(record, 0x00), Load<int16_t>(record, 0x02), Load<int16_t>(record, 0x04));
        batch.box.t = C3Vector(Load<int16_t>(record, 0x06), Load<int16_t>(record, 0x08), Load<int16_t>(record, 0x0A));
        batch.indexStart = Load<uint32_t>(record, 0x0C);
        batch.count = Load<uint16_t>(record, 0x10);
        batch.vertexStart = Load<uint16_t>(record, 0x12);
        batch.vertexEnd = Load<uint16_t>(record, 0x14);
        batch.flags = Load<uint8_t>(record, 0x16);
        batch.material = Load<uint8_t>(record, 0x17);

        if (static_cast<uint64_t>(batch.indexStart) + batch.count > cornerCount) {
            return Refuse(report, MOBA, "a batch has corners past the end of the list");
        }

        if (batch.vertexEnd >= vertexCount && batch.count) {
            return Refuse(report, MOBA, "a batch has vertices past the end of the list");
        }

        if (batch.material >= root.materialCount) {
            return Refuse(report, MOBA, "a batch names a material that does not exist");
        }
    }

    group->batches = batchList;

    if (group->transBatchCount && batchList[group->transBatchCount - 1].vertexEnd >= vertexCount) {
        return Refuse(report, MOBA, "a batch has vertices past the end of the list");
    }

    if (hasColors && !(root.flags & BuildingRoot::NO_VERTEX_ALPHA_FIX)) {
        FixColorAlpha(group->colors, group->transBatchCount ? batchList[group->transBatchCount - 1].vertexEnd + 1 : 0);
    }

    std::span<uint16_t> lightList = PlaceCopy<uint16_t>(block, lightsAt, lightCount, lights);
    std::span<uint16_t> doodadList = PlaceCopy<uint16_t>(block, doodadsAt, doodadCount, doodads);

    for (const uint16_t light : lightList) {
        if (light >= root.lightCount) {
            return Refuse(report, MOLR, "a light the root does not have");
        }
    }

    for (const uint16_t doodad : doodadList) {
        if (doodad >= root.doodadCount) {
            return Refuse(report, MODR, "a doodad the root does not have");
        }
    }

    group->lights = lightList;
    group->doodads = doodadList;

    std::span<CAaBspNode> nodeList = PlaceCopy<CAaBspNode>(block, nodesAt, nodeCount, nodes);
    std::span<uint16_t> nodeFaceList = PlaceCopy<uint16_t>(block, nodeFacesAt, nodeFaceCount, nodeFaces);

    for (const uint16_t face : nodeFaceList) {
        if (face >= faceCount) {
            return Refuse(report, MOBR, "the tree names a face that does not exist");
        }
    }

    for (const CAaBspNode& node : nodeList) {
        if (node.flags & CAaBspNode::Flag_Leaf) {
            if (static_cast<uint64_t>(node.faceStart) + node.nFaces > nodeFaceCount) {
                return Refuse(report, MOBN, "a leaf of the tree has faces past the end of the list");
            }
        } else if ((node.negChild != CAaBspNode::Flag_NoChild && node.negChild >= nodeCount) || (node.posChild != CAaBspNode::Flag_NoChild && node.posChild >= nodeCount)) {
            return Refuse(report, MOBN, "a node of the tree has a child that does not exist");
        }
    }

    if (hasNodes && !nodeCount) {
        return Refuse(report, MOBN, "a tree of faces with no node");
    }

    if (!IsTree(nodeList)) {
        return Refuse(report, MOBN, "a tree of faces that comes back to a node");
    }

    group->nodes = nodeList;
    group->nodeFaces16 = nodeFaceList;

    if (hasLiquid) {
        BuildingLiquid& out = group->liquid;
        out.vertsX = liquidVertsX;
        out.vertsY = liquidVertsY;
        out.tilesX = liquidTilesX;
        out.tilesY = liquidTilesY;
        out.corner = Load<C3Vector>(liquid, 0x10);
        out.material = Load<uint16_t>(liquid, 0x1C);

        // A stock file names a material its root does not have: its liquid is kept, without one.
        if (out.material >= root.materialCount) {
            out.material = BuildingLiquid::NO_MATERIAL;
        }

        const Bytes vertexBytes = liquid.subspan(LIQUID_HEADER_SIZE);
        out.vertices = PlaceCopy<BuildingLiquidVertex>(block, liquidVerticesAt, liquidVertexCount, vertexBytes);
        out.tiles = PlaceCopy<BuildingLiquidTile>(block, liquidTilesAt, liquidTileCount, vertexBytes.subspan(liquidVertexCount * sizeof(BuildingLiquidVertex)));

        std::span<C3Vector> liquidPositions = Place<C3Vector>(block, liquidPositionsAt, liquidVertexCount);

        if (liquidVertexCount) {
            // The sums go on from vertex to vertex along a row, as they always did: the positions keep their bits.
            float x = out.corner.x;
            float y = out.corner.y;
            size_t i = 0;
            out.minLevel = out.vertices[0].height;
            out.maxLevel = out.vertices[0].height;

            for (uint32_t row = 0; row < liquidVertsY; row++) {
                for (uint32_t col = 0; col < liquidVertsX; col++, i++) {
                    const float height = out.vertices[i].height;
                    liquidPositions[i].x = x;
                    liquidPositions[i].y = y;
                    liquidPositions[i].z = height;
                    out.minLevel = height <= out.minLevel ? height : out.minLevel;
                    out.maxLevel = height < out.maxLevel ? out.maxLevel : height;
                    x += SMOLTILE_SIZE;
                }

                x = out.corner.x;
                y += SMOLTILE_SIZE;
            }
        }

        out.positions = liquidPositions;
    }

    return group;
}
