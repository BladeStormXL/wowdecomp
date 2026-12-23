#ifndef ENGINE_SOURCE_BASE_PROCESSOR_H
#define ENGINE_SOURCE_BASE_PROCESSOR_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/**
 * What the client knows of the processors it runs on, read once and asked for from everywhere: which instructions a loop
 * may use, which processors the system lets this process use, and how their cores are laid out.
 *
 * Nothing here is tuned to one computer. The functions that work the answers out take what the system reports as plain
 * values, so the reports of other computers can be checked on any one (tools/hardware-test).
 */
namespace Processor {
    /**
     * The instruction sets a loop may be written for. Each level includes the ones before it, and the client is built
     * for the first: a loop that has a faster version chooses it from the level when it starts.
     */
    enum class Level : uint8_t {
        Sse2,
        Avx2,
        Avx512,
    };

    struct Features {
        Level level = Level::Sse2;
        bool ssse3 = false;
        bool sse41 = false;
        bool sse42 = false;
        bool pclmul = false;
        bool aes = false;
        bool sha = false;
        bool bmi2 = false;
        bool f16c = false;
    };

    /** The words of CPUID and of the system the features are worked out from. */
    struct FeatureWords {
        /// CPUID leaf 1, ECX.
        uint32_t leaf1Ecx = 0;
        /// CPUID leaf 7, sub-leaf 0, EBX.
        uint32_t leaf7Ebx = 0;
        /// XCR0, the registers the system saves when it changes thread; 0 when the processor cannot tell.
        uint64_t savedState = 0;
    };

    /**
     * A wide instruction set counts only when the system saves its registers: a virtual machine or a boot option can
     * leave the processor's own bits set and still lose them at each change of thread.
     *
     * @param limit the highest level allowed. Sse2 also takes every single feature away, to run what the client is
     *              built for and nothing more.
     */
    Features ReadFeatures(const FeatureWords& words, Level limit = Level::Avx512);

    /** @return whether `name` is a level ("sse2", "avx2", "avx512"), written to `level` */
    bool ParseLevel(const std::string& name, Level& level);
    const char* GetLevelName(Level level);

    /** Logical processors of one processor group. */
    struct ProcessorSet {
        uint16_t group = 0;
        uint64_t mask = 0;
    };

    struct Core {
        /// The processors of the core this process may use.
        ProcessorSet processors;
        /// The cores of the highest class are the fast ones; all the same on most computers.
        uint8_t efficiencyClass = 0;
        /// Cores with the same number share their last level cache.
        uint32_t cache = 0;
    };

    struct Layout {
        /// The cores this process may use at least one processor of.
        std::vector<Core> cores;
        /// Logical processors this process may use.
        uint32_t processors = 1;
        uint32_t fastCores = 1;
        /// Groups of fast cores that share a last level cache.
        uint32_t fastCaches = 1;
        /// Threads worth having beside the one that asks for work, see ReadLayout.
        uint32_t workers = 0;
    };

    /**
     * Works the layout out from what the system reports.
     *
     * The workers: the fast cores are taken by whole groups that share a last level cache, the largest group first,
     * until there are eight cores or no group is left; one of these cores is the caller's. Threads on the slow cores, or
     * across more caches than needed, hold their caller back more than they help. With fewer than four fast cores the
     * slow ones are needed all the same: two join for each fast core missing, a slow core doing about half the work of a
     * fast one. One core with two processors is still worth a worker.
     *
     * @param systemInformation the buffer of GetLogicalProcessorInformationEx(RelationAll); empty when it cannot be
     *                          read, and each allowed processor then counts as a core
     * @param allowed           the processors this process may use
     * @param budget            the number of processors the process may keep busy at once, when a limit on its
     *                          processor time makes it lower than the number allowed
     */
    Layout ReadLayout(const std::vector<std::byte>& systemInformation, const std::vector<ProcessorSet>& allowed, uint32_t budget = UINT32_MAX);

    /** The features of this processor, no higher than the level the environment variable WOW_CPU_LEVEL gives. */
    const Features& GetFeatures();
    Level GetLevel();
    /** The level of the processor itself, whatever WOW_CPU_LEVEL says. */
    Level GetOwnLevel();

    /** The vendor as CPUID gives it, "GenuineIntel" or "AuthenticAMD" for instance. */
    const std::string& GetVendor();
    const std::string& GetBrand();

    /**
     * The layout of the processors this process may use: its affinity, the affinity and the processor time of a job it is
     * in, its CPU sets and the processor groups it spans all count. Read at the first question.
     */
    Layout GetLayout();
    /** Reads the layout again; for the process to call once it has changed its own affinity. */
    void RefreshLayout();
    /** Logical processors this process may use. */
    uint32_t GetProcessorCount();

    /**
     * The threads a pool starts beside the thread that gives it work: the workers of the layout, or the number the
     * environment variable WOW_JOB_WORKERS gives, and no more than the limit.
     */
    uint32_t GetWorkerCount();
    /** Caps GetWorkerCount for the pools started from now on; UINT32_MAX takes the cap away. */
    void SetWorkerLimit(uint32_t limit);
    /**
     * The threads, the caller included, for work that goes on beside the frame, such as unpacking a file: half of what
     * the frame gets, so that both can run at once.
     */
    uint32_t GetBackgroundThreadCount();
    /** Logical processors of the computer, in every processor group. */
    uint32_t GetSystemProcessorCount();

    /** Logical processors of the processor group this process runs in: those an affinity mask can name. */
    uint32_t GetGroupProcessorCount();
    /** The affinity mask with every processor of a group of that many; a group never has more than 64. */
    uint64_t GetAffinityMaskLimit(uint32_t processors);

    /** One line for the logs: level, processors allowed, cores and workers. */
    std::string Describe();
}

#endif
