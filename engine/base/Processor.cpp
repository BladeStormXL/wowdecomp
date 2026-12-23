#include "engine/base/Processor.h"

#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cpuid.h>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <immintrin.h>
#include <mutex>

namespace {
    using Processor::Core;
    using Processor::Features;
    using Processor::FeatureWords;
    using Processor::Layout;
    using Processor::Level;
    using Processor::ProcessorSet;

    constexpr uint32_t ENOUGH_CORES = 8;
    // Under this many fast cores, slow ones are worth their wake-ups: two of them for each fast core missing, as a slow
    // core does about half the work of a fast one.
    constexpr uint32_t FEW_FAST_CORES = 4;
    constexpr uint32_t SLOW_CORES_FOR_A_FAST_ONE = 2;

    constexpr uint32_t LEAF1_ECX_PCLMUL = 1u << 1;
    constexpr uint32_t LEAF1_ECX_SSSE3 = 1u << 9;
    constexpr uint32_t LEAF1_ECX_SSE41 = 1u << 19;
    constexpr uint32_t LEAF1_ECX_SSE42 = 1u << 20;
    constexpr uint32_t LEAF1_ECX_AES = 1u << 25;
    constexpr uint32_t LEAF1_ECX_OSXSAVE = 1u << 27;
    constexpr uint32_t LEAF1_ECX_AVX = 1u << 28;
    constexpr uint32_t LEAF1_ECX_F16C = 1u << 29;
    constexpr uint32_t LEAF7_EBX_AVX2 = 1u << 5;
    constexpr uint32_t LEAF7_EBX_BMI2 = 1u << 8;
    constexpr uint32_t LEAF7_EBX_AVX512F = 1u << 16;
    constexpr uint32_t LEAF7_EBX_AVX512DQ = 1u << 17;
    constexpr uint32_t LEAF7_EBX_SHA = 1u << 29;
    constexpr uint32_t LEAF7_EBX_AVX512BW = 1u << 30;
    constexpr uint32_t LEAF7_EBX_AVX512VL = 1u << 31;
    constexpr uint32_t LEAF7_EBX_AVX512 = LEAF7_EBX_AVX512F | LEAF7_EBX_AVX512DQ | LEAF7_EBX_AVX512BW | LEAF7_EBX_AVX512VL;

    // The registers the system must save: the two halves of the 256 bit ones, then the masks and the 512 bit ones.
    constexpr uint64_t SAVED_STATE_AVX = 0x6;
    constexpr uint64_t SAVED_STATE_AVX512 = 0xE6;

    constexpr std::array<const char*, 3> LEVEL_NAMES = { "sse2", "avx2", "avx512" };

    uint32_t CountProcessors(uint64_t mask) {
        return static_cast<uint32_t>(__builtin_popcountll(mask));
    }

    uint64_t MaskOf(const std::vector<ProcessorSet>& sets, uint16_t group) {
        uint64_t mask = 0;

        for (const ProcessorSet& set : sets) {
            if (set.group == group) {
                mask |= set.mask;
            }
        }

        return mask;
    }

    uint64_t LowProcessors(uint32_t count) {
        return count >= 64 ? ~0ull : (1ull << count) - 1;
    }

    /** The rule of Processor::ReadLayout, on cores whose caches are numbered. */
    void CountWorkers(Layout& layout, uint32_t budget) {
        uint8_t fastClass = 0;

        for (const Core& core : layout.cores) {
            fastClass = std::max(fastClass, core.efficiencyClass);
        }

        // The fast cores of each cache, the largest group first; groups of one size stay in the order of the system.
        std::vector<uint32_t> groups;

        for (const Core& core : layout.cores) {
            if (core.efficiencyClass == fastClass) {
                groups.resize(std::max<size_t>(groups.size(), core.cache + 1));
                groups[core.cache]++;
            }
        }

        groups.erase(std::remove(groups.begin(), groups.end(), 0u), groups.end());
        std::stable_sort(groups.begin(), groups.end(), std::greater<uint32_t>());

        uint32_t fastCores = 0;
        uint32_t threads = 0;

        for (const uint32_t group : groups) {
            fastCores += group;

            if (threads < ENOUGH_CORES) {
                threads += group;
            }
        }

        if (fastCores < FEW_FAST_CORES) {
            const uint32_t slowCores = static_cast<uint32_t>(layout.cores.size()) - fastCores;
            threads += std::min(slowCores, (FEW_FAST_CORES - fastCores) * SLOW_CORES_FOR_A_FAST_ONE);
        }

        if (threads == 1 && layout.processors > 1) {
            threads = 2;
        }

        layout.fastCores = std::max(fastCores, 1u);
        layout.fastCaches = std::max<uint32_t>(static_cast<uint32_t>(groups.size()), 1);
        layout.workers = std::min(std::max(threads, 1u), std::max(budget, 1u)) - 1;
    }

