#include "tools/render-bench/Buildings.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/world/buildings/BuildingChunks.h"
#include "engine/math/C2Vector.h"
#include "engine/math/NTempest.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/C3Segment.h"
#include "game/data/Types.h"
#include "game/world/buildings/BuildingLights.h"
#include "game/world/buildings/BuildingRead.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/buildings/StockBuildingLight.h"
#include "game/world/queries/AaBsp.h"
#include "engine/services/WorldFileNames.h"
#include "tools/render-bench/Startup.h"

// See Buildings.h.

namespace {

double Seconds() {
    LARGE_INTEGER now;
    LARGE_INTEGER frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

struct File {
    std::unique_ptr<std::byte[]> bytes;
    size_t size = 0;

    Bytes All() const {
        return { bytes.get(), size };
    }
};

bool ReadFile(const std::string& name, File& out) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    out.size = SFileGetFileSize(file, nullptr);
    out.bytes = std::make_unique<std::byte[]>(out.size ? out.size : 1);
    const bool read = !out.size || SFileReadFile(file, out.bytes.get(), static_cast<uint32_t>(out.size), nullptr, nullptr, 0);
    SFileCloseFile(file);
    return read;
}

/** "name_012.wmo" is a group of "name.wmo", and "name_012_lod1.wmo" the same group with less detail. */
bool IsGroup(const std::string& file, std::string& root) {
    std::string name = file;
    const size_t lod = name.rfind("_lod");

    if (lod != std::string::npos && lod + 9 == name.size() && isdigit(static_cast<unsigned char>(name[lod + 4]))) {
        name.erase(lod, 5);
    }

    const size_t length = name.size();

    if (length < 8 || name[length - 8] != '_' || !isdigit(static_cast<unsigned char>(name[length - 7])) || !isdigit(static_cast<unsigned char>(name[length - 6]))
        || !isdigit(static_cast<unsigned char>(name[length - 5]))) {
        return false;
    }

    root = name.substr(0, length - 8) + ".wmo";
    return true;
}

std::string TagText(uint32_t tag) {
    if (!tag) {
        return "file";
    }

    return { static_cast<char>(tag >> 24), static_cast<char>(tag >> 16), static_cast<char>(tag >> 8), static_cast<char>(tag) };
}

class Random {
    public:
    uint32_t Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    uint32_t Below(size_t bound) {
        return bound ? this->Next() % static_cast<uint32_t>(bound) : 0;
    }

    private:
    uint64_t m_state = 0x2545F4914F6CDD1Dull;
};

/** Bytes that end where a page nobody may read starts: a read past their end stops the program at once. */
class GuardedBytes {
    public:
    explicit GuardedBytes(size_t size) : size(size) {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const size_t page = info.dwPageSize;
        const size_t pages = (size + page - 1) / page;
        m_base = static_cast<std::byte*>(VirtualAlloc(nullptr, (pages + 1) * page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        VirtualProtect(m_base + pages * page, page, PAGE_NOACCESS, &old);
        bytes = m_base + pages * page - size;
    }

    ~GuardedBytes() {
        VirtualFree(m_base, 0, MEM_RELEASE);
    }

    GuardedBytes(const GuardedBytes&) = delete;
    GuardedBytes& operator=(const GuardedBytes&) = delete;

    Bytes All() const {
        return { bytes, size };
    }

    std::byte* bytes;
    size_t size;

    private:
    std::byte* m_base;
};

struct ChunkPlace {
    /// Where its size is written, and where the size of the chunk it lies in is written; 0 for none.
    size_t sizeAt;
    size_t outerSizeAt;
    uint32_t size;
};

/**
 * The file with one chunk made shorter, or longer by bytes of its own, and the sizes around it kept right: the lists
 * of the file then disagree on their lengths, in a file that is still well formed.
 *
 * @return    empty when the file has no chunk to change
 */
std::vector<std::byte> Resize(Bytes file, Random& random) {
    std::vector<ChunkPlace> places;
    const std::byte* const start = file.data();
    constexpr uint32_t GROUP = ChunkTag("MOGP");
    constexpr size_t GROUP_HEADER_SIZE = 68;

    WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        const size_t sizeAt = static_cast<size_t>(bytes.data() - start) - sizeof(uint32_t);

        if (tag != GROUP || bytes.size() < GROUP_HEADER_SIZE) {
            places.push_back({ sizeAt, 0, static_cast<uint32_t>(bytes.size()) });
            return;
        }

        WalkChunks(bytes.subspan(GROUP_HEADER_SIZE), [&](uint32_t, Bytes inner) {
            places.push_back({ static_cast<size_t>(inner.data() - start) - sizeof(uint32_t), sizeAt, static_cast<uint32_t>(inner.size()) });
        });
    });

    if (places.empty()) {
        return {};
    }

    const ChunkPlace place = places[random.Below(places.size())];
    const uint32_t step = 1 + random.Below(random.Below(2) ? 8 : 512);
    const bool grow = random.Below(4) == 0;
    const uint32_t change = grow ? step : std::min(step, place.size);
    const size_t end = place.sizeAt + sizeof(uint32_t) + place.size;
    std::vector<std::byte> out(file.begin(), file.begin() + static_cast<ptrdiff_t>(end));

    if (grow) {
        // More of what the chunk ends with, or zeroes for an empty one.
        for (uint32_t i = 0; i < change; i++) {
            out.push_back(place.size ? file[end - 1 - (i % place.size)] : std::byte(0));
        }
    } else {
        out.resize(out.size() - change);
    }

    out.insert(out.end(), file.begin() + static_cast<ptrdiff_t>(end), file.end());

    const auto addToSize = [&](size_t at) {
        uint32_t size;
        memcpy(&size, out.data() + at, sizeof(size));
        size = grow ? size + change : size - change;
        memcpy(out.data() + at, &size, sizeof(size));
    };
    addToSize(place.sizeAt);

    if (place.outerSizeAt) {
        addToSize(place.outerSizeAt);
    }

    return out;
}

/** A copy of a file with one kind of damage, in a block that ends exactly where it ends. */
std::unique_ptr<GuardedBytes> Damage(const File& file, Random& random) {
    size_t size = file.size;
    std::vector<std::byte> resized;
    const std::byte* source = file.bytes.get();

    switch (random.Below(5)) {
        case 0: // cut short
            size = random.Below(file.size + 1);
            break;

        case 1:
        case 2: // a chunk of another length
            resized = Resize(file.All(), random);

            if (!resized.empty()) {
                source = resized.data();
                size = resized.size();
            }

            break;

        default:
            break;
    }

    auto guarded = std::make_unique<GuardedBytes>(size);
    GuardedBytes& copy = *guarded;
    memcpy(copy.bytes, source, copy.size);

    // A chunk of another length is damage enough half of the time.
    if (!resized.empty() && random.Below(2)) {
        return guarded;
    }

    if (copy.size < 4) {
        return guarded;
    }

    const uint32_t kind = random.Below(5);
    const uint32_t count = 1 + random.Below(kind == 0 ? 16 : 4);

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = random.Below(copy.size - 3);
        uint32_t word;

        switch (kind) {
            case 0: // any byte
                copy.bytes[at] = static_cast<std::byte>(random.Next());
                break;

            case 1: // a count or an offset far too large
                word = 0xFFFFFFFF - random.Below(4);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            case 4: // a small number anywhere, where the lists that name other things are
                word = random.Below(random.Below(2) ? 0x10000 : 0x200);
                memcpy(copy.bytes + (at & ~size_t(1)), &word, 2);
                break;

            case 2: // a count or an offset a little too large
                memcpy(&word, copy.bytes + (at & ~size_t(3)), sizeof(word));
                word += 1 + random.Below(64);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            default: // a small number in the first bytes, where the headers are
                word = random.Below(0x10000);
                memcpy(copy.bytes + (random.Below(std::min<size_t>(copy.size - 3, 256)) & ~size_t(1)), &word, 2);
                break;
        }
    }

    return guarded;
}

