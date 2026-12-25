// The translation on many threads: the time of the translation alone, with a mark of everything it gave, and the checks on
// what a thread keeps between two programs.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <new>
#include <set>
#include <thread>
#include <windows.h>
#include <psapi.h>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/ProgramList.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

namespace fs = std::filesystem;

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: %s\n", what);
    }
}

double Milliseconds(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

class Mark {
    public:
    void Add(uint64_t value) { this->m_mark = (this->m_mark ^ value) * 0x100000001b3ull; }

    void Add(std::string_view text) {
        for (const char letter : text) {
            this->Add(static_cast<uint8_t>(letter));
        }
    }

    uint64_t Value() const { return this->m_mark; }

    private:
    uint64_t m_mark = 0xcbf29ce484222325ull;
};

/// Everything a call of Translate gave, in one number.
uint64_t MarkOf(bool translated, const Translation& translation, const std::string& reason) {
    Mark mark;
    mark.Add(translated);
    mark.Add(static_cast<uint64_t>(translation.stage));
    mark.Add(translation.readsRecords);
    mark.Add(translation.readsBonesApart);
    mark.Add(translation.readsPreviousBonesApart);
    mark.Add(translation.spirv.size());

    for (const uint32_t word : translation.spirv) {
        mark.Add(word);
    }

    mark.Add(reason);
    return mark.Value();
}

struct TimedJob {
    Bytes program;
    TranslateOptions options;
};

struct TimedDone {
    uint64_t mark = 0;
    uint64_t bytes = 0;
    double ms = 0.0;
    bool translated = false;
    std::string reason;
};

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return text;
}

/// One call of Translate, as the checks compare it.
struct Result {
    uint64_t mark = 0;
    bool translated = false;
    std::string reason;

    bool operator==(const Result&) const = default;
};

Result ResultOf(const Bytes& program, RecordForm form) {
    Translation translation;
    Result result;
    result.translated = Translate(program, { form }, translation, &result.reason);
    result.mark = MarkOf(result.translated, translation, result.reason);
    return result;
}

/// The memory the process has for itself alone, in bytes; 0 when the system does not say.
size_t ProcessMemory() {
    PROCESS_MEMORY_COUNTERS counters = {};
    counters.cb = sizeof(counters);
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) ? counters.PagefileUsage : 0;
}

template <typename Work>
void OnItsOwnThread(Work&& work) {
    std::thread(std::forward<Work>(work)).join();
}

const char* const SMALL_PIXEL = R"(
Texture2D image : register(t5);
SamplerState how : register(s3);
cbuffer Constants : register(b2) { float4 tint; };
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD1) : SV_Target { return image.Sample(how, uv) * tint; }
)";

const char* const SMALL_VERTEX = R"(
cbuffer Constants : register(b1) { float4 scale; };
float4 main(float4 position : POSITION) : SV_Position { return position * scale; }
)";

// Refused by the layout, once the translator has started on it.
const char* const OUTSIDE = "Texture2D image : register(t64); float4 main() : SV_Target { return image.Load(int3(0, 0, 0)); }";

// Translated, then refused by a step that follows the translator.
const char* const AT_VERTICES = "float4 main(nointerpolation float4 colour : COLOR0) : SV_Target { return GetAttributeAtVertex(colour, 0) + GetAttributeAtVertex(colour, 1); }";

// Refused by the translator itself, in its own words. It is the one such program these checks have: after the program outside the
// layout, at which the translator says other words, it shows a reason that would stay from one program to the next.
const char* const BLOCKS_IN_AN_ARRAY = "struct Block { float4 tint; }; ConstantBuffer<Block> blocks[2] : register(b0); float4 main(nointerpolation uint which : WHICH) : SV_Target { return blocks[which].tint; }";

/// A pixel program long enough for the translator to ask for many pieces, and for large ones.
std::string LongPixel() {
    std::string source = "Texture2D image : register(t0);\nSamplerState how : register(s0);\nfloat4 main(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n    float4 colour = 0;\n";

    for (uint32_t i = 1; i <= 300; i++) {
        source += "    colour += image.Sample(how, uv * " + std::to_string(i) + " + colour.xy) * sin(colour.zwxy + " + std::to_string(i) + ");\n";
    }

    return source + "    return colour;\n}\n";
}

} // namespace

