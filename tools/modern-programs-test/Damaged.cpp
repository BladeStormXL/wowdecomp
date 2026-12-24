// Damaged containers and programs: cut, bits turned, sizes changed. Whatever the bytes, the library must come back
// with a translation or a reason. The cases run in other programs started from this one, so that a case that ends
// its program is counted, and so that a case that never ends is stopped.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>
#include <windows.h>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

/// What is done to the bytes of a case.
enum Damage : uint32_t {
    CONTAINER_CUT,
    CONTAINER_BITS,
    CONTAINER_TABLES,
    /// Bits turned in a program, which its digest then gives away.
    PROGRAM_BITS,
    /// The same with the digest written again, so that the translator gets the damaged code.
    SIGNED_PROGRAM_BITS,
    /// Sizes and offsets of the program changed or its code cut, with the digest written again.
    SIGNED_PROGRAM_SIZES,
    DAMAGES,
};

const char* const DAMAGE_NAMES[DAMAGES] = {
    "container cut short", "container, bits turned", "container, tables changed", "program, bits turned",
    "program, bits turned, digest made right", "program, sizes changed or code cut, digest made right",
};

uint32_t WordAt(const Bytes& bytes, size_t at) {
    uint32_t word = 0;

    if (at + 4 <= bytes.size()) {
        std::memcpy(&word, bytes.data() + at, sizeof(word));
    }

    return word;
}

void PutWord(Bytes& bytes, size_t at, uint32_t word) {
    if (at + 4 <= bytes.size()) {
        std::memcpy(bytes.data() + at, &word, sizeof(word));
    }
}

void TurnBits(Bytes& bytes, size_t from, size_t to, Random& random) {
    if (from >= to) {
        return;
    }

    for (uint64_t bit = 0, bits = 1 + random.Under(8); bit < bits; bit++) {
        bytes[from + random.Under(to - from)] ^= static_cast<std::byte>(1u << random.Under(8));
    }
}

uint32_t WrongValue(uint32_t was, Random& random) {
    switch (random.Under(8)) {
        case 0:
            return 0;
        case 1:
            return 0xFFFFFFFF;
        case 2:
            return 0x7FFFFFFF;
        case 3:
            return was + 1 + static_cast<uint32_t>(random.Under(64));
        case 4:
            return was - 1 - static_cast<uint32_t>(random.Under(64));
        case 5:
            return was * 2;
        case 6:
            return was / 2;
        default:
            return static_cast<uint32_t>(random.Next());
    }
}

/// True when a translation came of the program; false when it was refused with a reason.
bool TranslateAny(std::span<const std::byte> program) {
    Translation translation;
    std::string reason;
    TranslationKey key;
    KeyOf(program, {}, key);
    const bool translated = Translate(program, { RecordForm::Numbered }, translation, &reason);

    if (!translated && reason.empty()) {
        printf("!no reason\n");
    }

    return translated;
}

/// One case: 'a' when a translation came of the damaged bytes, 'r' when they were refused.
char RunCase(const DamagedOptions& options, uint32_t number) {
    Random random{ options.seed * 0x100000001B3ull + number };
    const Damage damage = static_cast<Damage>(number % DAMAGES);
    Bytes file = ReadFile(options.files[random.Under(options.files.size())]);
    Container container;
    std::string reason;
    Bytes program;

    if (!container.Open(file, &reason)) {
        return 'r';
    }

    std::vector<uint32_t> present;

    for (uint32_t entry = 0; entry < container.EntryCount(); entry++) {
        if (container.Present(entry)) {
            present.push_back(entry);
        }
    }

    if (present.empty()) {
        return 'r';
    }

    const uint32_t entry = present[random.Under(present.size())];

    if (damage == CONTAINER_CUT || damage == CONTAINER_BITS || damage == CONTAINER_TABLES) {
        const uint32_t tablesEnd = WordAt(file, 28);

        if (damage == CONTAINER_CUT) {
            file.resize(random.Under(2) ? random.Under(file.size()) : file.size() - 1 - random.Under(std::min<size_t>(file.size() - 1, 4096)));
        } else if (damage == CONTAINER_BITS) {
            // Half of the cases in the tables, where a turned bit is an offset or a size.
            TurnBits(file, 0, random.Under(2) ? std::min<size_t>(tablesEnd, file.size()) : file.size(), random);
        } else {
            for (uint64_t word = 0, words = 1 + random.Under(3); word < words; word++) {
                const size_t at = random.Under(4) == 0 ? 12 + 4 * random.Under(7) : 40 + 4 * random.Under((std::max<uint32_t>(tablesEnd, 44) - 40) / 4);
                PutWord(file, at, WrongValue(WordAt(file, at), random));
            }
        }

        bool translated = false;

        if (container.Open(file, &reason)) {
            for (const uint32_t asked : { entry, static_cast<uint32_t>(random.Under(container.EntryCount() + 1)), container.EntryCount() - 1 }) {
                if (container.Program(asked, program, &reason)) {
                    translated |= TranslateAny(program);
                }
            }
        }

        return translated ? 'a' : 'r';
    }

    if (!container.Program(entry, program, &reason)) {
        return 'r';
    }

    ProgramParts parts;

    if (!ReadProgram(program, parts, &reason)) {
        return 'r';
    }

    const size_t codeStart = static_cast<size_t>(parts.bitcode.data() - program.data());
    const size_t codeEnd = codeStart + parts.bitcode.size();

    if (damage == PROGRAM_BITS) {
        TurnBits(program, 20, program.size(), random);
    } else if (damage == SIGNED_PROGRAM_BITS) {
        // In the code, and half of the time in its first bytes, where its tables are.
        TurnBits(program, codeStart, random.Under(2) ? codeEnd : std::min(codeEnd, codeStart + 512), random);
        SignProgram(program);
    } else {
        // The code part's header is the 24 bytes before the code; the words before it are the table of parts.
        const uint64_t what = random.Under(3);

        if (what == 0) {
            PutWord(program, codeStart - 4, static_cast<uint32_t>(random.Under(parts.bitcode.size())));
        } else if (what == 1) {
            const size_t at = codeStart - 24 + 4 * random.Under(6);
            PutWord(program, at, WrongValue(WordAt(program, at), random));
        } else {
            const size_t at = 24 + 4 * random.Under((codeStart - 24) / 4);
            PutWord(program, at, WrongValue(WordAt(program, at), random));
        }

        SignProgram(program);
    }

    return TranslateAny(program) ? 'a' : 'r';
}

} // namespace