/** Prints what a reader accepted and should not have; the check then fails. */
bool Fault(const char* what) {
    printf("fault: accepted with %s\n", what);
    return false;
}

/** Follows every number of a root that names something else. */
bool Use(const BuildingRoot& root) {
    const size_t names = root.names.size();

    if (!names || root.names[names - 1]) {
        return Fault("names that do not end");
    }

    if (root.fogs.empty() || root.groups.empty()) {
        return Fault("no fog or no group");
    }

    if (!root.levels || root.groupFiles.size() % root.groups.size()) {
        return Fault("levels of detail outside what a group can name");
    }

    for (const BuildingMaterial& material : root.materials) {
        if (material.textureCount > BuildingMaterial::MAX_TEXTURES) {
            return Fault("a material with more textures than the client has");
        }

        for (uint32_t i = 0; i < material.textureCount; i++) {
            if (material.textureFiles[i].name != FileRef::NO_NAME && material.textureFiles[i].name >= names) {
                return Fault("a texture name outside the names");
            }
        }
    }

    for (const BuildingGroupInfo& group : root.groups) {
        if (group.name != FileRef::NO_NAME && group.name >= names) {
            return Fault("a group name outside the names");
        }
    }

    for (const BuildingPortal& portal : root.portals) {
        if (static_cast<uint64_t>(portal.startVertex) + portal.count > root.portalVertices.size()) {
            return Fault("a portal outside the vertices");
        }
    }

    for (const BuildingPortalRef& ref : root.portalRefs) {
        if (ref.portalIndex >= root.portals.size() || ref.groupIndex >= root.groups.size()) {
            return Fault("a portal reference outside the portals or the groups");
        }
    }

    for (const BuildingDoodadSet& set : root.doodadSets) {
        if (static_cast<uint64_t>(set.startIndex) + set.count > root.doodads.size()) {
            return Fault("a doodad set outside the doodads");
        }
    }

    for (const BuildingDoodad& doodad : root.doodads) {
        // A doodad of a root that names its files by number may name none: nothing is made for it.
        if (!doodad.model.id && doodad.model.name >= names && !(root.filesByNumber && doodad.model.name == FileRef::NO_NAME)) {
            return Fault("a doodad name outside the names");
        }
    }

    return true;
}

bool UseBatches(std::span<const BuildingBatch> batches, const BuildingGroup& group, const BuildingRootFacts& root) {
    for (const BuildingBatch& batch : batches) {
        if (static_cast<uint64_t>(batch.indexStart) + batch.count > group.faces.CornerCount() || batch.material >= root.materialCount) {
            return Fault("a batch outside the corners or the materials");
        }

        // The stock reader takes a batch whose first vertex is after its last one, as the stock client does.
        if (batch.count && (batch.vertexEnd >= group.positions.size() || (root.filesByNumber && batch.vertexStart > batch.vertexEnd))) {
            return Fault("a batch outside the vertices");
        }
    }

    return true;
}

/**
 * Uses a group as the client does: the corners go into a block of the size the device is asked for, and every number
 * that names something else is followed.
 */
bool Use(const BuildingGroup& group, const BuildingRootFacts& root) {
    const BuildingFaces& faces = group.faces;
    const size_t vertices = group.positions.size();

    // The index buffer, of the size the device is asked for: a write past its end stops the program. The block
    // ends at a page, so its start is right for numbers of 16 bits.
    GuardedBytes indexBuffer(faces.CornerCount() * sizeof(uint16_t));
    void* const indexStorage = indexBuffer.bytes;
    faces.CopyCorners16({ static_cast<uint16_t*>(indexStorage), faces.CornerCount() });

    if (faces.CornerCount() % 3 || (!faces.indices16.empty() && !faces.indices32.empty())) {
        return Fault("corners that are not whole faces, or of both widths");
    }

    if (faces.HasFaceFacts() ? faces.material.size() != faces.Count() || faces.flags.size() != faces.Count() : !group.level || !faces.material.empty()) {
        return Fault("lists of the faces of different lengths");
    }

    for (uint32_t i = 0; i < faces.CornerCount(); i++) {
        if (faces.Corner(i) >= vertices) {
            return Fault("a corner outside the vertices");
        }
    }

    for (const uint16_t material : faces.material) {
        if (material != BuildingFace::NO_MATERIAL && material >= root.materialCount) {
            return Fault("a face with a material the root does not have");
        }
    }

    // The type of the ground, as the query for it asks.
    if (faces.HasFaceFacts()) {
        uint32_t groundType = 0;
        uint32_t sum = 0;

        for (uint32_t face = 0; face < faces.Count(); face++) {
            sum += faces.OwnGroundType(face, groundType) ? groundType : 0;
        }

        static volatile uint32_t s_sum;
        s_sum = sum;
    }

    if (group.normals.size() != vertices || (!root.filesByNumber && group.texCoords[0].size() != vertices)) {
        return Fault("normals or texture coordinates of another length than the vertices");
    }

    for (const std::span<const C2Vector>& texCoords : group.texCoords) {
        if (!texCoords.empty() && texCoords.size() != vertices) {
            return Fault("texture coordinates of another length than the vertices");
        }
    }

    if ((!group.colors.empty() && group.colors.size() < vertices) || (!group.colors2.empty() && group.colors2.size() < vertices)
        || (!group.layerColors.empty() && group.layerColors.size() < vertices)) {
        return Fault("fewer vertex colours than vertices");
    }

    if (static_cast<uint64_t>(group.transBatchCount) + group.intBatchCount + group.extBatchCount > group.batches.size()) {
        return Fault("fewer batches than counted");
    }

    if (!UseBatches(group.batches, group, root) || !UseBatches(group.shadowBatches, group, root) || !UseBatches(group.prepassBatches, group, root)) {
        return false;
    }

    if (group.transBatchCount && group.batches[group.transBatchCount - 1].vertexEnd >= vertices) {
        return Fault("seen through batches outside the vertices");
    }

    if (static_cast<uint64_t>(group.portalStart) + group.portalCount > root.portalRefCount) {
        return Fault("portals outside the root's");
    }

    for (const uint16_t light : group.lights) {
        if (light >= root.lightCount) {
            return Fault("a light the root does not have");
        }
    }

    for (const uint16_t light : group.newLights) {
        if (light >= root.newLightCount) {
            return Fault("a newer light the root does not have");
        }
    }

    for (const uint16_t doodad : group.doodads) {
        if (doodad >= root.doodadCount) {
            return Fault("a doodad the root does not have");
        }
    }

    for (const uint8_t fog : group.fogs) {
        if (fog && fog >= root.fogCount) {
            return Fault("a fog the root does not have");
        }
    }

    for (const uint16_t fog : group.fogVolumes) {
        if (fog >= root.fogCount) {
            return Fault("a fog volume the root does not have");
        }
    }

    for (const BuildingPointLightSet& set : group.pointLightSets) {
        if (static_cast<uint64_t>(set.first) + set.count > group.pointLights.size()) {
            return Fault("a set of point lights outside the point lights");
        }
    }

    for (const uint16_t other : { group.splitParentOrFirstChild, group.splitNextChild }) {
        if (other != BuildingGroup::NO_GROUP && other >= root.groupCount) {
            return Fault("a split group the root does not have");
        }
    }

    // The walk of the queries: it must end, and stay in the lists.
    const size_t nodeFaces = group.nodeFaces16.size() + group.nodeFaces32.size();
    std::vector<uint32_t> waiting;
    size_t steps = 0;

    if (!group.nodes.empty()) {
        waiting.push_back(0);
    }

    while (!waiting.empty()) {
        const uint32_t at = waiting.back();
        waiting.pop_back();

        if (at >= group.nodes.size() || ++steps > group.nodes.size()) {
            return Fault("a tree of faces that leaves its list or does not end");
        }

        const CAaBspNode& node = group.nodes[at];

        if (node.flags & CAaBspNode::Flag_Leaf) {
            if (static_cast<uint64_t>(node.faceStart) + node.nFaces > nodeFaces) {
                return Fault("a leaf outside the faces of the tree");
            }

            for (uint32_t i = 0; i < node.nFaces; i++) {
                if (group.NodeFace(node.faceStart + i) >= faces.Count()) {
                    return Fault("a leaf with a face that does not exist");
                }
            }

            continue;
        }

        if (node.negChild != CAaBspNode::Flag_NoChild) {
            waiting.push_back(node.negChild);
        }

        if (node.posChild != CAaBspNode::Flag_NoChild) {
            waiting.push_back(node.posChild);
        }
    }

    const BuildingLiquid& liquid = group.liquid;

    if (liquid.material != BuildingLiquid::NO_MATERIAL && liquid.material >= root.materialCount) {
        return Fault("a liquid with a material the root does not have");
    }

    if (liquid.vertices.size() != static_cast<size_t>(liquid.vertsX) * liquid.vertsY || liquid.positions.size() != liquid.vertices.size()
        || liquid.tiles.size() != static_cast<size_t>(liquid.tilesX) * liquid.tilesY) {
        return Fault("a liquid whose lists do not fit its sides");
    }

    if (!liquid.tiles.empty() && (liquid.vertsX <= liquid.tilesX || liquid.vertsY <= liquid.tilesY)) {
        return Fault("a liquid with fewer vertices than its tiles need");
    }

    return true;
}