    __attribute__((target("xsave"))) uint64_t ReadSavedState() {
        return _xgetbv(0);
    }

    struct Identity {
        FeatureWords words;
        std::string vendor;
        std::string brand;
    };

    Identity ReadIdentity() {
        Identity identity;
        unsigned int eax = 0;
        unsigned int ebx = 0;
        unsigned int ecx = 0;
        unsigned int edx = 0;

        if (__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
            // The twelve letters come in EBX, EDX, ECX.
            const std::array<unsigned int, 3> vendor = { ebx, edx, ecx };
            identity.vendor.assign(reinterpret_cast<const char*>(vendor.data()), sizeof(vendor));
        }

        if (__get_cpuid(1, &eax, &ebx, &ecx, &edx)) {
            identity.words.leaf1Ecx = ecx;
        }

        if (__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) {
            identity.words.leaf7Ebx = ebx;
        }

        if (identity.words.leaf1Ecx & LEAF1_ECX_OSXSAVE) {
            identity.words.savedState = ReadSavedState();
        }

        std::array<unsigned int, 12> brand = {};

        for (unsigned int part = 0; part < 3; part++) {
            if (!__get_cpuid(0x80000002 + part, &brand[4 * part], &brand[4 * part + 1], &brand[4 * part + 2], &brand[4 * part + 3])) {
                brand = {};
                break;
            }
        }

        const char* letters = reinterpret_cast<const char*>(brand.data());
        identity.brand.assign(letters, strnlen(letters, sizeof(brand)));
        identity.brand.erase(0, identity.brand.find_first_not_of(' '));
        identity.brand.erase(identity.brand.find_last_not_of(' ') + 1);

        return identity;
    }

    const Identity& GetIdentity() {
        static const Identity s_identity = ReadIdentity();
        return s_identity;
    }

    std::string ReadEnvironment(const char* name) {
        std::array<char, 32> value = {};
        const DWORD length = GetEnvironmentVariableA(name, value.data(), static_cast<DWORD>(value.size()));
        return length < value.size() ? std::string(value.data(), length) : std::string();
    }

