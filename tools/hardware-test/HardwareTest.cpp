#include <windows.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>
#include "engine/base/Processor.h"
#include "game/app/console/HardwareChoice.h"

namespace {
    int s_failed = 0;

    void Check(bool passed, const char* what, int line) {
        if (!passed) {
            s_failed++;
            printf("line %d failed: %s\n", line, what);
        }
    }
}

#define CHECK(condition) Check((condition), #condition, __LINE__)

static void TestRefreshRate() {
    using HardwareChoice::NearestRefreshRate;

    // A 4K screen that also has film rates: the lowest is never the answer to a rate it lacks.
    const std::vector<uint32_t> television = { 23, 24, 25, 29, 30, 50, 59, 60 };
    CHECK(NearestRefreshRate(television, 75) == 60);
    CHECK(NearestRefreshRate(television, 60) == 60);
    CHECK(NearestRefreshRate(television, 144) == 60);

    const std::vector<uint32_t> fast = { 60, 100, 120, 144, 165 };
    CHECK(NearestRefreshRate(fast, 75) == 60);
    CHECK(NearestRefreshRate(fast, 240) == 165);
    CHECK(NearestRefreshRate(fast, 143) == 144);
    // As near on both sides: the higher.
    CHECK(NearestRefreshRate(fast, 80) == 100);
    CHECK(NearestRefreshRate(fast, 110) == 120);

    // The driver gives 59 for 59.94 Hz and the settings ask for 60.
    CHECK(NearestRefreshRate({ 59, 74 }, 60) == 59);
    CHECK(NearestRefreshRate({ 74 }, 75) == 74);
    CHECK(NearestRefreshRate({ 60, 60, 60 }, 0) == 60);
    CHECK(NearestRefreshRate({}, 60) == 0);
}

static void TestProcessorClass() {
    using HardwareChoice::IsSlowProcessor;

    // A laptop sold at 1.1 GHz with four cores, and a desktop whose name gives no speed.
    CHECK(!IsSlowProcessor(8, 1100));
    CHECK(!IsSlowProcessor(32, 4300));
    CHECK(!IsSlowProcessor(4, 1300));
    CHECK(!IsSlowProcessor(2, 2400));
    CHECK(!IsSlowProcessor(2, 0));
    CHECK(IsSlowProcessor(2, 1100));
    CHECK(IsSlowProcessor(1, 1500));
}

// ---- The layout of the cores. Each computer below is written as the system reports it: one line a core, with the
// group and the mask of its processors and its efficiency class, then one line a cache.

struct CoreReport {
    uint16_t group;
    uint64_t mask;
    uint8_t efficiencyClass;
};

struct CacheReport {
    uint8_t level;
    std::vector<Processor::ProcessorSet> processors;
};

/** The buffer GetLogicalProcessorInformationEx(RelationAll) fills for such a computer. */
static std::vector<std::byte> SystemInformation(std::span<const CoreReport> cores, std::span<const CacheReport> caches) {
    std::vector<std::byte> buffer;

    // The masks of a cache beyond the first follow it, inside the record or past its end.
    constexpr size_t MORE_MASKS = offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Cache) + offsetof(CACHE_RELATIONSHIP, GroupMasks) + sizeof(GROUP_AFFINITY);

    const auto append = [&buffer](SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX record, std::span<const GROUP_AFFINITY> moreMasks) {
        record.Size = static_cast<DWORD>(std::max(sizeof(record), MORE_MASKS + moreMasks.size_bytes()));

        const size_t start = buffer.size();
        buffer.resize(start + record.Size);
        memcpy(buffer.data() + start, &record, sizeof(record));
        memcpy(buffer.data() + start + MORE_MASKS, moreMasks.data(), moreMasks.size_bytes());
    };

    for (const CoreReport& core : cores) {
        SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX record = {};
        record.Relationship = RelationProcessorCore;
        record.Processor.Flags = (core.mask & (core.mask - 1)) ? LTP_PC_SMT : 0;
        record.Processor.EfficiencyClass = core.efficiencyClass;
        record.Processor.GroupCount = 1;
        record.Processor.GroupMask[0].Group = core.group;
        record.Processor.GroupMask[0].Mask = core.mask;
        append(record, {});
    }

    for (const CacheReport& cache : caches) {
        std::vector<GROUP_AFFINITY> masks;

        for (const Processor::ProcessorSet& set : cache.processors) {
            GROUP_AFFINITY mask = {};
            mask.Group = set.group;
            mask.Mask = set.mask;
            masks.push_back(mask);
        }

        SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX record = {};
        record.Relationship = RelationCache;
        record.Cache.Level = cache.level;
        record.Cache.Type = CacheUnified;
        // Systems before caches across groups leave the count at zero for one mask.
        record.Cache.GroupCount = masks.size() > 1 ? static_cast<WORD>(masks.size()) : 0;
        record.Cache.GroupMask = masks[0];
        append(record, std::span<const GROUP_AFFINITY>(masks).subspan(1));
    }

    return buffer;
}