/**
 * Lamps no file has: numbers that are not one, reaches and angles of 0, reaches that end before they start. Whatever they are, what a
 * vertex receives is a finite number and no less than 0.
 */
bool CheckOddLamps() {
    static constexpr uint32_t ROUNDS = 200000;
    static constexpr uint16_t LAMPS = 4;
    Random random;
    uint32_t shining = 0;
    uint32_t lit = 0;
    uint32_t wrong = 0;
    const auto odd = [&]() {
        switch (random.Below(10)) {
            case 0: return 0.0f;
            case 1: return -1.0f;
            case 2: return std::numeric_limits<float>::infinity();
            case 3: return std::numeric_limits<float>::quiet_NaN();
            case 4: return std::numeric_limits<float>::max();
            case 5: return std::bit_cast<float>(random.Next());
            default: return static_cast<float>(random.Below(1000)) * 0.02f;
        }
    };

    for (uint32_t round = 0; round < ROUNDS; round++) {
        const C3Vector vertex(static_cast<float>(random.Below(20)), static_cast<float>(random.Below(20)), 5.0f);
        const C3Vector normal(0.0f, 0.0f, 1.0f);
        std::array<BuildingNewLight, LAMPS> lights;
        std::array<BuildingPointLight, LAMPS> points;
        std::array<uint16_t, LAMPS> numbers;

        for (uint16_t i = 0; i < LAMPS; i++) {
            const auto somewhere = [&]() { return random.Below(4) ? C3Vector(vertex.x + odd(), vertex.y, vertex.z + odd()) : vertex; };
            BuildingNewLight& light = lights[i];
            light.type = static_cast<BuildingNewLight::Kind>(random.Below(3));
            light.innerColor = std::bit_cast<CImVector>(random.Next());
            light.position = somewhere();
            light.rotation = C3Vector(odd(), odd(), odd());
            light.attenStart = odd();
            light.attenEnd = odd();
            light.intensity = odd();
            light.falloff = odd();
            light.innerAngle = odd();
            light.outerAngle = random.Below(2) ? odd() : light.innerAngle;
            points[i] = { std::bit_cast<CImVector>(random.Next()), somewhere(), odd(), odd(), odd() };
            numbers[i] = i;
        }

        BuildingRoot root;
        BuildingGroup group;
        root.newLights = lights;
        group.newLights = numbers;
        group.pointLights = points;
        shining += static_cast<uint32_t>(BuildingLamps(root.newLights, group).size());
        const C3Vector squares = BuildingLightAt(root, group, vertex, normal);

        for (const float square : { squares.x, squares.y, squares.z }) {
            wrong += !std::isfinite(square) || square < 0.0f;
            lit += square > 0.0f;
        }
    }

    printf("odd lamps: %u kept of %u, %u colours lit, %u wrong\n", shining, 2 * LAMPS * ROUNDS, lit, wrong);
    return !wrong;
}

/**
 * The stock buildings whose colours multiply the light of the day, which no program of the newer client does: those without the unified
 * renderer, by the colours of their batches lit as outside.
 */
struct PaintedOutsides {
    /// 0x7F leaves the light as it is: these are it less and more what rounding takes, and what is seen as darker.
    static constexpr uint8_t PLAIN = 0x7D;
    static constexpr uint8_t DARKER = 0x66;
    static constexpr uint8_t LIGHTER = 0x81;

    struct Root {
        bool isUnified = false;
        uint32_t outsideGroups = 0;
        uint32_t coloredGroups = 0;
        uint32_t paintedGroups = 0;
        uint64_t vertices = 0;
        uint64_t painted = 0;
        uint64_t darker = 0;
    };

    std::map<std::string, Root> roots;

    void Add(const std::string& root, const BuildingRootFacts& facts, const BuildingGroup& group) {
        Root& sum = this->roots[root];
        sum.isUnified = facts.flags & BuildingRoot::UNIFIED_RENDER;
        const size_t first = size_t{ group.transBatchCount } + group.intBatchCount;

        if (first >= group.batches.size()) {
            return;
        }

        sum.outsideGroups++;
        sum.coloredGroups += !group.colors.empty();
        uint64_t painted = 0;

        for (const BuildingBatch& batch : group.batches.subspan(first)) {
            for (size_t i = batch.vertexStart; batch.count && i <= batch.vertexEnd; i++) {
                sum.vertices++;

                if (i < group.colors.size()) {
                    const CImVector& color = group.colors[i];
                    const uint8_t least = std::min({ color.r, color.g, color.b });
                    painted += least < PLAIN || std::max({ color.r, color.g, color.b }) > LIGHTER;
                    sum.darker += least < DARKER;
                }
            }
        }

        sum.painted += painted;
        sum.paintedGroups += painted != 0;
    }

    void Print() const {
        uint32_t unified = 0, plain = 0, colored = 0, painted = 0, mostly = 0;

        for (const auto& [name, root] : this->roots) {
            unified += root.isUnified;

            if (root.isUnified) {
                continue;
            }

            plain += !root.coloredGroups;
            colored += root.coloredGroups != 0;
            painted += root.painted != 0;
            mostly += root.darker * 10 >= root.vertices && root.darker;

            if (root.painted) {
                printf("  painted outside: %s: %u of %u outside groups, %llu of %llu vertices, %llu of them under 4 fifths of the light\n", name.c_str(), root.paintedGroups, root.outsideGroups,
                    static_cast<unsigned long long>(root.painted), static_cast<unsigned long long>(root.vertices), static_cast<unsigned long long>(root.darker));
            }
        }

        printf("stock roots with groups: %zu, %u unified; of the others %u have no colours on batches lit as outside, %u have some, %u of them other than plain anywhere, %u darker by a fifth of the light on a tenth of the vertices\n",
            this->roots.size(), unified, plain, colored, painted, mostly);
    }
};

/** What the programs of the newer client are asked to draw of the stock buildings, and what they have nothing for. */
struct StockBatches {
    static constexpr uint32_t BLENDS = 12;

    uint64_t batches = 0;
    uint64_t between = 0;
    uint64_t rooms = 0;
    uint64_t outside = 0;
    uint64_t windows = 0;
    uint64_t glowing = 0;
    uint64_t unlit = 0;
    /// Of the material, whatever is asked for it.
    std::array<uint64_t, BLENDS> blends = {};
    uint32_t groups = 0;
    uint32_t groupsLeft = 0;
    uint32_t groupsWithoutColors = 0;
    /// Between inside and outside, with a way to mix the game does not hear there.
    uint64_t betweenBlended = 0;
    /// Two layers, and no colours to say how much of each.
    uint64_t layersWithoutColors = 0;
    /** The vertices that batches of two kinds share: they have the light of one of them. */
    struct Shared {
        uint64_t vertices = 0;
        /// Those whose colour is not black.
        uint64_t colored = 0;
        uint32_t groups = 0;
        std::string first;