    template <class Function>
    Function FindKernelFunction(const char* name) {
        return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), name)));
    }

    /** Keeps of `allowed` what `limit` has too. */
    void Intersect(std::vector<ProcessorSet>& allowed, const std::vector<ProcessorSet>& limit) {
        for (ProcessorSet& set : allowed) {
            set.mask &= MaskOf(limit, set.group);
        }

        allowed.erase(std::remove_if(allowed.begin(), allowed.end(), [](const ProcessorSet& set) { return !set.mask; }), allowed.end());
    }

    /** The CPU sets given to the process, which are empty unless another program chose some for it. */
    std::vector<ProcessorSet> ReadCpuSets() {
        // Windows 10 and later.
        using GetProcessDefaultCpuSetsFunction = BOOL (WINAPI*)(HANDLE, PULONG, ULONG, PULONG);
        using GetSystemCpuSetInformationFunction = BOOL (WINAPI*)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
        const auto getProcessDefaultCpuSets = FindKernelFunction<GetProcessDefaultCpuSetsFunction>("GetProcessDefaultCpuSets");
        const auto getSystemCpuSetInformation = FindKernelFunction<GetSystemCpuSetInformationFunction>("GetSystemCpuSetInformation");

        std::vector<ProcessorSet> sets;

        if (!getProcessDefaultCpuSets || !getSystemCpuSetInformation) {
            return sets;
        }

        const HANDLE process = GetCurrentProcess();
        ULONG idCount = 0;
        getProcessDefaultCpuSets(process, nullptr, 0, &idCount);
        std::vector<ULONG> ids(idCount);

        if (ids.empty() || !getProcessDefaultCpuSets(process, ids.data(), idCount, &idCount)) {
            return sets;
        }

        ULONG size = 0;
        getSystemCpuSetInformation(nullptr, 0, &size, process, 0);
        std::vector<std::byte> buffer(size);

        if (buffer.empty() || !getSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(buffer.data()), size, &size, process, 0)) {
            return sets;
        }

        for (size_t offset = 0; offset + sizeof(SYSTEM_CPU_SET_INFORMATION) <= size;) {
            const auto& record = *reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(buffer.data() + offset);

            if (record.Type == CpuSetInformation && std::find(ids.begin(), ids.end(), record.CpuSet.Id) != ids.end()) {
                sets.push_back({ record.CpuSet.Group, 1ull << record.CpuSet.LogicalProcessorIndex });
            }

            if (!record.Size) {
                break;
            }

            offset += record.Size;
        }

        return sets;
    }

    std::vector<ProcessorSet> ReadAllowedProcessors() {
        const HANDLE process = GetCurrentProcess();
        std::vector<ProcessorSet> allowed;

        USHORT groupCount = 0;
        GetProcessGroupAffinity(process, &groupCount, nullptr);
        std::vector<USHORT> groups(groupCount);

        if (groups.empty() || !GetProcessGroupAffinity(process, &groupCount, groups.data())) {
            groups.assign(1, 0);
        }

        // The affinity mask is the one of the process only while it stays in one group.
        DWORD_PTR processMask = 0;
        DWORD_PTR systemMask = 0;

        if (groups.size() == 1 && GetProcessAffinityMask(process, &processMask, &systemMask) && processMask) {
            allowed.push_back({ groups[0], processMask });
        } else {
            for (const USHORT group : groups) {
                allowed.push_back({ group, LowProcessors(GetActiveProcessorCount(group)) });
            }

            // A job gives its processors group by group; outside of a job the question fails.
            std::vector<GROUP_AFFINITY> jobGroups(std::max<WORD>(GetActiveProcessorGroupCount(), 1));
            DWORD size = 0;

            if (QueryInformationJobObject(nullptr, JobObjectGroupInformationEx, jobGroups.data(), static_cast<DWORD>(jobGroups.size() * sizeof(GROUP_AFFINITY)), &size)) {
                std::vector<ProcessorSet> job;

                for (size_t i = 0; i < size / sizeof(GROUP_AFFINITY); i++) {
                    job.push_back({ jobGroups[i].Group, jobGroups[i].Mask });
                }

                Intersect(allowed, job);
            }
        }

        const std::vector<ProcessorSet> cpuSets = ReadCpuSets();

        if (!cpuSets.empty()) {
            Intersect(allowed, cpuSets);
        }

        if (allowed.empty()) {
            allowed.push_back({ 0, 1 });
        }

        return allowed;
    }

    /** The processors a job lets the process keep busy at once, when it caps its processor time. */
    uint32_t ReadProcessorBudget() {
        JOBOBJECT_CPU_RATE_CONTROL_INFORMATION rate = {};

        if (!QueryInformationJobObject(nullptr, JobObjectCpuRateControlInformation, &rate, sizeof(rate), nullptr) || !(rate.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_ENABLE)) {
            return UINT32_MAX;
        }

        // Parts in 10000 of the time of all the processors together.
        DWORD share = 0;

        if (rate.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_MIN_MAX_RATE) {
            // The lowest and the highest rate share the word: the highest is its upper half.
            share = rate.CpuRate >> 16;
        } else if (rate.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP) {
            share = rate.CpuRate;
        }

        if (!share) {
            return UINT32_MAX;
        }

        const double processors = static_cast<double>(share) * Processor::GetSystemProcessorCount() / 10000.0;
        return std::max(static_cast<uint32_t>(std::ceil(processors)), 1u);
    }

    std::vector<std::byte> ReadSystemInformation() {
        DWORD size = 0;
        GetLogicalProcessorInformationEx(RelationAll, nullptr, &size);
        std::vector<std::byte> buffer(size);

        if (buffer.empty() || !GetLogicalProcessorInformationEx(RelationAll, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &size)) {
            buffer.clear();
        } else {
            buffer.resize(size);
        }

        return buffer;
    }
}