/// What a translation with an allocation that fails came to.
struct Lacking {
    bool failed = false;
    bool thrown = false;
    bool empty = false;
};

Lacking TranslateLacking(const Bytes& program, RecordForm form, uint64_t after, bool andAllTheNext) {
    Lacking lacking;
    Translation translation;
    std::string reason;

    FailAllocation(after, andAllTheNext);

    try {
        Translate(program, { form }, translation, &reason);
    } catch (const std::bad_alloc&) {
        lacking.thrown = true;
    }

    lacking.failed = StopFailingAllocations();
    lacking.empty = translation.spirv.empty() && translation.stage == Stage::Unknown && reason.empty();
    return lacking;
}

/**
 * Memory that lacks, on the calling thread: every allocation of a translation fails in turn, the translator's pieces and
 * the vectors of the library alike, once alone and once with every one after it.
 */
void CheckLackOfMemory(const char* name, const Bytes& program, RecordForm form, const Result& alone) {
    // What the thread allocates once for good is there before anything is counted.
    Expect(ResultOf(program, form) == alone, "a program gives the same before memory lacks");
    ReleaseTranslatorMemory();

    const int64_t held = HeldAllocations();
    const uint64_t before = AllocationsAsked();
    Expect(ResultOf(program, form) == alone, "a program gives the same from a thread that keeps nothing");
    const uint64_t allocations = AllocationsAsked() - before;
    ReleaseTranslatorMemory();
    Expect(HeldAllocations() == held, "a translation leaves nothing in the heap once the thread released");

    uint32_t wrong = 0;
    uint64_t failed = 0;

    for (const bool andAllTheNext : { false, true }) {
        for (uint64_t after = 0; after < allocations + 8; after++) {
            const Lacking lacking = TranslateLacking(program, form, after, andAllTheNext);
            const size_t kept = KeptTranslatorMemory();
            ReleaseTranslatorMemory();
            const bool lost = HeldAllocations() != held;
            const bool same = ResultOf(program, form) == alone;
            ReleaseTranslatorMemory();
            failed += lacking.failed;

            // An allocation that failed must come out as std::bad_alloc, and nothing else may.
            if (lacking.failed != lacking.thrown || (lacking.thrown && !lacking.empty) || kept > MAX_KEPT_TRANSLATOR_MEMORY || lost || !same) {
                g_failures++;

                // The first ones say enough.
                if (++wrong > 4) {
                    continue;
                }

                printf("wrong: %s, allocation %llu%s: %s%s%s%s%s\n", name, static_cast<unsigned long long>(after), andAllTheNext ? " and all the next" : "",
                       lacking.failed && !lacking.thrown ? "no std::bad_alloc came out; " : "", !lacking.failed && lacking.thrown ? "std::bad_alloc without a failed allocation; " : "",
                       lacking.thrown && !lacking.empty ? "something was left to read; " : "", lost ? "the heap holds something more; " : "", same ? "" : "the program no longer gives the same; ");
            }
        }
    }

    Expect(allocations != 0 && failed == 2 * allocations, "every allocation of a translation was made to fail, alone and with all the next");
    printf("memory: %s: %llu allocations, each failed alone and with all the next: %u wrong\n", name, static_cast<unsigned long long>(allocations), wrong);
}

/// The pieces, as the library takes them by itself, on a thread that keeps nothing and then on one that keeps them: operator new
/// is asked for the same both times, so not for the pieces.
void CheckPiecesApart(const Bytes& program, RecordForm form, const Result& alone) {
    // What the thread allocates once for good is there before anything is counted.
    Expect(ResultOf(program, form) == alone, "a program gives the same before the allocations are counted");
    ReleaseTranslatorMemory();

    const int64_t held = HeldAllocations();
    const uint64_t start = AllocationsAsked();
    Expect(ResultOf(program, form) == alone, "a program gives the same with new pieces");
    const uint64_t withNewPieces = AllocationsAsked() - start;
    const bool kept = KeptTranslatorMemory() != 0;
    const bool heldBesides = HeldAllocations() != held;
    Expect(ResultOf(program, form) == alone, "a program gives the same with kept pieces");
    const uint64_t withKeptPieces = AllocationsAsked() - start - withNewPieces;
    ReleaseTranslatorMemory();

    Expect(kept, "a thread that kept nothing took pieces for a program");
    Expect(withNewPieces == withKeptPieces && !heldBesides, "the translator's pieces do not come from operator new");
    Expect(HeldAllocations() == held, "the translator's pieces do not go back through operator delete");
}