/** Cores of `threads` processors each, from processor `first` of a group on. */
static void AddCores(std::vector<CoreReport>& cores, uint32_t count, uint32_t threads, uint32_t first, uint8_t efficiencyClass = 0, uint16_t group = 0) {
    for (uint32_t i = 0; i < count; i++) {
        cores.push_back({ group, ((1ull << threads) - 1) << (first + i * threads), efficiencyClass });
    }
}

static uint64_t Processors(uint32_t count, uint32_t first = 0) {
    return (count >= 64 ? ~0ull : (1ull << count) - 1) << first;
}

static void TestLayout() {
    using Processor::Layout;
    using Processor::ReadLayout;

    // Two chiplets of eight cores with two processors each and a cache a chiplet: 16 cores, 32 processors, as
    // "HardwareTest -layout" prints it on such a computer.
    std::vector<CoreReport> cores;
    AddCores(cores, 16, 2, 0);
    const std::vector<CacheReport> chipletCaches = { { 3, { { 0, Processors(16) } } }, { 3, { { 0, Processors(16, 16) } } } };
    const std::vector<std::byte> twoChiplets = SystemInformation(cores, chipletCaches);

    Layout layout = ReadLayout(twoChiplets, { { 0, Processors(32) } });
    CHECK(layout.processors == 32);
    CHECK(layout.cores.size() == 16);
    CHECK(layout.fastCores == 16);
    CHECK(layout.fastCaches == 2);
    CHECK(layout.cores[7].cache == layout.cores[0].cache);
    CHECK(layout.cores[8].cache != layout.cores[0].cache);
    CHECK(layout.workers == 7);

    // The same computer with the process held to two processors, of one core then of two, to four, and to one.
    layout = ReadLayout(twoChiplets, { { 0, 0x3 } });
    CHECK(layout.processors == 2);
    CHECK(layout.cores.size() == 1);
    CHECK(layout.workers == 1);

    layout = ReadLayout(twoChiplets, { { 0, 0x5 } });
    CHECK(layout.processors == 2);
    CHECK(layout.cores.size() == 2);
    CHECK(layout.workers == 1);

    layout = ReadLayout(twoChiplets, { { 0, 0xF } });
    CHECK(layout.processors == 4);
    CHECK(layout.cores.size() == 2);
    CHECK(layout.workers == 1);

    layout = ReadLayout(twoChiplets, { { 0, 0x1 } });
    CHECK(layout.processors == 1);
    CHECK(layout.workers == 0);

    // Held to the second chiplet and half of the first: the whole chiplet comes first.
    layout = ReadLayout(twoChiplets, { { 0, Processors(24, 8) } });
    CHECK(layout.cores.size() == 12);
    CHECK(layout.workers == 7);

    // All its processors, and the time of two of them.
    layout = ReadLayout(twoChiplets, { { 0, Processors(32) } }, 2);
    CHECK(layout.processors == 32);
    CHECK(layout.workers == 1);

    // Eight fast cores of two processors and sixteen slow ones of one, under one cache.
    cores.clear();
    AddCores(cores, 8, 2, 0, 1);
    AddCores(cores, 16, 1, 16, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(32) } } } } }), { { 0, Processors(32) } });
    CHECK(layout.processors == 32);
    CHECK(layout.cores.size() == 24);
    CHECK(layout.fastCores == 8);
    CHECK(layout.workers == 7);

    // Two fast cores and eight slow ones: four slow ones stand for the two fast cores missing.
    cores.clear();
    AddCores(cores, 2, 2, 0, 1);
    AddCores(cores, 8, 1, 4, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(12) } } } } }), { { 0, Processors(12) } });
    CHECK(layout.fastCores == 2);
    CHECK(layout.workers == 5);

    // Four fast cores and four slow ones: the fast ones are enough.
    cores.clear();
    AddCores(cores, 4, 2, 0, 1);
    AddCores(cores, 4, 1, 8, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(12) } } } } }), { { 0, Processors(12) } });
    CHECK(layout.fastCores == 4);
    CHECK(layout.workers == 3);

    // One fast core and four slow ones: every core is needed.
    cores.clear();
    AddCores(cores, 1, 1, 0, 1);
    AddCores(cores, 4, 1, 1, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(5) } } } } }), { { 0, Processors(5) } });
    CHECK(layout.fastCores == 1);
    CHECK(layout.workers == 4);

    // Three fast cores and four slow ones: two slow ones for the fast core missing.
    cores.clear();
    AddCores(cores, 3, 2, 0, 1);
    AddCores(cores, 4, 1, 6, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(10) } } } } }), { { 0, Processors(10) } });
    CHECK(layout.workers == 4);

    // Eight fast cores and sixteen slow ones again.
    cores.clear();
    AddCores(cores, 8, 2, 0, 1);
    AddCores(cores, 16, 1, 16, 0);

    // The same held to its slow cores: they are then the fastest it has.
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(32) } } } } }), { { 0, Processors(16, 16) } });
    CHECK(layout.fastCores == 16);
    CHECK(layout.workers == 15);

    // Eight cores, a cache for four: both groups are needed to reach eight.
    cores.clear();
    AddCores(cores, 8, 2, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(8) } } }, { 3, { { 0, Processors(8, 8) } } } } }), { { 0, Processors(16) } });
    CHECK(layout.fastCaches == 2);
    CHECK(layout.workers == 7);

    // Six cores, a cache for three.
    cores.clear();
    AddCores(cores, 6, 2, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(6) } } }, { 3, { { 0, Processors(6, 6) } } } } }), { { 0, Processors(12) } });
    CHECK(layout.workers == 5);

    // Sixteen cores under one cache.
    cores.clear();
    AddCores(cores, 16, 2, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 2, { { 0, 0x3 } } }, { 3, { { 0, Processors(32) } } } } }), { { 0, Processors(32) } });
    CHECK(layout.fastCaches == 1);
    CHECK(layout.workers == 15);

    // Four cores without a second processor.
    cores.clear();
    AddCores(cores, 4, 1, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(4) } } } } }), { { 0, Processors(4) } });
    CHECK(layout.workers == 3);

    // Two cores of two processors.
    cores.clear();
    AddCores(cores, 2, 2, 0);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, Processors(4) } } } } }), { { 0, Processors(4) } });
    CHECK(layout.workers == 1);

    // 64 cores of two processors in two processor groups, a cache for four cores.
    cores.clear();
    AddCores(cores, 32, 2, 0, 0, 0);
    AddCores(cores, 32, 2, 0, 0, 1);
    std::vector<CacheReport> caches;

    for (uint16_t group = 0; group < 2; group++) {
        for (uint32_t first = 0; first < 64; first += 8) {
            caches.push_back({ 3, { { group, Processors(8, first) } } });
        }
    }

    const std::vector<std::byte> twoGroups = SystemInformation(cores, caches);
    layout = ReadLayout(twoGroups, { { 0, ~0ull }, { 1, ~0ull } });
    CHECK(layout.processors == 128);
    CHECK(layout.cores.size() == 64);
    CHECK(layout.fastCaches == 16);
    CHECK(layout.workers == 7);

    // The same with the process in its second group only, as before Windows 11.
    layout = ReadLayout(twoGroups, { { 1, ~0ull } });
    CHECK(layout.processors == 64);
    CHECK(layout.cores.size() == 32);
    CHECK(layout.cores[0].processors.group == 1);
    CHECK(layout.workers == 7);

    // A cache that names processors of both groups, as the systems that know of such caches report it.
    cores.clear();
    AddCores(cores, 4, 1, 0, 0, 0);
    AddCores(cores, 4, 1, 0, 0, 1);
    layout = ReadLayout(SystemInformation(cores, { { { 3, { { 0, 0xF }, { 1, 0xF } } } } }), { { 0, 0xF }, { 1, 0xF } });
    CHECK(layout.cores.size() == 8);
    CHECK(layout.fastCaches == 1);
    CHECK(layout.workers == 7);

    // A virtual machine: four processors shown as four cores, and no cache.
    cores.clear();
    AddCores(cores, 4, 1, 0);
    layout = ReadLayout(SystemInformation(cores, {}), { { 0, Processors(4) } });
    CHECK(layout.cores.size() == 4);
    CHECK(layout.fastCaches == 1);
    CHECK(layout.workers == 3);

    // A system that reports nothing: the processors allowed count as cores.
    layout = ReadLayout({}, { { 0, Processors(6) } });
    CHECK(layout.processors == 6);
    CHECK(layout.cores.size() == 6);
    CHECK(layout.workers == 5);

    layout = ReadLayout({}, {});
    CHECK(layout.processors == 1);
    CHECK(layout.workers == 0);

    // A buffer cut in the middle of a record is read up to the cut.
    std::vector<std::byte> cut = twoChiplets;
    cut.resize(cut.size() - 20);
    layout = ReadLayout(cut, { { 0, Processors(32) } });
    CHECK(layout.cores.size() == 16);
}

