#pragma once

#include <cmath>
#include <cstring>
#include <malloc.h>
#include <type_traits>
#include <vector>
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/buildings/BuildingRead.h"
#include "game/world/map/MapDefs.h"

/**
 * What the readers of the stock files and of the newer files share: values read from checked offsets, the block all
 * the lists of a building go into, and the checks that do not depend on the layout of a file.
 */
namespace BuildingReadParts {

constexpr uint32_t FILE_VERSION = 17;

constexpr size_t GROUP_HEADER_SIZE = 68;
constexpr size_t LIQUID_HEADER_SIZE = 30;

static_assert(sizeof(C3Vector) == 12 && sizeof(C2Vector) == 8 && sizeof(CImVector) == 4 && sizeof(C4Plane) == 16);
static_assert(sizeof(C4Quaternion) == 16 && sizeof(CAaBox) == 24 && sizeof(CAaBspNode) == 16 && sizeof(SMOFog) == 48);
static_assert(sizeof(BuildingLiquidVertex) == 8 && sizeof(BuildingLiquidTile) == 1);

/** A value of the file at an offset the caller has checked. */
template <class T>
inline T Load(Bytes bytes, size_t offset) {
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    memcpy(static_cast<void*>(&value), bytes.data() + offset, sizeof(T));
    return value;
}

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

inline std::nullptr_t Refuse(ReadReport& report, uint32_t chunk, const char* reason) {
    report.chunk = chunk;
    report.reason = reason;
    return nullptr;
}

/** The vertex colours as the client draws them: see the root's NO_VERTEX_ALPHA_FIX. */
inline void FixColorAlpha(std::span<CImVector> colors, uint32_t firstExterior) {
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
inline bool IsTree(std::span<const CAaBspNode> nodes) {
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

/** The sides of the liquid of a group, checked against its chunk. */
struct LiquidSides {
    uint32_t vertsX = 0;
    uint32_t vertsY = 0;
    uint32_t tilesX = 0;
    uint32_t tilesY = 0;
    size_t vertexCount = 0;
    size_t tileCount = 0;
};

/**
 * Reads the sides of a liquid from its chunk, which is at least as long as the header.
 *
 * @return    null when they fit the chunk, else why they do not
 */
inline const char* MeasureLiquid(Bytes liquid, LiquidSides& sides) {
    sides.vertsX = Load<uint32_t>(liquid, 0x00);
    sides.vertsY = Load<uint32_t>(liquid, 0x04);
    sides.tilesX = Load<uint32_t>(liquid, 0x08);
    sides.tilesY = Load<uint32_t>(liquid, 0x0C);

    // A side is counted in tiles of about four yards: far below this bound in any file that makes sense.
    constexpr uint32_t MAX_SIDE = 0x4000;

    if (sides.vertsX > MAX_SIDE || sides.vertsY > MAX_SIDE || sides.tilesX > MAX_SIDE || sides.tilesY > MAX_SIDE) {
        return "a liquid with a side that makes no sense";
    }

    sides.vertexCount = static_cast<size_t>(sides.vertsX) * sides.vertsY;
    sides.tileCount = static_cast<size_t>(sides.tilesX) * sides.tilesY;

    if (liquid.size() - LIQUID_HEADER_SIZE < sides.vertexCount * sizeof(BuildingLiquidVertex) + sides.tileCount) {
        return "a liquid larger than its chunk";
    }

    if (sides.tileCount && (sides.vertsX <= sides.tilesX || sides.vertsY <= sides.tilesY)) {
        return "a liquid with fewer vertices than its tiles need";
    }

    return nullptr;
}

/** Fills the liquid of a group from its chunk and its measured sides, into the places the block has for it. */
inline void FillLiquid(BuildingLiquid& out, Bytes liquid, const LiquidSides& sides, uint32_t materialCount, const BuildingBlock& block, size_t verticesAt, size_t tilesAt, size_t positionsAt) {
    out.vertsX = sides.vertsX;
    out.vertsY = sides.vertsY;
    out.tilesX = sides.tilesX;
    out.tilesY = sides.tilesY;
    out.corner = Load<C3Vector>(liquid, 0x10);
    out.material = Load<uint16_t>(liquid, 0x1C);

    // A file may name a material its root does not have: its liquid is kept, without one.
    if (out.material >= materialCount) {
        out.material = BuildingLiquid::NO_MATERIAL;
    }

    const Bytes vertexBytes = liquid.subspan(LIQUID_HEADER_SIZE);
    out.vertices = PlaceCopy<BuildingLiquidVertex>(block, verticesAt, sides.vertexCount, vertexBytes);
    out.tiles = PlaceCopy<BuildingLiquidTile>(block, tilesAt, sides.tileCount, vertexBytes.subspan(sides.vertexCount * sizeof(BuildingLiquidVertex)));

    std::span<C3Vector> positions = Place<C3Vector>(block, positionsAt, sides.vertexCount);

    if (sides.vertexCount) {
        // The sums go on from vertex to vertex along a row, as they always did: the positions keep their bits.
        float x = out.corner.x;
        float y = out.corner.y;
        size_t i = 0;
        out.minLevel = out.vertices[0].height;
        out.maxLevel = out.vertices[0].height;

        for (uint32_t row = 0; row < sides.vertsY; row++) {
            for (uint32_t col = 0; col < sides.vertsX; col++, i++) {
                const float height = out.vertices[i].height;
                positions[i].x = x;
                positions[i].y = y;
                positions[i].z = height;
                out.minLevel = height <= out.minLevel ? height : out.minLevel;
                out.maxLevel = height < out.maxLevel ? out.maxLevel : height;
                x += SMOLTILE_SIZE;
            }

            x = out.corner.x;
            y += SMOLTILE_SIZE;
        }
    }

    out.positions = positions;
}

/**
 * Checks the tree of faces of a group against its own lists.
 *
 * @return    null for a tree the queries can walk, else why they cannot
 */
inline const char* CheckTree(std::span<const CAaBspNode> nodes, size_t nodeFaceCount) {
    for (const CAaBspNode& node : nodes) {
        if (node.flags & CAaBspNode::Flag_Leaf) {
            if (static_cast<uint64_t>(node.faceStart) + node.nFaces > nodeFaceCount) {
                return "a leaf of the tree has faces past the end of the list";
            }
        } else if ((node.negChild != CAaBspNode::Flag_NoChild && node.negChild >= nodes.size()) || (node.posChild != CAaBspNode::Flag_NoChild && node.posChild >= nodes.size())) {
            return "a node of the tree has a child that does not exist";
        }
    }

    return IsTree(nodes) ? nullptr : "a tree of faces that comes back to a node";
}

// The sizes of the records both kinds of file have.
constexpr size_t HEADER_SIZE = 64;
constexpr size_t MATERIAL_SIZE = 64;
constexpr size_t GROUP_INFO_SIZE = 32;
constexpr size_t PORTAL_SIZE = 20;
constexpr size_t PORTAL_REF_SIZE = 8;
constexpr size_t VISIBLE_BLOCK_SIZE = 4;
constexpr size_t LIGHT_SIZE = 48;
constexpr size_t DOODAD_SET_SIZE = 32;
constexpr size_t DOODAD_SIZE = 40;
constexpr size_t BATCH_SIZE = 24;

struct Chunk {
    uint32_t tag;
    Bytes bytes;
};

/** The chunks of one block, in the order of the file. */
class Chunks {
    public:
    void Add(uint32_t tag, Bytes bytes) {
        m_chunks.push_back({ tag, bytes });
    }

    /** @return    false for a block with a chunk that goes past its end */
    bool Walk(Bytes block) {
        return WalkChunks(block, [this](uint32_t tag, Bytes data) { this->Add(tag, data); });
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

    uint32_t Count(uint32_t tag) const {
        uint32_t count = 0;

        for (const Chunk& chunk : m_chunks) {
            count += chunk.tag == tag;
        }

        return count;
    }

    bool Has(uint32_t tag, uint32_t occurrence = 0) const {
        return this->Count(tag) > occurrence;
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

inline bool ReadVersion(const Chunks& chunks, ReadReport& report) {
    const Bytes version = chunks.Find(ChunkTag("MVER"));

    if (version.size() < sizeof(uint32_t) || Load<uint32_t>(version, 0) != FILE_VERSION) {
        Refuse(report, ChunkTag("MVER"), "not a building file of version 17");
        return false;
    }

    return true;
}

/** The lists of a root that both kinds of file have alike. Each returns why the list is refused, null when it is not. */
inline const char* FillPortals(std::span<BuildingPortal> out, Bytes portals, size_t portalVertexCount) {
    for (size_t i = 0; i < out.size(); i++) {
        const Bytes record = portals.subspan(i * PORTAL_SIZE, PORTAL_SIZE);
        BuildingPortal& portal = *new (&out[i]) BuildingPortal();
        portal.startVertex = Load<uint16_t>(record, 0x00);
        portal.count = Load<uint16_t>(record, 0x02);
        portal.plane = Load<C4Plane>(record, 0x04);

        if (static_cast<size_t>(portal.startVertex) + portal.count > portalVertexCount) {
            return "a portal has vertices past the end of the list";
        }

        // A plane that is not a number faces up, far away: nothing is ever behind it.
        if (std::isnan(static_cast<double>(portal.plane.d))) {
            portal.plane.n.x = 0.0f;
            portal.plane.n.y = 0.0f;
            portal.plane.n.z = 1.0f;
            portal.plane.d = 800000.0f;
        }
    }

    return nullptr;
}

inline const char* FillPortalRefs(std::span<BuildingPortalRef> out, Bytes portalRefs, size_t portalCount, size_t groupCount) {
    for (size_t i = 0; i < out.size(); i++) {
        const Bytes record = portalRefs.subspan(i * PORTAL_REF_SIZE, PORTAL_REF_SIZE);
        BuildingPortalRef& ref = *new (&out[i]) BuildingPortalRef();
        ref.portalIndex = Load<uint16_t>(record, 0x00);
        ref.groupIndex = Load<uint16_t>(record, 0x02);
        ref.side = Load<int16_t>(record, 0x04);

        if (ref.portalIndex >= portalCount || ref.groupIndex >= groupCount) {
            return "a portal reference names a portal or a group that does not exist";
        }
    }

    return nullptr;
}

inline void FillVisibleBlocks(std::span<BuildingVisibleBlock> out, Bytes visibleBlocks) {
    for (size_t i = 0; i < out.size(); i++) {
        out[i].firstVertex = Load<uint16_t>(visibleBlocks, i * VISIBLE_BLOCK_SIZE);
        out[i].count = Load<uint16_t>(visibleBlocks, i * VISIBLE_BLOCK_SIZE + 2);
    }
}

inline void FillLights(std::span<BuildingLight> out, Bytes lights) {
    for (size_t i = 0; i < out.size(); i++) {
        const Bytes record = lights.subspan(i * LIGHT_SIZE, LIGHT_SIZE);
        BuildingLight& light = *new (&out[i]) BuildingLight();
        light.type = static_cast<BuildingLight::Kind>(Load<uint8_t>(record, 0x00));
        light.atten = Load<uint8_t>(record, 0x01) != 0;
        light.color = Load<CImVector>(record, 0x04);
        light.position = Load<C3Vector>(record, 0x08);
        light.intensity = Load<float>(record, 0x14);
        light.rotation = Load<C4Quaternion>(record, 0x18);
        light.attenStart = Load<float>(record, 0x28);
        light.attenEnd = Load<float>(record, 0x2C);
    }
}

inline const char* FillDoodadSets(std::span<BuildingDoodadSet> out, Bytes doodadSets, size_t doodadCount) {
    for (size_t i = 0; i < out.size(); i++) {
        const Bytes record = doodadSets.subspan(i * DOODAD_SET_SIZE, DOODAD_SET_SIZE);
        BuildingDoodadSet& set = *new (&out[i]) BuildingDoodadSet();
        memcpy(set.name, record.data(), sizeof(set.name));
        set.startIndex = Load<uint32_t>(record, 0x14);
        set.count = Load<uint32_t>(record, 0x18);

        if (static_cast<uint64_t>(set.startIndex) + set.count > doodadCount) {
            return "a doodad set has doodads past the end of the list";
        }
    }

    return nullptr;
}

/** The readers of the newer files (BuildingReadModern.cpp). */
std::unique_ptr<BuildingRoot> ReadModernBuildingRoot(Bytes file, ReadReport& report);
std::unique_ptr<BuildingGroup> ReadModernBuildingGroup(Bytes file, const BuildingRootFacts& root, uint8_t level, ReadReport& report);

} // namespace BuildingReadParts
