#include "tools/render-bench/Buildings.h"
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/buildings/BuildingRead.h"
#include "tools/render-bench/Startup.h"

// See Buildings.h.

namespace {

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

/** "name_012.wmo" is a group of "name.wmo". */
bool IsGroup(const std::string& name, std::string& root) {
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

    for (const BuildingMaterial& material : root.materials) {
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
        if (doodad.model.name >= names) {
            return Fault("a doodad name outside the names");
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

    if (faces.indices16.size() + faces.indices32.size() != faces.CornerCount() || faces.material.size() != faces.Count()) {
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

    if (group.normals.size() != vertices || group.texCoords[0].size() != vertices || (!group.texCoords[1].empty() && group.texCoords[1].size() != vertices)) {
        return Fault("normals or texture coordinates of another length than the vertices");
    }

    if ((!group.colors.empty() && group.colors.size() < vertices) || (!group.colors2.empty() && group.colors2.size() < vertices)) {
        return Fault("fewer vertex colours than vertices");
    }

    if (static_cast<uint64_t>(group.transBatchCount) + group.intBatchCount + group.extBatchCount > group.batches.size()) {
        return Fault("fewer batches than counted");
    }

    for (const BuildingBatch& batch : group.batches) {
        if (static_cast<uint64_t>(batch.indexStart) + batch.count > faces.CornerCount() || batch.material >= root.materialCount) {
            return Fault("a batch outside the corners or the materials");
        }

        if (batch.count && batch.vertexEnd >= vertices) {
            return Fault("a batch outside the vertices");
        }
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
    std::map<std::string, uint32_t> unknown;
    std::vector<File> samples;
    std::vector<BuildingRootFacts> sampleFacts;
    std::vector<bool> sampleIsRoot;
    uint32_t rootsRead = 0;
    uint32_t rootsRefused = 0;
    uint32_t rootsMissing = 0;
    uint32_t groupsRead = 0;
    uint32_t groupsRefused = 0;
    uint32_t groupsMissing = 0;
    uint32_t groupsWithoutRoot = 0;
    uint64_t fileBytes = 0;
    uint64_t heldBytes = 0;
    uint32_t faults = 0;
    const ULONGLONG start = GetTickCount64();

    // Every seventh file is kept for the damaged copies: a few hundred megabytes at most.
    const auto keep = [&](File& file, const BuildingRootFacts& rootFacts, bool isRoot, size_t index) {
        if (damagedSeconds && index % 7 == 0) {
            samples.push_back(std::move(file));
            sampleFacts.push_back(rootFacts);
            sampleIsRoot.push_back(isRoot);
        }
    };

    for (size_t i = 0; i < roots.size(); i++) {
        File file;

        if (!ReadFile(roots[i], file)) {
            rootsMissing++;
            continue;
        }

        ReadReport report;
        const std::unique_ptr<BuildingRoot> root = ReadBuildingRoot(file.All(), report);

        if (report.unknownChunk) {
            unknown[TagText(report.unknownChunk)]++;
        }

        if (!root) {
            rootsRefused++;
            printf("refused %s: %s: %s\n", roots[i].c_str(), TagText(report.chunk).c_str(), report.reason);
            continue;
        }

        rootsRead++;
        faults += !Use(*root);
        fileBytes += file.size;
        heldBytes += root->block.size;
        facts[roots[i]] = BuildingRootFacts(*root);
        keep(file, BuildingRootFacts(), true, i);
    }

    for (size_t i = 0; i < groups.size(); i++) {
        IsGroup(groups[i], rootName);
        const auto root = facts.find(rootName);

        if (root == facts.end()) {
            groupsWithoutRoot++;
            continue;
        }

        File file;

        if (!ReadFile(groups[i], file)) {
            groupsMissing++;
            continue;
        }

        ReadReport report;
        const std::unique_ptr<BuildingGroup> group = ReadBuildingGroup(file.All(), root->second, report);

        if (report.unknownChunk) {
            unknown[TagText(report.unknownChunk)]++;
        }

        if (!group) {
            groupsRefused++;
            printf("refused %s: %s: %s\n", groups[i].c_str(), TagText(report.chunk).c_str(), report.reason);
            continue;
        }

        groupsRead++;
        faults += !Use(*group, root->second);

        if ((group->flags & BuildingGroup::F_HAS_LIQUID) && group->liquid.material == BuildingLiquid::NO_MATERIAL) {
            puts(("liquid without a material of its root: " + groups[i]).c_str());
        }

        fileBytes += file.size;
        heldBytes += group->block.size;
        keep(file, root->second, false, i);
    }

    printf("roots: %u read, %u refused, %u named by a list and not in the archives\n", rootsRead, rootsRefused, rootsMissing);
    printf("groups: %u read, %u refused, %u not in the archives, %u whose root was not read\n", groupsRead, groupsRefused, groupsMissing, groupsWithoutRoot);
    printf("bytes: %llu in the files read, %llu held in the structures; %.1f s\n", static_cast<unsigned long long>(fileBytes), static_cast<unsigned long long>(heldBytes),
        static_cast<double>(GetTickCount64() - start) * 0.001);

    for (const auto& [tag, count] : unknown) {
        printf("unknown chunk %s in %u files\n", tag.c_str(), count);
    }

    if (damagedSeconds && !samples.empty()) {
        Random random;
        uint64_t copies = 0;
        uint64_t accepted = 0;
        const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(damagedSeconds) * 1000;

        while (GetTickCount64() < end) {
            for (uint32_t i = 0; i < 64; i++) {
                const size_t sample = random.Below(samples.size());
                const std::unique_ptr<GuardedBytes> copy = Damage(samples[sample], random);
                ReadReport report;

                if (sampleIsRoot[sample]) {
                    const std::unique_ptr<BuildingRoot> root = ReadBuildingRoot(copy->All(), report);
                    accepted += root != nullptr;
                    faults += root && !Use(*root);
                } else {
                    const std::unique_ptr<BuildingGroup> group = ReadBuildingGroup(copy->All(), sampleFacts[sample], report);
                    accepted += group != nullptr;
                    faults += group && !Use(*group, sampleFacts[sample]);
                }

                copies++;
            }
        }

        printf("damaged copies: %llu read from %zu files in %u s, %llu accepted and used, %llu refused, %u faults\n", static_cast<unsigned long long>(copies), samples.size(), damagedSeconds,
            static_cast<unsigned long long>(accepted), static_cast<unsigned long long>(copies - accepted), faults);
    }

    fflush(stdout);
    return !rootsRefused && !groupsRefused && !faults;
}
