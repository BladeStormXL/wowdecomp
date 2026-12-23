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

/** A copy of a file with one kind of damage, in a block that ends exactly where it ends. */
std::unique_ptr<GuardedBytes> Damage(const File& file, Random& random) {
    size_t size = file.size;

    switch (random.Below(5)) {
        case 0: // cut short
            size = random.Below(file.size + 1);
            break;

        default:
            break;
    }

    auto guarded = std::make_unique<GuardedBytes>(size);
    GuardedBytes& copy = *guarded;
    memcpy(copy.bytes, file.bytes.get(), copy.size);

    if (copy.size < 4) {
        return guarded;
    }

    const uint32_t kind = random.Below(4);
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
                    accepted += ReadBuildingRoot(copy->All(), report) != nullptr;
                } else {
                    accepted += ReadBuildingGroup(copy->All(), sampleFacts[sample], report) != nullptr;
                }

                copies++;
            }
        }

        printf("damaged copies: %llu read from %zu files in %u s, %llu accepted, %llu refused, no fault\n", static_cast<unsigned long long>(copies), samples.size(), damagedSeconds,
            static_cast<unsigned long long>(accepted), static_cast<unsigned long long>(copies - accepted));
    }

    fflush(stdout);
    return !rootsRefused && !groupsRefused;
}