        void Add(const std::string& name, uint64_t ofGroup, uint64_t coloredOfGroup) {
            this->vertices += ofGroup;
            this->colored += coloredOfGroup;
            this->groups += ofGroup != 0;
            this->first = this->first.empty() && ofGroup ? name : this->first;
        }
    };

    Shared roomAndOutside;
    /// Those of a room between the first and the last vertex of an outside batch, whether that draws them or not.
    Shared roomInOutside;
    Shared betweenAndRoom;
    Shared betweenAndOutside;
    std::set<std::string> rootsWithoutAlphaFix;
    std::set<std::string> unifiedRootsFaded;
    std::string firstLeft;

    void Add(const std::string& name, const std::string& rootName, const BuildingRoot& root, const BuildingGroup& group) {
        bool isLeft = false;
        this->groups++;
        this->groupsWithoutColors += group.colors.empty();

        if (root.flags & BuildingRoot::NO_VERTEX_ALPHA_FIX && !group.colors.empty()) {
            this->rootsWithoutAlphaFix.insert(rootName);
        }

        if (group.transBatchCount && root.flags & BuildingRoot::UNIFIED_RENDER && !(root.flags & BuildingRoot::NO_VERTEX_ATTENUATION)) {
            this->unifiedRootsFaded.insert(rootName);
        }

        enum KIND : uint8_t { BETWEEN = 1, ROOM = 2, OUTSIDE = 4, IN_OUTSIDE = 8 };
        std::vector<uint8_t> kinds(group.positions.size());

        for (uint32_t i = 0; i < StockBuildingLight::DrawnBatches(root, group); i++) {
            const BuildingBatch& batch = group.batches[i];
            const BuildingMaterial& material = root.materials[batch.material];

            if (!batch.count) {
                continue;
            }

            const StockBuildingLight::BatchLight lit = StockBuildingLight::LightOf(root, group, i, false);
            const bool isRoom = !lit.light.isBetween && !lit.light.isLitAsOutside && i < uint32_t{ group.transBatchCount } + (root.flags & BuildingRoot::UNIFIED_RENDER ? group.batches.size() : group.intBatchCount);
            this->batches++;
            this->between += lit.light.isBetween;
            this->rooms += isRoom;
            this->outside += !lit.light.isBetween && !isRoom;
            this->windows += lit.light.isWindow;
            this->glowing += lit.use.hasGlow && material.flags & BuildingMaterial::F_SIDN;
            this->unlit += lit.use.isUnlit || lit.light.isUnlit;
            this->blends[std::min(material.blendMode, BLENDS - 1)]++;
            this->betweenBlended += lit.use.isSolid && material.blendMode;
            this->layersWithoutColors += material.shader == static_cast<uint32_t>(BuildingMaterial::FileShader::TwoLayerDiffuse) && group.colors2.empty();
            isLeft = isLeft || (!lit.use.isSolid && material.blendMode > 3);
            const uint8_t kind = lit.light.isBetween ? BETWEEN : isRoom ? ROOM : OUTSIDE;

            // Those the corners name: between the first and the last vertex of a batch may be some it does not draw.
            for (uint32_t corner = batch.indexStart; corner < batch.indexStart + batch.count && corner < group.faces.CornerCount(); corner++) {
                if (const uint32_t vertex = group.faces.Corner(corner); vertex < kinds.size()) {
                    kinds[vertex] |= kind;
                }
            }

            for (size_t vertex = batch.vertexStart; kind == OUTSIDE && vertex <= batch.vertexEnd && vertex < kinds.size(); vertex++) {
                kinds[vertex] |= IN_OUTSIDE;
            }
        }

        const auto shared = [&](uint8_t both) {
            uint64_t vertices = 0;
            uint64_t colored = 0;

            for (size_t i = 0; i < kinds.size(); i++) {
                if ((kinds[i] & both) == both) {
                    vertices++;
                    colored += i < group.colors.size() && (group.colors[i].r || group.colors[i].g || group.colors[i].b);
                }
            }

            return std::pair(vertices, colored);
        };
        const auto add = [&](Shared& to, uint8_t both) {
            const auto [vertices, colored] = shared(both);
            to.Add(name, vertices, colored);
        };
        add(this->roomAndOutside, ROOM | OUTSIDE);
        add(this->roomInOutside, ROOM | IN_OUTSIDE);
        add(this->betweenAndRoom, BETWEEN | ROOM);
        add(this->betweenAndOutside, BETWEEN | OUTSIDE);
        this->groupsLeft += isLeft;
        this->firstLeft = isLeft && this->firstLeft.empty() ? name : this->firstLeft;
    }

    void Print() const {
        const auto number = [](uint64_t value) { return static_cast<unsigned long long>(value); };
        printf("stock batches: %llu in %u groups, %u of them without colours; %llu outside, %llu in rooms, %llu between; %llu windows, %llu glow, %llu unlit\n", number(this->batches), this->groups, this->groupsWithoutColors,
            number(this->outside), number(this->rooms), number(this->between), number(this->windows), number(this->glowing), number(this->unlit));
        printf("stock batches by blend:");

        for (uint32_t i = 0; i < BLENDS; i++) {
            if (this->blends[i]) {
                printf(" %u: %llu", i, number(this->blends[i]));
            }
        }

        printf("; %u groups left to the game's programs for it, first: %s\n", this->groupsLeft, this->firstLeft.c_str());
        printf("stock oddities: %llu batches between with a blend, %llu of two layers without colours for them, %zu roots whose alphas are not mended, %zu unified roots faded toward their doors\n", number(this->betweenBlended),
            number(this->layersWithoutColors), this->rootsWithoutAlphaFix.size(), this->unifiedRootsFaded.size());
        const auto print = [&](const char* kinds, const Shared& shared) {
            printf("stock vertices of two kinds of batches: %s: %llu, %llu of them not black, in %u groups, first: %s\n", kinds, number(shared.vertices), number(shared.colored), shared.groups, shared.first.c_str());
        };
        print("a room and outside", this->roomAndOutside);
        print("a room, in the range of outside", this->roomInOutside);
        print("between and a room", this->betweenAndRoom);
        print("between and outside", this->betweenAndOutside);
    }
};

/**
 * A group of each kind of the stock buildings: what light its batches take, and what the programs of the newer client read in the alpha and the
 * colour of its vertices. The colours of the group itself must stay as they are.
 */