int RunDamagedCases(const DamagedOptions& options, uint32_t first) {
    // Damaged code can ask for any amount of memory: this program gets a limit of its own, and an allocation past it fails.
    if (const HANDLE job = CreateJobObjectW(nullptr, nullptr)) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        limits.ProcessMemoryLimit = static_cast<SIZE_T>(options.memoryLimit);
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        AssignProcessToJobObject(job, GetCurrentProcess());
    }

    std::atomic<int64_t> caseStarted{ 0 };
    const auto now = [] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); };

    std::thread([&] {
        for (;;) {
            Sleep(100);
            const int64_t started = caseStarted.load();

            if (started != 0 && now() - started > int64_t(options.secondsForACase) * 1000) {
                printf("!hang\n");
                fflush(stdout);
                TerminateProcess(GetCurrentProcess(), 3);
            }
        }
    }).detach();

    for (uint32_t number = first; number < options.cases; number++) {
        printf("@%u\n", number);
        fflush(stdout);
        caseStarted = now();
        const char outcome = RunCase(options, number);
        caseStarted = 0;
        printf("=%u %c\n", number, outcome);
    }

    fflush(stdout);
    return 0;
}

uint32_t RunDamaged(const std::string& self, const DamagedOptions& options) {
    struct Counts {
        uint32_t cases = 0;
        uint32_t refused = 0;
        uint32_t translated = 0;
        uint32_t died = 0;
        uint32_t hung = 0;
    };

    Counts counts[DAMAGES];
    uint32_t next = options.first;
    uint32_t withoutReason = 0;
    uint32_t starts = 0;
    const std::string folder = options.files.empty() ? "" : options.files.front().string();

    while (next < options.cases) {
        // The child's standard error is its own: an analyzer built into it writes there.
        const std::string command = "\"\"" + self + "\" --damaged " + std::to_string(options.cases) + " --seed " + std::to_string(options.seed) + " --damaged-from " + std::to_string(next)
            + " --damaged-list \"" + folder + "\"\"";
        FILE* child = _popen(command.c_str(), "r");

        if (!child) {
            printf("the cases cannot be started\n");
            return UINT32_MAX;
        }

        starts++;
        char line[128];
        uint32_t running = UINT32_MAX;
        bool hung = false;

        while (fgets(line, sizeof(line), child)) {
            if (line[0] == '@') {
                running = static_cast<uint32_t>(strtoul(line + 1, nullptr, 10));
            } else if (line[0] == '=') {
                char outcome = 'r';
                uint32_t number = 0;
                sscanf(line, "=%u %c", &number, &outcome);
                Counts& count = counts[number % DAMAGES];
                count.cases++;
                count.refused += outcome == 'r';
                count.translated += outcome == 'a';
                next = number + 1;
                running = UINT32_MAX;
            } else if (!strncmp(line, "!hang", 5)) {
                hung = true;
            } else if (!strncmp(line, "!no reason", 10)) {
                withoutReason++;
            }
        }

        _pclose(child);

        if (running != UINT32_MAX) {
            Counts& count = counts[running % DAMAGES];
            count.cases++;
            count.hung += hung;
            count.died += !hung;
            printf("case %u (%s) %s\n", running, DAMAGE_NAMES[running % DAMAGES], hung ? "did not end" : "ended its program");
            next = running + 1;
        } else if (next < options.cases && starts > options.cases - options.first + 1) {
            printf("the cases do not run\n");
            return UINT32_MAX;
        }
    }

    uint32_t ended = 0;
    printf("%-58s %7s %8s %11s %6s %12s\n", "damaged", "cases", "refused", "translated", "died", "did not end");

    for (uint32_t damage = 0; damage < DAMAGES; damage++) {
        const Counts& count = counts[damage];
        printf("%-58s %7u %8u %11u %6u %12u\n", DAMAGE_NAMES[damage], count.cases, count.refused, count.translated, count.died, count.hung);
        ended += count.died + count.hung;
    }

    printf("%u refused without a reason; the cases ran in %u programs\n", withoutReason, starts);
    return ended + withoutReason;
}

} // namespace ModernProgramsTest