static void TestFeatures() {
    using Processor::FeatureWords;
    using Processor::Features;
    using Processor::Level;
    using Processor::ReadFeatures;

    // Leaf 1 ECX and leaf 7 EBX of three processors: without AVX, with AVX2, with AVX-512.
    const uint32_t leaf1Sse42 = 0x0098E3FD;
    const uint32_t leaf1Avx = 0x7FFAFBFF;
    const uint32_t leaf7Avx2 = 0x029C67AF;
    const uint32_t leaf7Avx512 = 0xF1BF07AB;

    Features features = ReadFeatures({ leaf1Sse42, 0, 0 });
    CHECK(features.level == Level::Sse2);
    CHECK(features.ssse3 && features.sse41 && features.sse42);
    CHECK(!features.f16c && !features.bmi2);

    features = ReadFeatures({ leaf1Avx, leaf7Avx2, 0x7 });
    CHECK(features.level == Level::Avx2);
    CHECK(features.f16c && features.bmi2 && features.pclmul && features.aes);

    features = ReadFeatures({ leaf1Avx, leaf7Avx512, 0xE7 });
    CHECK(features.level == Level::Avx512);
    CHECK(features.sha);

    // The system saves the 256 bit registers and not the 512 bit ones.
    CHECK(ReadFeatures({ leaf1Avx, leaf7Avx512, 0x7 }).level == Level::Avx2);

    // The system saves no wide register, or cannot be asked: the bits of the processor alone do not count.
    features = ReadFeatures({ leaf1Avx, leaf7Avx512, 0x3 });
    CHECK(features.level == Level::Sse2);
    CHECK(!features.f16c && features.sse42);
    CHECK(ReadFeatures({ leaf1Avx & ~(1u << 27), leaf7Avx512, 0xE7 }).level == Level::Sse2);

    // A level forced from outside only lowers.
    CHECK(ReadFeatures({ leaf1Avx, leaf7Avx512, 0xE7 }, Level::Avx2).level == Level::Avx2);
    CHECK(ReadFeatures({ leaf1Avx, leaf7Avx2, 0x7 }, Level::Avx512).level == Level::Avx2);
    features = ReadFeatures({ leaf1Avx, leaf7Avx512, 0xE7 }, Level::Sse2);
    CHECK(features.level == Level::Sse2);
    CHECK(!features.ssse3 && !features.sse42 && !features.pclmul && !features.f16c && !features.sha);

    Level level = Level::Avx512;
    CHECK(Processor::ParseLevel("sse2", level) && level == Level::Sse2);
    CHECK(Processor::ParseLevel("avx2", level) && level == Level::Avx2);
    CHECK(Processor::ParseLevel("avx512", level) && level == Level::Avx512);
    CHECK(!Processor::ParseLevel("", level) && !Processor::ParseLevel("avx", level) && level == Level::Avx512);
}