bool CheckStockLight() {
    enum MATERIAL : uint16_t { PLAIN, WINDOW, GLOW, UNLIT, UNFOGGED, MATERIALS };
    /// Two vertices for a batch: three batches, one of each kind.
    constexpr uint32_t BATCHES = 3;
    std::array<BuildingMaterial, MATERIALS> materials;
    materials[WINDOW].flags = BuildingMaterial::F_WINDOW;
    materials[GLOW].flags = BuildingMaterial::F_SIDN;
    materials[UNLIT].flags = BuildingMaterial::F_UNLIT;
    materials[UNFOGGED].flags = BuildingMaterial::F_UNFOGGED;
    uint32_t checks = 0;
    uint32_t wrong = 0;

    struct Kind {
        BuildingRoot root;
        BuildingGroup group;
        std::array<BuildingBatch, BATCHES> batches;
        std::array<C3Vector, 2 * BATCHES> positions;
        std::array<CImVector, 2 * BATCHES> colors;
    };

    const auto make = [&](Kind& kind, uint32_t rootFlags, uint32_t groupFlags, bool hasColors, uint16_t material, uint16_t between, uint16_t rooms) {
        kind.root.flags = static_cast<decltype(kind.root.flags)>(rootFlags);
        kind.root.materials = materials;
        kind.root.ambientColor = CImVector(30, 40, 50, 255);
        kind.group.flags = groupFlags;
        kind.group.positions = kind.positions;
        kind.group.transBatchCount = between;
        kind.group.intBatchCount = rooms;
        kind.group.extBatchCount = static_cast<uint16_t>(BATCHES - between - rooms);
        kind.colors = { CImVector(20, 60, 100, 0), CImVector(127, 127, 127, 255), CImVector(20, 60, 100, 255), CImVector(1, 2, 3, 255), CImVector(127, 126, 127, 255), CImVector(90, 90, 90, 255) };

        for (uint32_t i = 0; i < BATCHES; i++) {
            kind.batches[i].count = 3;
            kind.batches[i].vertexStart = 2 * i;
            kind.batches[i].vertexEnd = 2 * i + 1;
            kind.batches[i].material = material;
        }

        kind.group.batches = kind.batches;

        if (hasColors) {
            kind.group.colors = kind.colors;
        }
    };

    const auto check = [&](bool holds, const char* text) {
        checks++;
        wrong += !holds;

        if (!holds) {
            printf("stock light: wrong: %s\n", text);
        }
    };

    const auto is = [](const CImVector& color, uint8_t r, uint8_t g, uint8_t b, uint8_t a) { return color.r == r && color.g == g && color.b == b && color.a == a; };
    const auto isKept = [](const Kind& kind) {
        Kind same;
        same.colors = { CImVector(20, 60, 100, 0), CImVector(127, 127, 127, 255), CImVector(20, 60, 100, 255), CImVector(1, 2, 3, 255), CImVector(127, 126, 127, 255), CImVector(90, 90, 90, 255) };
        return !memcmp(kind.colors.data(), same.colors.data(), sizeof(same.colors));
    };
    using StockBuildingLight::Colors;
    using StockBuildingLight::LightOf;
    constexpr uint32_t UNIFIED = BuildingRoot::UNIFIED_RENDER;

    {
        Kind kind;
        make(kind, UNIFIED, BuildingGroup::F_EXTERIOR, true, GLOW, 0, 0);
        const auto lit = LightOf(kind.root, kind.group, 2, true);
        const std::vector<CImVector> colors = StockBuildingLight::MakeColors(kind.root, kind.group);
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::OfVertices && is(colors[0], 100, 60, 20, 255), "the colours of a unified outside are added to the light of the day");
        check(lit.light.isLitAsOutside && lit.use.hasGlow && !lit.light.hasRoomFog && lit.use.isFogged && isKept(kind), "a unified outside has the light and the fog of outside, and glows");
    }

    {
        Kind kind;
        make(kind, UNIFIED, BuildingGroup::F_EXTERIOR_LIT, false, UNLIT, 0, 0);
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::Outside && LightOf(kind.root, kind.group, 0, false).use.isUnlit, "a unified group lit as outside, without colours and unlit");
    }

    {
        Kind kind;
        make(kind, UNIFIED, 0, true, WINDOW, 0, BATCHES);
        const auto lit = LightOf(kind.root, kind.group, 0, true);
        const std::vector<CImVector> colors = StockBuildingLight::MakeColors(kind.root, kind.group);
        check(is(colors[2], 100, 60, 20, 0) && lit.light.room.r == 50 && lit.light.room.b == 30, "the colours of a unified room are added to the ambient colour of the root");
        check(lit.light.isWindow && !lit.light.isLitAsOutside && lit.light.hasRoomFog, "a window of a unified room");
        kind.group.colors = {};
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::Room, "a unified room without colours");
    }

    {
        // Both of its ends: in the room, and at the door.
        Kind kind;
        make(kind, UNIFIED, 0, true, UNFOGGED, 1, 2);
        const auto lit = LightOf(kind.root, kind.group, 0, true);
        const std::vector<CImVector> colors = StockBuildingLight::MakeColors(kind.root, kind.group);
        check(is(colors[0], 100, 60, 20, 0) && is(colors[1], 0, 0, 0, 255) && colors[2].a == 0, "a door of a unified root: the colours of the room go as the light of outside comes");
        check(lit.light.isBetween && lit.use.isSolid && !lit.use.isFogged && LightOf(kind.root, kind.group, 1, true).use.isFogged, "a door of a unified root hears the fog of its material, a room does not");
        kind.group.colors = {};
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::OfVertices && is(StockBuildingLight::MakeColors(kind.root, kind.group)[0], 0, 0, 0, 255), "a door without colours is outside");
    }

    {
        // Without the unified renderer, and all three kinds in one group.
        Kind kind;
        make(kind, 0, 0, true, GLOW, 1, 1);
        const std::vector<CImVector> colors = StockBuildingLight::MakeColors(kind.root, kind.group);
        const auto door = LightOf(kind.root, kind.group, 0, true);
        const auto room = LightOf(kind.root, kind.group, 1, true);
        const auto outside = LightOf(kind.root, kind.group, 2, true);
        check(is(colors[0], 100, 60, 20, 0) && is(colors[1], 0, 0, 0, 255) && is(colors[2], 100, 60, 20, 0) && is(colors[5], 0, 0, 0, 255) && isKept(kind), "without the unified renderer a room has its colours, and an outside none");
        check(!room.light.room.r && !room.light.room.g && !room.light.room.b && !room.use.hasGlow && room.light.hasRoomFog, "without the unified renderer a room has its colours for its light");
        check(door.light.isBetween && door.use.hasGlow && !door.light.room.r && !door.light.hasRoomFog, "a door without the unified renderer");
        check(outside.light.isLitAsOutside && outside.use.hasGlow && !outside.light.isBetween, "an outside batch beside a room");
    }

    {
        Kind kind;
        make(kind, 0, BuildingGroup::F_EXTERIOR, false, UNLIT, 0, 0);
        const auto lit = LightOf(kind.root, kind.group, 0, true);
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::Outside && lit.use.isUnlit && lit.light.isLitAsOutside && !lit.light.hasRoomFog, "an outside without colours and without the unified renderer");
        kind.group.colors = kind.colors;
        check(StockBuildingLight::ColorsOf(kind.root, kind.group) == Colors::Outside && !LightOf(kind.root, kind.group, 0, false).use.isUnlit, "its colours are left out");
    }

    printf("stock light: %u of %u checks hold\n", checks - wrong, checks);
    return !wrong;
}

/** What the lamps of the groups cost. */
struct LampCounts {
    uint32_t groups = 0;
    uint64_t vertices = 0;
    uint64_t lit = 0;
    double seconds = 0.0;
    double longest = 0.0;
    std::string longestName;

    void Add(const std::string& name, const BuildingRoot& root, const BuildingGroup& group) {
        if (group.newLights.empty() && group.pointLights.empty()) {
            return;
        }

        const double start = Seconds();
        const std::vector<CImVector> colors = BuildingLampColors(root.newLights, group);
        const double taken = Seconds() - start;
        this->groups++;
        this->vertices += colors.size();
        this->lit += std::ranges::count_if(colors, [](const CImVector& color) { return color.r || color.g || color.b; });
        this->seconds += taken;

        if (taken > this->longest) {
            this->longest = taken;
            this->longestName = name;
        }
    }
};

/** The light the groups hold as it is after the read: to compare with sums made from the files. */
struct GroupLight {
    uint32_t ownAmbient = 0;
    uint64_t vertices = 0;
    uint64_t red = 0;
    uint64_t green = 0;
    uint64_t blue = 0;
    uint64_t outside = 0;
    uint32_t points = 0;
    uint32_t pointsInOrder = 0;
    float brightestPoint = 0.0f;

    void Add(const BuildingGroup& group) {
        this->ownAmbient += group.hasAmbientColor;

        for (const BuildingPointLight& light : group.pointLights) {
            this->points++;
            this->pointsInOrder += light.attenStart < light.attenEnd;
            this->brightestPoint = std::max(this->brightestPoint, light.intensity);
        }

        this->vertices += group.colors.size();

        for (const CImVector& color : group.colors) {
            this->red += color.r;
            this->green += color.g;
            this->blue += color.b;
            this->outside += color.a;
        }
    }
};

/** What was read of one kind of building, stock or newer. */
struct Counts {
    uint32_t rootsRead = 0;
    uint32_t rootsRefused = 0;
    uint32_t rootsMissing = 0;
    uint32_t groupsRead = 0;
    uint32_t lowerRead = 0;
    uint32_t groupsRefused = 0;
    uint32_t groupsMissing = 0;
    uint32_t groupsWithoutRoot = 0;
    uint32_t groupsTooWide = 0;
    uint64_t fileBytes = 0;
    uint64_t heldBytes = 0;
    double seconds = 0.0;
};