/// A std::length_error at each piece in turn, as the translator's containers throw one for a count no memory can hold: a refusal
/// with a reason, and nothing lost.
void CheckTooLong(const Bytes& program, RecordForm form, const Result& alone) {
    ReleaseTranslatorMemory();
    const int64_t held = HeldAllocations();
    const uint64_t start = PiecesTaken();
    Expect(ResultOf(program, form) == alone, "a program gives the same before a piece is too long");
    const uint64_t pieces = PiecesTaken() - start;
    ReleaseTranslatorMemory();
    Expect(pieces != 0, "a program takes pieces");

    for (uint64_t after = 0; after < pieces; after++) {
        Translation translation;
        std::string reason;
        bool refused = false;

        LengthenPiece(after);

        try {
            refused = !Translate(program, { form }, translation, &reason);
        } catch (const std::exception&) {
        }

        LengthenPiece(UINT64_MAX);
        Expect(refused && translation.spirv.empty() && translation.stage == Stage::Unknown && reason.find("counts more") != std::string::npos, "a count no memory can hold is a refusal with its reason");
        reason = std::string();
        ReleaseTranslatorMemory();
        Expect(HeldAllocations() == held, "a count no memory can hold leaves nothing in the heap");
        Expect(ResultOf(program, form) == alone, "a program gives the same after a piece was too long");
        ReleaseTranslatorMemory();
    }
}