Features Processor::ReadFeatures(const FeatureWords& words, Level limit) {
    Features features;

    if (limit == Level::Sse2) {
        return features;
    }

    features.ssse3 = (words.leaf1Ecx & LEAF1_ECX_SSSE3) != 0;
    features.sse41 = (words.leaf1Ecx & LEAF1_ECX_SSE41) != 0;
    features.sse42 = (words.leaf1Ecx & LEAF1_ECX_SSE42) != 0;
    features.pclmul = (words.leaf1Ecx & LEAF1_ECX_PCLMUL) != 0;
    features.aes = (words.leaf1Ecx & LEAF1_ECX_AES) != 0;
    features.sha = (words.leaf7Ebx & LEAF7_EBX_SHA) != 0;
    features.bmi2 = (words.leaf7Ebx & LEAF7_EBX_BMI2) != 0;

    const bool systemSaves = (words.leaf1Ecx & LEAF1_ECX_OSXSAVE) != 0;
    const bool avx = systemSaves && (words.leaf1Ecx & LEAF1_ECX_AVX) && (words.savedState & SAVED_STATE_AVX) == SAVED_STATE_AVX;

    features.f16c = avx && (words.leaf1Ecx & LEAF1_ECX_F16C);

    if (avx && (words.leaf7Ebx & LEAF7_EBX_AVX2)) {
        features.level = Level::Avx2;

        if (limit == Level::Avx512 && (words.leaf7Ebx & LEAF7_EBX_AVX512) == LEAF7_EBX_AVX512 && (words.savedState & SAVED_STATE_AVX512) == SAVED_STATE_AVX512) {
            features.level = Level::Avx512;
        }
    }

    return features;
}

bool Processor::ParseLevel(const std::string& name, Level& level) {
    const auto found = std::find(LEVEL_NAMES.begin(), LEVEL_NAMES.end(), name);

    if (found == LEVEL_NAMES.end()) {
        return false;
    }

    level = static_cast<Level>(found - LEVEL_NAMES.begin());
    return true;
}

const char* Processor::GetLevelName(Level level) {
    return LEVEL_NAMES[static_cast<size_t>(level)];
}

Layout Processor::ReadLayout(const std::vector<std::byte>& systemInformation, const std::vector<ProcessorSet>& allowed, uint32_t budget) {
    struct Cache {
        uint8_t level = 0;
        std::vector<ProcessorSet> processors;
    };

    Layout layout;
    std::vector<Cache> caches;
    // The processors of each core before the ones the process may not use are taken off: a cache names them all.
    std::vector<ProcessorSet> wholeCores;

    for (size_t offset = 0; offset + offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Processor) <= systemInformation.size();) {
        const auto& record = *reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(systemInformation.data() + offset);

        if (record.Size < offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Processor) || offset + record.Size > systemInformation.size()) {
            break;
        }

        if (record.Relationship == RelationProcessorCore && record.Processor.GroupCount >= 1) {
            const GROUP_AFFINITY& whole = record.Processor.GroupMask[0];
            const uint64_t usable = whole.Mask & MaskOf(allowed, whole.Group);

            if (usable) {
                Core core;
                core.processors = { whole.Group, usable };
                core.efficiencyClass = record.Processor.EfficiencyClass;
                layout.cores.push_back(core);
                wholeCores.push_back({ whole.Group, whole.Mask });
            }
        } else if (record.Relationship == RelationCache && (record.Cache.Type == CacheUnified || record.Cache.Type == CacheData)) {
            Cache cache;
            cache.level = record.Cache.Level;

            // Systems that know of caches across groups count the masks; the others leave the count at zero.
            const size_t count = std::max<size_t>(record.Cache.GroupCount, 1);

            for (size_t i = 0; i < count; i++) {
                cache.processors.push_back({ record.Cache.GroupMasks[i].Group, record.Cache.GroupMasks[i].Mask });
            }

            caches.push_back(std::move(cache));
        }

        offset += record.Size;
    }

    if (layout.cores.empty()) {
        for (const ProcessorSet& set : allowed) {
            for (uint32_t bit = 0; bit < 64; bit++) {
                if (set.mask & (1ull << bit)) {
                    Core core;
                    core.processors = { set.group, 1ull << bit };
                    layout.cores.push_back(core);
                    wholeCores.push_back(core.processors);
                }
            }
        }

        if (layout.cores.empty()) {
            layout.cores.emplace_back();
            layout.cores.back().processors.mask = 1;
            wholeCores.push_back(layout.cores.back().processors);
        }
    }

    // The number of a core's cache: the place of its last level cache among the ones in use, and one more number shared by
    // the cores no cache names.
    std::vector<size_t> used;

    for (size_t i = 0; i < layout.cores.size(); i++) {
        size_t last = caches.size();

        for (size_t c = 0; c < caches.size(); c++) {
            if ((MaskOf(caches[c].processors, wholeCores[i].group) & wholeCores[i].mask) && (last == caches.size() || caches[c].level > caches[last].level)) {
                last = c;
            }
        }

        auto place = std::find(used.begin(), used.end(), last);

        if (place == used.end()) {
            used.push_back(last);
            place = used.end() - 1;
        }

        layout.cores[i].cache = static_cast<uint32_t>(place - used.begin());
    }

    layout.processors = 0;

    for (const Core& core : layout.cores) {
        layout.processors += CountProcessors(core.processors.mask);
    }

    CountWorkers(layout, budget);
    return layout;
}