struct Sample {
    File file;
    BuildingRootFacts facts;
    bool isRoot = false;
    uint8_t level = 0;
};

/** How many of the files a kind of thing names by number have a name, and are in the archives. */
struct NamedFiles {
    std::map<uint32_t, bool> present;
    uint32_t named = 0;

    void Add(uint32_t id, const char* extension) {
        if (!id || this->present.count(id)) {
            return;
        }

        char name[260];
        const bool named = WorldFileNames::Find(id, extension, name, sizeof(name));
        this->named += named;
        this->present[id] = SFile::FileExists(name) != 0;
    }

    void Print(const char* what) const {
        size_t present = 0;

        for (const auto& [id, there] : this->present) {
            present += there;
        }

        printf("%s named by number: %zu, %u with a name in the tables, %zu in the archives\n", what, this->present.size(), this->named, present);
    }
};

} // namespace

// See Buildings.h.
bool BuildingSlowIntersect(const BuildingGroup& group, std::span<const uint32_t> faces, const BuildingMaterial* materials, const C3Segment& line, uint16_t ignore, float& distance) {
    C3Ray ray;
    ray.origin = line.start;
    ray.dir = C3Vector(line.end.x - line.start.x, line.end.y - line.start.y, line.end.z - line.start.z);
    const float length = CMath::sqrt_(ray.dir.z * ray.dir.z + ray.dir.y * ray.dir.y + ray.dir.x * ray.dir.x);
    const float inverse = 1.0f / length;
    const float whole = distance;
    float farthest = distance * length;
    bool found = false;
    ray.dir.x = ray.dir.x * inverse;
    ray.dir.y = ray.dir.y * inverse;
    ray.dir.z = inverse * ray.dir.z;

    for (const uint32_t face : faces) {
        const uint16_t material = group.faces.material[face];
        const uint16_t bits = static_cast<uint16_t>((group.faces.flags[face] & 0xFF) | ((material & 0xFF) << 8));
        const bool opaque = material == BuildingFace::NO_MATERIAL || !materials[material].blendMode;
        float t = 0.0f;

        if ((ignore & bits) || (ignore & (opaque ? BuildingFace::IGNORE_OPAQUE : BuildingFace::IGNORE_BLENDED))) {
            continue;
        }

        const bool hit = group.faces.indices32.empty() ? NTempest::Intersect(ray, group.positions.data(), &group.faces.indices16[3 * face], &t, nullptr, 0.002f)
                                                       : NTempest::Intersect(ray, group.positions.data(), &group.faces.indices32[3 * face], &t, nullptr, 0.002f);

        if (!hit || t < 0.0f || t > farthest) {
            continue;
        }

        farthest = t;
        found = true;
        distance = std::min(t * inverse, whole);
    }

    return found;
}