uint32_t RunMemoryChecks(const Compiler& compiler) {
    g_failures = 0;

    struct Source {
        const char* name;
        const char* profile;
        std::string source;
        bool translates;
    };

    const Source sources[] = {
        { "a pixel program", "ps_6_0", SMALL_PIXEL, true },
        { "a vertex program", "vs_6_0", SMALL_VERTEX, true },
        { "a long pixel program", "ps_6_0", LongPixel(), true },
        { "a program outside the layout", "ps_6_0", OUTSIDE, false },
        { "a program refused after the translator", "ps_6_1", AT_VERTICES, false },
        { "blocks in an array", "ps_6_0", BLOCKS_IN_AN_ARRAY, false },
    };

    std::vector<Bytes> programs;

    for (const Source& source : sources) {
        Bytes program;
        std::string message;

        if (!compiler.Compile(source.source.c_str(), source.profile, program, message)) {
            g_failures++;
            printf("wrong: %s: not compiled: %s\n", source.name, message.c_str());
            return g_failures;
        }

        programs.push_back(std::move(program));
    }

    // A byte changed by accident: refused for its digest, before the translator starts.
    programs.push_back(programs[0]);
    programs.back().back() ^= std::byte{ 1 };
    const size_t count = programs.size();
    constexpr RecordForm FORM = RecordForm::Numbered;

    // What each program gives on a thread that never translated anything.
    std::vector<Result> alone(count);

    for (size_t i = 0; i < count; i++) {
        OnItsOwnThread([&, i] { alone[i] = ResultOf(programs[i], FORM); });
        Expect(alone[i].translated == (i < std::size(sources) && sources[i].translates), "a program of the checks translates, or is refused, as it was written to");
    }

    Expect(std::set<std::string>{ alone[3].reason, alone[4].reason, alone[5].reason, alone[6].reason }.size() == 4, "the refused programs have each their reason");
    Expect(alone[5].reason.find("descriptor array") != std::string::npos, "a program the translator refuses has the translator's words in its reason");

    // The calling thread may have translated before: it starts with nothing.
    ReleaseTranslatorMemory();
    Expect(KeptTranslatorMemory() == 0, "nothing is kept once every thread ended and this one released");

    // Each program after each other one, on one thread: the same as alone, a refused one before or not.
    OnItsOwnThread([&] {
        size_t keptAtMost = 0;
        bool keptAfterEach = true;

        for (size_t before = 0; before < count; before++) {
            for (size_t after = 0; after < count; after++) {
                const Result first = ResultOf(programs[before], FORM);
                keptAfterEach = keptAfterEach && (!first.translated || KeptTranslatorMemory() != 0);
                keptAtMost = std::max(keptAtMost, KeptTranslatorMemory());
                const Result second = ResultOf(programs[after], FORM);
                keptAtMost = std::max(keptAtMost, KeptTranslatorMemory());
                Expect(first == alone[before] && second == alone[after], "a program gives the same after any other program as on a new thread");
            }
        }

        Expect(keptAfterEach, "a thread keeps memory after a program, for the next");
        Expect(keptAtMost <= MAX_KEPT_TRANSLATOR_MEMORY, "a thread keeps no more than its bound, after a long program too");
        printf("memory: one thread kept %.2f MiB at most\n", static_cast<double>(keptAtMost) / 1048576.0);

        ReleaseTranslatorMemory();
        Expect(KeptTranslatorMemory() == 0, "a thread that releases keeps nothing");
        Expect(ResultOf(programs[2], FORM) == alone[2] && ResultOf(programs[0], FORM) == alone[0], "a thread translates the same after it released");
        Expect(KeptTranslatorMemory() != 0, "a thread keeps memory again after it released");
    });

    Expect(KeptTranslatorMemory() == 0, "a thread that ends gives back what it kept");

    // The count of what is kept says nothing of a piece that is lost: the memory of the process is read around many threads
    // that each translate a few programs and end. A thread can lose no more than its bound, so many of them are needed.
    {
        constexpr size_t THREADS_BEFORE = 20;
        constexpr size_t THREADS_COUNTED = 100;
        bool same = true;
        const auto thread = [&] { same = ResultOf(programs[2], FORM) == alone[2] && ResultOf(programs[0], FORM) == alone[0] && ResultOf(programs[2], FORM) == alone[2] && same; };

        for (size_t i = 0; i < THREADS_BEFORE; i++) {
            OnItsOwnThread(thread);
        }

        const size_t before = ProcessMemory();

        for (size_t i = 0; i < THREADS_COUNTED; i++) {
            OnItsOwnThread(thread);
        }

        const size_t after = ProcessMemory();
        Expect(same, "a program gives the same however many threads came before");
        Expect(before != 0 && after < before + 4 * MAX_KEPT_TRANSLATOR_MEMORY, "the memory of the process does not grow with the number of threads and programs");
        printf("memory: the process went from %.1f to %.1f MiB over %zu threads of 3 programs\n", static_cast<double>(before) / 1048576.0, static_cast<double>(after) / 1048576.0, THREADS_COUNTED);
    }

    // Threads that come and go while others translate, each in its own order.
    constexpr size_t THREADS = 8;
    constexpr size_t ROUNDS = 12;
    std::atomic<uint32_t> different = 0;
    std::atomic<size_t> keptAtMost = 0;
    std::vector<std::thread> threads;

    for (size_t t = 0; t < THREADS; t++) {
        threads.emplace_back([&, t] {
            for (size_t round = 0; round < ROUNDS; round++) {
                OnItsOwnThread([&, t, round] {
                    for (size_t i = 0; i < count; i++) {
                        const size_t which = (i * (t % 2 == 0 ? 1 : count - 1) + t + round) % count;
                        different += !(ResultOf(programs[which], FORM) == alone[which]);
                        size_t most = keptAtMost.load();
                        const size_t kept = KeptTranslatorMemory();

                        while (most < kept && !keptAtMost.compare_exchange_weak(most, kept)) {
                        }
                    }
                });
            }
        });
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    Expect(different == 0, "threads that come and go give the same as a thread alone");
    Expect(keptAtMost <= THREADS * MAX_KEPT_TRANSLATOR_MEMORY, "many threads keep no more than their bounds together");
    Expect(KeptTranslatorMemory() == 0, "nothing is kept once every thread ended");

    OnItsOwnThread([&] {
        for (size_t i = 0; i < std::size(sources); i++) {
            CheckPiecesApart(programs[i], FORM, alone[i]);
        }
    });

    // Memory that lacks, in the translator and in what follows it, for programs that translate and for refused ones.
    TakePiecesHere(true);

    OnItsOwnThread([&] {
        for (size_t i = 0; i < std::size(sources); i++) {
            CheckLackOfMemory(sources[i].name, programs[i], FORM, alone[i]);
            CheckTooLong(programs[i], FORM, alone[i]);
        }
    });

    TakePiecesHere(false);
    Expect(KeptTranslatorMemory() == 0, "nothing is kept after memory lacked");
    return g_failures;
}

uint32_t RunTranslateOnly(const TimedOptions& options) {
    std::vector<fs::path> paths;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(options.folder, error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".bls") {
            paths.push_back(entry.path());
        }
    }

    std::sort(paths.begin(), paths.end());

    // Every program is read and inflated before the clock starts.
    std::vector<TimedJob> jobs;
    const ListChoices choices = { options.form, true };
    uint64_t programBytes = 0;

    for (const fs::path& path : paths) {
        const Bytes bytes = ReadFile(path);
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> sets;
        const uint32_t count = ListOptions(choices, Lower(path.stem().string()), container.ProgramStage(), sets);
        std::set<std::array<std::byte, 16>> seen;

        for (uint32_t entry = 0; entry < container.EntryCount(); entry++) {
            Bytes program;

            if (!container.Present(entry) || !seen.insert(container.Identity(entry)).second || !container.Program(entry, program, nullptr)) {
                continue;
            }

            for (uint32_t i = 0; i < count; i++) {
                programBytes += program.size();
                jobs.push_back({ program, sets[i] });
            }
        }
    }

    std::vector<TimedDone> done(jobs.size());
    std::atomic<size_t> next = 0;

    const auto work = [&] {
        Translation translation;

        for (size_t taken = next++; taken < jobs.size(); taken = next++) {
            const size_t i = options.backwards ? jobs.size() - 1 - taken : taken;
            TimedDone& one = done[i];
            const auto from = std::chrono::steady_clock::now();
            one.translated = Translate(jobs[i].program, jobs[i].options, translation, &one.reason);
            one.ms = Milliseconds(from);
            one.bytes = translation.spirv.size() * sizeof(uint32_t);
            one.mark = MarkOf(one.translated, translation, one.reason);
        }
    };

    const auto start = std::chrono::steady_clock::now();
    std::vector<std::thread> pool;

    for (unsigned i = 0; i < options.threads; i++) {
        pool.emplace_back(work);
    }

    for (std::thread& thread : pool) {
        thread.join();
    }

    const double wallMs = Milliseconds(start);
    Mark all;
    Mark reasons;
    uint64_t bytes = 0;
    double ms = 0.0;
    size_t refused = 0;

    for (const TimedDone& one : done) {
        all.Add(one.mark);
        bytes += one.bytes;
        ms += one.ms;

        if (!one.translated) {
            refused++;
            reasons.Add(one.reason);
            reasons.Add(0);
        }
    }

    printf("translation alone: %zu translations of %zu files, %.1f MiB of programs, %zu refused, %.1f MiB of SPIR-V\n", jobs.size(), paths.size(), static_cast<double>(programBytes) / 1048576.0, refused,
        static_cast<double>(bytes) / 1048576.0);
    printf("translation alone: mark of every module and reason %016llx, of the reasons %016llx\n", static_cast<unsigned long long>(all.Value()), static_cast<unsigned long long>(reasons.Value()));
    printf("translation alone: %.0f ms on %u threads%s; %.2f ms a translation on its thread, %.0f ms summed\n", wallMs, options.threads, options.backwards ? ", last program first" : "",
        ms / static_cast<double>(std::max<size_t>(jobs.size(), 1)), ms);
    return jobs.empty() ? 1 : 0;
}

} // namespace ModernProgramsTest