const Features& Processor::GetFeatures() {
    static const Features s_features = [] {
        Level limit = Level::Avx512;
        ParseLevel(ReadEnvironment("WOW_CPU_LEVEL"), limit);
        return ReadFeatures(GetIdentity().words, limit);
    }();

    return s_features;
}

Level Processor::GetLevel() {
    return GetFeatures().level;
}

Level Processor::GetOwnLevel() {
    return ReadFeatures(GetIdentity().words).level;
}

const std::string& Processor::GetVendor() {
    return GetIdentity().vendor;
}

const std::string& Processor::GetBrand() {
    return GetIdentity().brand;
}

namespace {
    struct CurrentLayout {
        std::mutex mutex;
        Layout layout;
        bool read = false;
        // What every pool asks about, kept apart for the question to cost nothing.
        std::atomic<uint32_t> processors = 0;
        std::atomic<uint32_t> workers = 0;
        std::atomic<uint32_t> workerLimit = UINT32_MAX;
    };

    CurrentLayout& GetCurrentLayout(bool readAgain) {
        static CurrentLayout s_current;
        std::lock_guard lock(s_current.mutex);

        if (!s_current.read || readAgain) {
            s_current.layout = Processor::ReadLayout(ReadSystemInformation(), ReadAllowedProcessors(), ReadProcessorBudget());
            s_current.processors = s_current.layout.processors;
            s_current.workers = s_current.layout.workers;
            s_current.read = true;
        }

        return s_current;
    }
}

Layout Processor::GetLayout() {
    CurrentLayout& current = GetCurrentLayout(false);
    std::lock_guard lock(current.mutex);
    return current.layout;
}

void Processor::RefreshLayout() {
    GetCurrentLayout(true);
}

uint32_t Processor::GetProcessorCount() {
    return GetCurrentLayout(false).processors;
}

uint32_t Processor::GetWorkerCount() {
    const CurrentLayout& current = GetCurrentLayout(false);
    uint32_t workers = current.workers;
    static const std::string s_asked = ReadEnvironment("WOW_JOB_WORKERS");

    if (!s_asked.empty()) {
        workers = static_cast<uint32_t>(strtoul(s_asked.c_str(), nullptr, 10));
    }

    return std::min(workers, current.workerLimit.load());
}

void Processor::SetWorkerLimit(uint32_t limit) {
    GetCurrentLayout(false).workerLimit = limit;
}

uint32_t Processor::GetBackgroundThreadCount() {
    return std::max((GetWorkerCount() + 1) / 2, 1u);
}

uint32_t Processor::GetSystemProcessorCount() {
    return std::max<DWORD>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS), 1);
}

uint32_t Processor::GetGroupProcessorCount() {
    USHORT groupCount = 1;
    USHORT group = 0;

    if (!GetProcessGroupAffinity(GetCurrentProcess(), &groupCount, &group)) {
        group = 0;
    }

    return std::max<DWORD>(GetActiveProcessorCount(group), 1);
}

uint64_t Processor::GetAffinityMaskLimit(uint32_t processors) {
    return processors >= 64 ? UINT64_MAX : (uint64_t{1} << processors) - 1;
}

std::string Processor::Describe() {
    const Layout layout = GetLayout();
    std::string text = std::string("level ") + GetLevelName(GetLevel());

    if (GetLevel() != GetOwnLevel()) {
        text += std::string(" (") + GetLevelName(GetOwnLevel()) + " lowered by WOW_CPU_LEVEL)";
    }

    text += ", " + std::to_string(layout.processors) + " of " + std::to_string(GetSystemProcessorCount()) + " processors allowed";
    text += ", " + std::to_string(layout.cores.size()) + " cores, " + std::to_string(layout.fastCores) + " fast under " + std::to_string(layout.fastCaches) + " caches";
    text += ", " + std::to_string(GetWorkerCount()) + " workers";

    if (GetWorkerCount() != layout.workers) {
        text += " (" + std::to_string(layout.workers) + " by the layout)";
    }

    return text;
}