namespace {

void Put(std::vector<std::byte>& out, const void* data, size_t size) {
    const auto* bytes = static_cast<const std::byte*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

template <class T>
void Put(std::vector<std::byte>& out, T value) {
    Put(out, &value, sizeof(value));
}

void PutChunk(std::vector<std::byte>& out, const char (&tag)[5], const std::vector<std::byte>& body) {
    Put(out, ChunkTag(tag));
    Put(out, static_cast<uint32_t>(body.size()));
    Put(out, body.data(), body.size());
}

/**
 * A group file of the newer kind made here, with more vertices than 16 bits name and corners of 32 bits: a sheet of
 * 257 by 257 vertices with one cell in five filled, the last rows too, and a tree that is one leaf.
 */
std::vector<std::byte> MakeWideGroup() {
    constexpr uint32_t SIDE = 257;
    std::vector<std::byte> positions;
    std::vector<std::byte> normals;
    std::vector<std::byte> texCoords;
    std::vector<std::byte> corners;
    std::vector<std::byte> faces;
    std::vector<std::byte> leafFaces;
    uint32_t faceCount = 0;

    for (uint32_t y = 0; y < SIDE; y++) {
        for (uint32_t x = 0; x < SIDE; x++) {
            Put(positions, C3Vector(static_cast<float>(x), static_cast<float>(y), static_cast<float>((x * 7 + y * 13) % 11) * 0.25f));
            Put(normals, C3Vector(0.0f, 0.0f, 1.0f));
            Put(texCoords, C2Vector(static_cast<float>(x), static_cast<float>(y)));
        }
    }

    for (uint32_t y = 0; y + 1 < SIDE; y++) {
        for (uint32_t x = 0; x + 1 < SIDE; x++) {
            if ((x + y) % 5) {
                continue;
            }

            const uint32_t at = y * SIDE + x;

            for (const uint32_t corner : { at, at + 1, at + SIDE, at + 1, at + SIDE + 1, at + SIDE }) {
                Put(corners, corner);
            }

            for (uint32_t i = 0; i < 2; i++) {
                Put(faces, static_cast<uint8_t>(BuildingFace::F_COLLISION));
                Put(faces, static_cast<uint8_t>(0xFF));
                Put(leafFaces, static_cast<uint16_t>(faceCount++));
            }
        }
    }

    CAaBspNode leaf = {};
    leaf.flags = CAaBspNode::Flag_Leaf;
    leaf.negChild = CAaBspNode::Flag_NoChild;
    leaf.posChild = CAaBspNode::Flag_NoChild;
    leaf.nFaces = static_cast<uint16_t>(faceCount);
    std::vector<std::byte> nodes;
    Put(nodes, &leaf, sizeof(leaf));

    std::vector<std::byte> group(68, std::byte(0)); // the header of a group, then its chunks
    const uint32_t flags = BuildingGroup::F_HAS_BSP_TREE | BuildingGroup::F_EXTERIOR;
    const CAaBox box(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(static_cast<float>(SIDE - 1), static_cast<float>(SIDE - 1), 2.5f));
    memcpy(group.data() + 0x08, &flags, sizeof(flags));
    memcpy(group.data() + 0x0C, &box, sizeof(box));
    PutChunk(group, "MOPY", faces);
    PutChunk(group, "MOVX", corners);
    PutChunk(group, "MOVT", positions);
    PutChunk(group, "MONR", normals);
    PutChunk(group, "MOTV", texCoords);
    PutChunk(group, "MOBA", {});
    PutChunk(group, "MOBN", nodes);
    PutChunk(group, "MOBR", leafFaces);

    std::vector<std::byte> version;
    Put(version, uint32_t(17));
    std::vector<std::byte> file;
    PutChunk(file, "MVER", version);
    PutChunk(file, "MOGP", group);
    return file;
}

/** Reads the made group, uses it, and asks it lines by the tree and by the slow way. */
bool CheckWideGroup() {
    const std::vector<std::byte> file = MakeWideGroup();
    BuildingRootFacts facts;
    facts.filesByNumber = true;
    facts.groupCount = 1;
    ReadReport report;
    const std::unique_ptr<BuildingGroup> group = ReadBuildingGroup(file, facts, report, 0);

    if (!group) {
        printf("wide group: refused: %s: %s\n", TagText(report.chunk).c_str(), report.reason);
        return false;
    }

    if (group->faces.FitsCorners16() || !Use(*group, facts)) {
        printf("wide group: read with narrow corners, or not safe to use\n");
        return false;
    }

    CAaBsp tree;
    tree.Set(group->nodes.data(), static_cast<uint32_t>(group->nodes.size()), group->nodeFaces16.data(), nullptr, static_cast<uint32_t>(group->nodeFaces16.size()), group->bounds);
    std::vector<uint32_t> faces(group->nodeFaces16.begin(), group->nodeFaces16.end());
    Random random;
    uint32_t hits = 0;
    uint32_t different = 0;
    uint32_t highHits = 0;
    constexpr uint32_t LINES = 20000;
    const auto along = [&](float size) { return static_cast<float>(random.Below(0x10000)) * (1.0f / 0x10000) * size; };

    for (uint32_t i = 0; i < LINES; i++) {
        C3Segment line;
        line.start = C3Vector(along(256.0f), along(256.0f), 6.0f);
        line.end = i % 2 ? C3Vector(line.start.x, line.start.y, -3.0f) : C3Vector(along(256.0f), along(256.0f), -3.0f);
        float fast = 1.0f;
        float slow = 1.0f;
        bool fastHit;
        uint32_t face = 0;

        {
            C3Segment asked = line;
            BspQuery_Segment query(*group, asked, &fast, 0, nullptr);
            CAaBsp_Query_Segment<BspQuery_Segment> walk;
            walk.m_aaBsp = &tree;
            walk.m_f = &query;
            walk.GetFaceIndices(0, asked, tree.aaBox);
            fastHit = !BspQuery::hitFaces.empty();
            face = fastHit ? BspQuery::hitFaces[0] : 0;
        }

        const bool slowHit = BuildingSlowIntersect(*group, faces, nullptr, line, BuildingFace::F_COLLIDE_HIT, slow);
        hits += slowHit;
        highHits += fastHit && group->faces.Corner(3 * face + 2) > 0xFFFF;
        different += fastHit != slowHit || memcmp(&fast, &slow, sizeof(fast));
    }

    printf("wide group: %zu vertices, %u faces, corners of 32 bits; %u lines, %u hits, %u on faces with a vertex past 65,535, %u differ from the slow answer\n", group->positions.size(),
        group->faces.Count(), LINES, hits, highHits, different);
    return !different && highHits;
}

} // namespace

bool BuildingsCheck(uint32_t damagedSeconds) {
    std::vector<std::string> names;
    StartupListFiles(".wmo", names);

    std::vector<std::string> roots;
    std::vector<std::string> groups;
    std::string rootName;

    for (const std::string& name : names) {
        (IsGroup(name, rootName) ? groups : roots).push_back(name);
    }

    std::map<std::string, BuildingRootFacts> facts;
    std::map<std::string, std::unique_ptr<BuildingRoot>> stockRoots;
    std::map<std::string, uint32_t> unknown;
    std::map<std::string, uint32_t> unread;
    std::map<std::string, bool> groupFilesSeen;
    std::vector<Sample> samples;
    uint64_t sampleBytes = 0;
    size_t filesTaken = 0;
    Counts stock;
    Counts modern;
    GroupLight modernLight;
    // The doodads of the newer roots, and those whose colour has another scale than 1.
    uint32_t doodadCount = 0;
    uint32_t scaledDoodads = 0;
    uint32_t rootsWithScaled = 0;
    float leastScale = 1.0f;
    float mostScale = 1.0f;
    std::string mostScaledName;
    uint32_t mostScaled = 0;
    LampCounts lampCounts;
    PaintedOutsides paintedOutsides;
    StockBatches stockBatches;
    NamedFiles textures;
    NamedFiles models;
    uint32_t groupsNamedByTable = 0;
    uint32_t groupsNamedByRoot = 0;
    uint32_t liquidsWithoutMaterial = 0;
    uint32_t lastLevelGroups = 0;
    uint32_t lastLevelDifferent = 0;
    uint32_t lastLevelMost = 0;
    uint32_t unknownMost = 0;
    uint32_t faults = 0;
    std::string biggestName;
    uint64_t biggestBytes = 0;
    uint64_t biggestHeld = 0;
    uint32_t biggestFiles = 0;
    double biggestSeconds = 0.0;

    // Every seventh file is kept for the damaged copies, up to a few hundred megabytes.
    const auto keep = [&](File& file, const BuildingRootFacts& rootFacts, bool isRoot, uint8_t level) {
        if (damagedSeconds && filesTaken++ % 7 == 0 && sampleBytes + file.size <= 400u * 1024 * 1024) {
            sampleBytes += file.size;
            samples.push_back({ std::move(file), rootFacts, isRoot, level });
        }
    };

    const auto note = [&](const ReadReport& report) {
        if (report.unknownChunk) {
            unknown[TagText(report.unknownChunk)]++;
        }

        if (report.unreadChunk) {
            unread[TagText(report.unreadChunk)]++;
        }
    };

    // A group of a building, read and used. False for a file that was read and refused.
    const auto readGroup = [&](const std::string& name, File& file, const BuildingRoot* root, const BuildingRootFacts& rootFacts, uint8_t level, Counts& counts, uint64_t& held) {
        ReadReport report;
        const std::unique_ptr<BuildingGroup> group = ReadBuildingGroup(file.All(), rootFacts, report, level);
        note(report);

        if (!group) {
            counts.groupsRefused++;
            printf("refused %s: %s: %s\n", name.c_str(), TagText(report.chunk).c_str(), report.reason);
            return;
        }

        (level ? counts.lowerRead : counts.groupsRead)++;
        counts.groupsTooWide += !group->faces.FitsCorners16();
        faults += !Use(*group, rootFacts);

        if (rootFacts.filesByNumber) {
            modernLight.Add(*group);
        } else {
            paintedOutsides.Add(rootName, rootFacts, *group);

            if (const auto stockRoot = stockRoots.find(rootName); stockRoot != stockRoots.end()) {
                stockBatches.Add(name, rootName, *stockRoot->second, *group);
            }
        }

        // The client opens no lower level yet.
        if (root && !level) {
            lampCounts.Add(name, *root, *group);
        }

        liquidsWithoutMaterial += (group->flags & BuildingGroup::F_HAS_LIQUID) && group->liquid.material == BuildingLiquid::NO_MATERIAL;
        counts.fileBytes += file.size;
        counts.heldBytes += group->block.size;
        held += group->block.size;
        keep(file, rootFacts, false, level);
    };

    for (const std::string& name : roots) {
        File file;
        const double start = Seconds();

        if (!ReadFile(name, file)) {
            stock.rootsMissing++;
            continue;
        }

        ReadReport report;
        std::unique_ptr<BuildingRoot> root = ReadBuildingRoot(file.All(), report);
        note(report);

        if (!root) {
            // A refused root is counted with the kind its file says it is.
            Counts& counts = report.chunk == ChunkTag("MOTX") || !report.chunk ? stock : modern;
            counts.rootsRefused++;
            printf("refused %s: %s: %s\n", name.c_str(), TagText(report.chunk).c_str(), report.reason);
            continue;
        }

        Counts& counts = root->filesByNumber ? modern : stock;
        counts.rootsRead++;
        faults += !Use(*root);
        counts.fileBytes += file.size;
        counts.heldBytes += root->block.size;
        const BuildingRootFacts rootFacts(*root);
        facts[name] = rootFacts;
        uint64_t bytes = file.size;
        uint64_t held = root->block.size;
        uint32_t files = 1;
        keep(file, BuildingRootFacts(), true, 0);

        if (!root->filesByNumber) {
            stockRoots[name] = std::move(root);
            counts.seconds += Seconds() - start;
            continue;
        }

        for (const BuildingMaterial& material : root->materials) {
            for (uint32_t i = 0; i < material.textureCount; i++) {
                textures.Add(material.textureFiles[i].id, "blp");
            }
        }

        uint32_t scaledHere = 0;

        for (const BuildingDoodad& doodad : root->doodads) {
            models.Add(doodad.model.id, "m2");
            doodadCount++;
            scaledHere += doodad.colorScale != 1.0f;
            leastScale = std::min(leastScale, doodad.colorScale);
            mostScale = std::max(mostScale, doodad.colorScale);
        }

        scaledDoodads += scaledHere;
        rootsWithScaled += scaledHere != 0;

        if (scaledHere > mostScaled) {
            mostScaled = scaledHere;
            mostScaledName = name;
        }

        // A root without second facts leaves all of them at 0.
        const bool secondFacts = std::any_of(root->groups.begin(), root->groups.end(), [](const BuildingGroupInfo& group) {
            return group.flags2 || group.lastLevel || group.unknownAfterLastLevel;
        });

        // The groups of a newer building are the files its root names, for each level of detail.
        for (uint32_t index = 0; index < root->groups.size(); index++) {
            // The last level the second facts of the group give, against the files the root names for it.
            uint32_t lastNamed = 0;

            for (uint32_t level = 0; level < root->levels; level++) {
                lastNamed = root->GroupFile(index, level).id ? level : lastNamed;
            }

            lastLevelGroups += secondFacts;
            lastLevelDifferent += secondFacts && root->groups[index].lastLevel != lastNamed;
            lastLevelMost = std::max<uint32_t>(lastLevelMost, root->groups[index].lastLevel);
            unknownMost = std::max<uint32_t>(unknownMost, root->groups[index].unknownAfterLastLevel);

            for (uint8_t level = 0; level < root->levels; level++) {
                const uint32_t id = root->GroupFile(index, level).id;
                char groupName[260];
                File groupFile;
                bool byTable = id && WorldFileNames::Find(id, "wmo", groupName, sizeof(groupName)) && ReadFile(groupName, groupFile);

                if (!byTable) {
                    if (level && !id) {
                        continue;
                    }

                    BuildingGroupFileName(name.c_str(), index, level, groupName, sizeof(groupName));

                    if (!ReadFile(groupName, groupFile)) {
                        counts.groupsMissing++;
                        printf("missing: group %u level %u of %s (file %u)\n", index, level, name.c_str(), id);
                        continue;
                    }
                }

                (byTable ? groupsNamedByTable : groupsNamedByRoot)++;
                std::string seen(groupName);
                std::transform(seen.begin(), seen.end(), seen.begin(), [](unsigned char letter) { return static_cast<char>(tolower(letter)); });
                groupFilesSeen[seen] = true;
                bytes += groupFile.size;
                files++;
                readGroup(groupName, groupFile, root.get(), rootFacts, level, counts, held);
            }
        }

        const double seconds = Seconds() - start;
        counts.seconds += seconds;

        if (bytes > biggestBytes) {
            biggestBytes = bytes;
            biggestHeld = held;
            biggestFiles = files;
            biggestSeconds = seconds;
            biggestName = name;
        }
    }

    uint32_t groupFilesNotNamed = 0;
    uint32_t lowerBesideStock = 0;

    for (const std::string& name : groups) {
        IsGroup(name, rootName);
        const auto root = facts.find(rootName);

        if (root == facts.end()) {
            stock.groupsWithoutRoot++;
            continue;
        }

        if (root->second.filesByNumber) {
            if (!groupFilesSeen.count(name)) {
                groupFilesNotNamed++;
                printf("not named by its root: %s\n", name.c_str());
            }

            continue;
        }

        // A stock root names no file of a lower level of detail: one that lies beside it is never opened.
        if (name.find("_lod") != std::string::npos) {
            lowerBesideStock++;
            continue;
        }

        File file;
        const double start = Seconds();

        if (!ReadFile(name, file)) {
            stock.groupsMissing++;
            continue;
        }

        uint64_t held = 0;
        readGroup(name, file, nullptr, root->second, 0, stock, held);
        stock.seconds += Seconds() - start;
    }

    const auto print = [](const char* kind, const Counts& counts) {
        printf("%s roots: %u read, %u refused, %u named by a list and not in the archives\n", kind, counts.rootsRead, counts.rootsRefused, counts.rootsMissing);
        printf("%s groups: %u read and %u of a lower level, %u refused, %u not in the archives, %u whose root was not read, %u with more corners than 16 bits name\n", kind,
            counts.groupsRead, counts.lowerRead, counts.groupsRefused, counts.groupsMissing, counts.groupsWithoutRoot, counts.groupsTooWide);
        printf("%s bytes: %llu in the files read, %llu held in the structures; %.2f s\n", kind, static_cast<unsigned long long>(counts.fileBytes),
            static_cast<unsigned long long>(counts.heldBytes), counts.seconds);
    };

    print("stock", stock);
    paintedOutsides.Print();
    stockBatches.Print();
    print("newer", modern);

    if (modern.rootsRead) {
        printf("newer groups: %u named by the tables, %u by the name of their root; %u group files no root names\n", groupsNamedByTable, groupsNamedByRoot, groupFilesNotNamed);
        printf("biggest newer building: %s, %u files, %llu bytes, %llu held, %.3f s\n", biggestName.c_str(), biggestFiles, static_cast<unsigned long long>(biggestBytes),
            static_cast<unsigned long long>(biggestHeld), biggestSeconds);
        printf("doodads of the roots: %u, %u of them in %u roots with a colour scaled by another number than 1, from %.3f to %.3f; most in %s (%u)\n", doodadCount, scaledDoodads, rootsWithScaled,
            leastScale, mostScale, mostScaledName.c_str(), mostScaled);
        printf("last level in the second facts of a group: %u groups; %u differ from the last file their root names; "
               "largest %u; largest unknown number after it %u\n",
            lastLevelGroups, lastLevelDifferent, lastLevelMost, unknownMost);
        printf("newer groups with an ambient colour of their own: %u; first colours: %llu vertices, red %llu, green %llu, blue %llu, outside %llu\n", modernLight.ownAmbient,
            static_cast<unsigned long long>(modernLight.vertices), static_cast<unsigned long long>(modernLight.red), static_cast<unsigned long long>(modernLight.green),
            static_cast<unsigned long long>(modernLight.blue), static_cast<unsigned long long>(modernLight.outside));
        printf("point lights of the newer groups: %u, %u of them end after they start, the brightest %.2f\n", modernLight.points, modernLight.pointsInOrder,
            static_cast<double>(modernLight.brightestPoint));
        printf("lamps: %u groups, %llu vertices with a light kept for them, %llu of them lit; %.2f ms for all, %.2f ms at most (%s)\n", lampCounts.groups, static_cast<unsigned long long>(lampCounts.vertices),
            static_cast<unsigned long long>(lampCounts.lit), lampCounts.seconds * 1000.0, lampCounts.longest * 1000.0, lampCounts.longestName.c_str());
        textures.Print("textures");
        models.Print("models");
    }

    printf("liquids without a material of their root: %u\n", liquidsWithoutMaterial);
    printf("files of a lower level beside a stock root, which opens none: %u\n", lowerBesideStock);

    for (const auto& [tag, count] : unknown) {
        printf("unknown chunk %s in %u files\n", tag.c_str(), count);
    }

    for (const auto& [tag, count] : unread) {
        printf("chunk not read yet %s in %u files\n", tag.c_str(), count);
    }

    printf("chunks: %zu unknown tags, %zu known and not read yet\n", unknown.size(), unread.size());

    if (damagedSeconds && !samples.empty()) {
        Random random;
        uint64_t copies = 0;
        uint64_t accepted = 0;
        const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(damagedSeconds) * 1000;

        while (GetTickCount64() < end) {
            for (uint32_t i = 0; i < 64; i++) {
                const Sample& sample = samples[random.Below(samples.size())];
                const std::unique_ptr<GuardedBytes> copy = Damage(sample.file, random);
                ReadReport report;

                if (sample.isRoot) {
                    const std::unique_ptr<BuildingRoot> root = ReadBuildingRoot(copy->All(), report);
                    accepted += root != nullptr;
                    faults += root && !Use(*root);
                } else {
                    const std::unique_ptr<BuildingGroup> group = ReadBuildingGroup(copy->All(), sample.facts, report, sample.level);
                    accepted += group != nullptr;
                    faults += group && !Use(*group, sample.facts);
                }

                copies++;
            }
        }

        printf("damaged copies: %llu read from %zu files in %u s, %llu accepted and used, %llu refused, %u faults\n", static_cast<unsigned long long>(copies), samples.size(), damagedSeconds,
            static_cast<unsigned long long>(accepted), static_cast<unsigned long long>(copies - accepted), faults);
    }

    const bool wide = CheckWideGroup();
    const bool lamps = CheckOddLamps();
    const bool light = CheckStockLight();
    fflush(stdout);
    return wide && lamps && light && !stock.rootsRefused && !stock.groupsRefused && !modern.rootsRefused && !modern.groupsRefused && !modern.groupsMissing && !faults;
}