/** Prints the computer it runs on as TestLayout writes one. */
static void TestAffinityMask() {
    CHECK(Processor::GetAffinityMaskLimit(1) == 0x1);
    CHECK(Processor::GetAffinityMaskLimit(2) == 0x3);
    CHECK(Processor::GetAffinityMaskLimit(31) == 0x7FFFFFFF);
    CHECK(Processor::GetAffinityMaskLimit(32) == 0xFFFFFFFF);
    CHECK(Processor::GetAffinityMaskLimit(33) == 0x1FFFFFFFF);
    CHECK(Processor::GetAffinityMaskLimit(48) == 0xFFFFFFFFFFFF);
    CHECK(Processor::GetAffinityMaskLimit(63) == 0x7FFFFFFFFFFFFFFF);
    CHECK(Processor::GetAffinityMaskLimit(64) == UINT64_MAX);
    CHECK(Processor::GetAffinityMaskLimit(128) == UINT64_MAX);
}

static int PrintLayout() {
    DWORD size = 0;
    GetLogicalProcessorInformationEx(RelationAll, nullptr, &size);
    std::vector<std::byte> buffer(size);

    if (!GetLogicalProcessorInformationEx(RelationAll, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &size)) {
        printf("the system gives no layout\n");
        return 1;
    }

    for (size_t offset = 0; offset < size;) {
        const auto& record = *reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);

        if (record.Relationship == RelationProcessorCore) {
            printf("core  group %u mask %016llx class %u\n", record.Processor.GroupMask[0].Group, static_cast<unsigned long long>(record.Processor.GroupMask[0].Mask), record.Processor.EfficiencyClass);
        } else if (record.Relationship == RelationCache && record.Cache.Type != CacheInstruction) {
            printf("cache level %u group %u mask %016llx groups %u\n", record.Cache.Level, record.Cache.GroupMask.Group, static_cast<unsigned long long>(record.Cache.GroupMask.Mask), record.Cache.GroupCount);
        }

        offset += record.Size;
    }

    printf("%s\n", Processor::Describe().c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "-layout") {
        return PrintLayout();
    }

    TestRefreshRate();
    TestProcessorClass();
    TestLayout();
    TestFeatures();
    TestAffinityMask();

    printf(s_failed ? "%d checks failed\n" : "all checks passed\n", s_failed);
    return s_failed;
}
