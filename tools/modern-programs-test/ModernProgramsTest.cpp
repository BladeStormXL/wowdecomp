// Checks the reader of program containers and the translation to SPIR-V.
//
//   ModernProgramsTest [options] [<folder of containers> [<folder of expected modules>]]
//
// Without a folder: the checks on containers, programs and modules made by the test itself, right and wrong ones, and
// on small programs it compiles.
// With a folder: the programs chosen for the ground, the buildings and the models must be in it, and every program of its containers
// is also translated, on several threads, and each module validated for Vulkan 1.3. With a second folder, each module is
// compared, byte for byte, with <stage>/<file>.<entry>.spv there.
//
//   --form natural|single|numbered  how a program finds its record: by draw for vertex and pixel programs and numbered
//                                   for the others (the default), or one form for all
//   --bones                         the vertex programs of the models read their bones apart (TranslateOptions::bonesApart)
//   --threads <n>                   threads that translate; default: those of the processor
//   --one-thread-too                translates everything again on one thread and compares the modules
//   --dump <folder>                 writes each module as <stage>/<file>.<entry>.spv
//   --damaged <n>                   does not translate the folder: damages its containers and programs, cases 0 to
//                                   n - 1 (Damaged.cpp)
//   --damaged-first <n>             starts at this case, so that several runs can share the cases
//   --memory                        only the checks of the memory a thread keeps between two programs
//   --translate-only                only translates the folder, each program with the options of its file in the list, and prints
//                                   the time and a mark of all the modules and reasons; nothing is checked or validated
//   --backwards                     with --translate-only: the last program first
//   --list                          only the checks of the list of programs, with the folder if one is given
//   --seed <n>                      the damages are the same for the same seed
//   --spirv-tools <dll>             the validator; default: the one of the SDK the test was built with
//   --dxc <exe>                     the HLSL compiler; default: the one the test was built with
//
// Returns 0 when every check passed, no module is invalid, none differs and no damaged case ended its program. A
// validator or a compiler that cannot be started is a failed check: nothing is passed over.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace {

namespace fs = std::filesystem;
using namespace ModernPrograms;
using namespace ModernProgramsTest;

struct Arguments {
    std::string validatorDll = SPIRV_TOOLS_DLL;
    std::string compiler = DXC_EXECUTABLE;
    std::string form = "natural";
    fs::path folder;
    fs::path expected;
    fs::path dump;
    unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    bool oneThreadToo = false;
    bool listOnly = false;
    bool translateOnly = false;
    bool backwards = false;
    bool memoryOnly = false;
    bool bonesApart = false;
    uint32_t damaged = 0;
    uint32_t damagedFirst = 0;
    uint32_t damagedFrom = UINT32_MAX;
    uint64_t seed = 1;
};

/// One program of a file: the first entry that names it.
struct Job {
    uint32_t file;
    uint32_t entry;
};

struct Outcome {
    enum Kind : uint8_t { Valid, Invalid, Refused };

    Kind kind = Refused;
    Stage stage = Stage::Unknown;
    uint64_t hash = 0;
    uint32_t words = 0;
    double translateMs = 0.0;
    double inflateMs = 0.0;
    /// 's' same as the expected module, 'd' different, 'n' none expected.
    char compared = 'n';
    bool bonesApart = false;
    bool previousBonesApart = false;
    std::string reason;
};

struct OpenFile {
    fs::path path;
    Bytes bytes;
    Container container;
};

uint64_t HashWords(const std::vector<uint32_t>& words) {
    uint64_t hash = 0xcbf29ce484222325ull;

    for (const uint32_t word : words) {
        hash = (hash ^ word) * 0x100000001b3ull;
    }

    return hash;
}

std::string LowerStem(const fs::path& path) {
    std::string stem = path.stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return stem;
}

std::vector<fs::path> ContainersOf(const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".bls") {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

RecordForm FormFor(const std::string& form, Stage stage) {
    if (form == "single") {
        return RecordForm::Single;
    }

    if (form == "numbered") {
        return RecordForm::Numbered;
    }

    return stage == Stage::Vertex || stage == Stage::Pixel ? RecordForm::NumberedByDraw : RecordForm::Numbered;
}

double Milliseconds(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

/// Translates every job on some threads; the outcomes are in the order of the jobs. Without @p validate, every module
/// counts as valid.
std::vector<Outcome> TranslateAll(const Arguments& arguments, const std::vector<OpenFile>& files, const std::vector<Job>& jobs, unsigned threads, bool validate, double& wallMs) {
    std::vector<Outcome> outcomes(jobs.size());
    std::atomic<size_t> next{ 0 };
    std::mutex dumpLock;

    const auto work = [&] {
        const Validator validator(arguments.validatorDll);
        Bytes program;
        Translation translation;

        for (size_t i; (i = next++) < jobs.size();) {
            const OpenFile& file = files[jobs[i].file];
            Outcome& outcome = outcomes[i];
            ProgramParts parts;

            auto start = std::chrono::steady_clock::now();
            const bool read = file.container.Program(jobs[i].entry, program, &outcome.reason);
            outcome.inflateMs = Milliseconds(start);

            if (!read) {
                continue;
            }

            if (ReadProgram(program, parts, nullptr)) {
                outcome.stage = parts.stage;
            }

            const TranslateOptions options = { FormFor(arguments.form, outcome.stage), arguments.bonesApart };
            start = std::chrono::steady_clock::now();
            const bool translated = Translate(program, options, translation, &outcome.reason);
            outcome.translateMs = Milliseconds(start);

            if (!translated) {
                continue;
            }

            outcome.hash = HashWords(translation.spirv);
            outcome.bonesApart = translation.readsBonesApart;
            outcome.previousBonesApart = translation.readsPreviousBonesApart;
            outcome.words = static_cast<uint32_t>(translation.spirv.size());
            if (!validate) {
                outcome.kind = Outcome::Valid;
            } else if (!validator.Available()) {
                outcome.kind = Outcome::Invalid;
                outcome.reason = "no validator";
            } else {
                outcome.kind = validator.Validate(translation.spirv, outcome.reason) ? Outcome::Valid : Outcome::Invalid;
            }

            const fs::path name = fs::path(StageName(outcome.stage)) / (LowerStem(file.path) + "." + std::to_string(jobs[i].entry) + ".spv");

            if (!arguments.expected.empty()) {
                const Bytes expected = ReadFile(arguments.expected / name);

                if (!expected.empty()) {
                    const bool same = expected.size() == translation.spirv.size() * 4 && std::memcmp(expected.data(), translation.spirv.data(), expected.size()) == 0;
                    outcome.compared = same ? 's' : 'd';
                }
            }

            if (!arguments.dump.empty()) {
                {
                    const std::lock_guard lock(dumpLock);
                    fs::create_directories((arguments.dump / name).parent_path());
                }

                std::ofstream out(arguments.dump / name, std::ios::binary);
                out.write(static_cast<const char*>(static_cast<const void*>(translation.spirv.data())), static_cast<std::streamsize>(translation.spirv.size() * 4));
            }
        }
    };

    const auto start = std::chrono::steady_clock::now();
    std::vector<std::thread> workers;

    for (unsigned i = 0; i < threads; i++) {
        workers.emplace_back(work);
    }

    for (std::thread& worker : workers) {
        worker.join();
    }

    wallMs = Milliseconds(start);
    return outcomes;
}

double Percentile(const std::vector<double>& sorted, double part) {
    return sorted.empty() ? 0.0 : sorted[std::min(sorted.size() - 1, static_cast<size_t>(part * static_cast<double>(sorted.size())))];
}

void PrintTimes(const char* what, std::vector<double> times) {
    std::sort(times.begin(), times.end());
    double sum = 0.0;

    for (const double time : times) {
        sum += time;
    }

    printf("%-28s mean %.3f ms, median %.3f, 99th percentile %.3f, worst %.3f\n", what, times.empty() ? 0.0 : sum / static_cast<double>(times.size()), Percentile(times, 0.5), Percentile(times, 0.99),
        times.empty() ? 0.0 : times.back());
}

/// Translates the folder and prints what came of it; the number of things that are wrong.
uint32_t RunFolder(const Arguments& arguments) {
    std::vector<OpenFile> files;
    uint32_t refusedFiles = 0;

    for (const fs::path& path : ContainersOf(arguments.folder)) {
        OpenFile file;
        file.path = path;
        file.bytes = ReadFile(path);
        files.push_back(std::move(file));
    }

    std::vector<Job> jobs;
    size_t entries = 0;
    size_t present = 0;

    for (uint32_t i = 0; i < files.size(); i++) {
        OpenFile& file = files[i];
        std::string reason;

        if (!file.container.Open(file.bytes, &reason)) {
            refusedFiles++;
            printf("refused: %s: %s\n", file.path.string().c_str(), reason.c_str());
            continue;
        }

        std::set<std::array<std::byte, 16>> seen;
        entries += file.container.EntryCount();

        for (uint32_t entry = 0; entry < file.container.EntryCount(); entry++) {
            if (file.container.Present(entry)) {
                present++;

                if (seen.insert(file.container.Identity(entry)).second) {
                    jobs.push_back({ i, entry });
                }
            }
        }
    }

    printf("%zu containers (%u refused), %zu entries, %zu with a program, %zu programs\n", files.size(), refusedFiles, entries, present, jobs.size());

    double wallMs = 0.0;
    const std::vector<Outcome> outcomes = TranslateAll(arguments, files, jobs, arguments.threads, true, wallMs);

    struct Counts {
        uint32_t programs = 0;
        uint32_t valid = 0;
        uint32_t invalid = 0;
        uint32_t refused = 0;
    };

    std::map<std::string, Counts> byStage;
    std::map<std::string, std::pair<uint32_t, std::string>> reasons;
    std::vector<double> translateTimes;
    std::vector<double> inflateTimes;
    Counts all;
    uint32_t same = 0;
    uint32_t different = 0;
    uint32_t notExpected = 0;
    uint64_t bytes = 0;

    for (size_t i = 0; i < jobs.size(); i++) {
        const Outcome& outcome = outcomes[i];
        const std::string name = std::string(StageName(outcome.stage)) + "/" + LowerStem(files[jobs[i].file].path) + "." + std::to_string(jobs[i].entry);

        for (Counts* counts : { &byStage[StageName(outcome.stage)], &all }) {
            counts->programs++;
            counts->valid += outcome.kind == Outcome::Valid;
            counts->invalid += outcome.kind == Outcome::Invalid;
            counts->refused += outcome.kind == Outcome::Refused;
        }

        inflateTimes.push_back(outcome.inflateMs);

        if (outcome.kind == Outcome::Refused || outcome.kind == Outcome::Invalid) {
            auto& reason = reasons[std::string(outcome.kind == Outcome::Refused ? "refused: " : "invalid: ") + outcome.reason.substr(0, 200)];

            if (reason.first++ == 0) {
                reason.second = name;
            }
        }

        if (outcome.kind != Outcome::Refused) {
            translateTimes.push_back(outcome.translateMs);
            bytes += uint64_t(outcome.words) * 4;
            same += outcome.compared == 's';
            notExpected += outcome.compared == 'n';

            if (outcome.compared == 'd' && different++ < 10) {
                printf("differs from the expected module: %s\n", name.c_str());
            }
        }
    }

    printf("%-10s %9s %9s %9s %9s\n", "stage", "programs", "valid", "invalid", "refused");

    for (const auto& [stage, counts] : byStage) {
        printf("%-10s %9u %9u %9u %9u\n", stage.c_str(), counts.programs, counts.valid, counts.invalid, counts.refused);
    }

    printf("%-10s %9u %9u %9u %9u\n", "all", all.programs, all.valid, all.invalid, all.refused);

    for (const auto& [reason, count] : reasons) {
        printf("%6u x %s (first: %s)\n", count.first, reason.c_str(), count.second.c_str());
    }

    if (arguments.bonesApart) {
        uint32_t apart = 0;
        uint32_t previous = 0;
        // By file: the programs that read their bones apart, and those of the frame before too.
        std::map<std::string, std::pair<uint32_t, uint32_t>> byFile;

        for (size_t i = 0; i < jobs.size(); i++) {
            const Outcome& outcome = outcomes[i];

            if (outcome.kind == Outcome::Refused || !outcome.bonesApart) {
                continue;
            }

            apart++;
            previous += outcome.previousBonesApart;
            auto& file = byFile[LowerStem(files[jobs[i].file].path)];
            file.first++;
            file.second += outcome.previousBonesApart;
        }

        printf("bones apart: %u programs of %zu files read them so, %u of them those of the frame before too\n", apart, byFile.size(), previous);

        for (const auto& [file, counts] : byFile) {
            printf("    %s: %u, %u\n", file.c_str(), counts.first, counts.second);
        }
    }

    printf("form %s, %u threads: %.0f ms for everything, %.1f MiB of SPIR-V\n", arguments.form.c_str(), arguments.threads, wallMs, static_cast<double>(bytes) / 1048576.0);
    PrintTimes("translating one program:", translateTimes);
    PrintTimes("inflating its blocks:", inflateTimes);

    if (!arguments.expected.empty()) {
        printf("against the expected modules: %u the same, %u different, %u without one\n", same, different, notExpected);
    }

    uint32_t wrong = all.invalid + different + refusedFiles;

    if (arguments.oneThreadToo) {
        Arguments quiet = arguments;
        quiet.expected.clear();
        quiet.dump.clear();
        const std::vector<Outcome> alone = TranslateAll(quiet, files, jobs, 1, false, wallMs);
        uint32_t differing = 0;
        translateTimes.clear();

        for (size_t i = 0; i < jobs.size(); i++) {
            differing += (alone[i].kind == Outcome::Refused) != (outcomes[i].kind == Outcome::Refused) || alone[i].hash != outcomes[i].hash || alone[i].words != outcomes[i].words;

            if (alone[i].kind != Outcome::Refused) {
                translateTimes.push_back(alone[i].translateMs);
            }
        }

        printf("one thread: %.0f ms for everything; %u programs differ from what %u threads gave\n", wallMs, differing, arguments.threads);
        PrintTimes("translating, one thread:", translateTimes);
        wrong += differing;
    }

    return wrong;
}

} // namespace

int main(int argc, char** argv) {
    Arguments arguments;
    std::vector<fs::path> positional;
    fs::path damagedList;

    for (int i = 1; i < argc; i++) {
        const std::string argument = argv[i];
        const bool hasValue = i + 1 < argc;

        if (argument == "--spirv-tools" && hasValue) {
            arguments.validatorDll = argv[++i];
        } else if (argument == "--dxc" && hasValue) {
            arguments.compiler = argv[++i];
        } else if (argument == "--form" && hasValue) {
            arguments.form = argv[++i];
        } else if (argument == "--threads" && hasValue) {
            arguments.threads = std::max(1, atoi(argv[++i]));
        } else if (argument == "--dump" && hasValue) {
            arguments.dump = argv[++i];
        } else if (argument == "--bones") {
            arguments.bonesApart = true;
        } else if (argument == "--list") {
            arguments.listOnly = true;
        } else if (argument == "--translate-only") {
            arguments.translateOnly = true;
        } else if (argument == "--memory") {
            arguments.memoryOnly = true;
        } else if (argument == "--backwards") {
            arguments.backwards = true;
        } else if (argument == "--one-thread-too") {
            arguments.oneThreadToo = true;
        } else if (argument == "--damaged" && hasValue) {
            arguments.damaged = static_cast<uint32_t>(strtoul(argv[++i], nullptr, 10));
        } else if (argument == "--damaged-first" && hasValue) {
            arguments.damagedFirst = static_cast<uint32_t>(strtoul(argv[++i], nullptr, 10));
        } else if (argument == "--damaged-from" && hasValue) {
            arguments.damagedFrom = static_cast<uint32_t>(strtoul(argv[++i], nullptr, 10));
        } else if (argument == "--damaged-list" && hasValue) {
            damagedList = argv[++i];
        } else if (argument == "--seed" && hasValue) {
            arguments.seed = strtoull(argv[++i], nullptr, 10);
        } else if (argument.rfind("--", 0) == 0) {
            printf("usage: ModernProgramsTest [--form natural|single|numbered] [--bones] [--threads <n>] [--one-thread-too] [--dump <folder>] [--damaged <n>] [--damaged-first <n>] [--seed <n>] [--list] [--memory] [--translate-only] [--backwards] [--spirv-tools <dll>] [--dxc <exe>] [<folder of containers> [<folder of expected modules>]]\n");
            return 2;
        } else {
            positional.push_back(argument);
        }
    }

    // A program started by RunDamaged: its files are those of the folder its first file was in.
    if (arguments.damagedFrom != UINT32_MAX) {
        DamagedOptions options;
        options.files = ContainersOf(damagedList);
        options.cases = arguments.damaged;
        options.seed = arguments.seed;
        return options.files.empty() ? 2 : RunDamagedCases(options, arguments.damagedFrom);
    }

    if (!positional.empty()) {
        arguments.folder = positional[0];
    }

    if (positional.size() > 1) {
        arguments.expected = positional[1];
    }

    if (arguments.translateOnly) {
        const RecordForm form = arguments.form == "single" ? RecordForm::Single : arguments.form == "numbered" ? RecordForm::Numbered : RecordForm::NumberedByDraw;
        return static_cast<int>(RunTranslateOnly({ arguments.folder, arguments.threads, form, arguments.backwards }));
    }

    if (arguments.memoryOnly) {
        const uint32_t failed = RunMemoryChecks(Compiler(arguments.compiler));
        printf("checks on the memory kept between programs: %u wrong\n", failed);
        return failed == 0 ? 0 : 1;
    }

    uint32_t wrong = 0;

    {
        const uint32_t failed = RunListChecks();
        printf("checks on the list of programs: %u wrong\n", failed);
        wrong += failed;
    }

    if (arguments.listOnly) {
        if (!arguments.folder.empty()) {
            const uint32_t failed = RunListFolderChecks(arguments.folder, arguments.validatorDll, arguments.threads);
            printf("checks on the list of programs with the folder: %u wrong\n", failed);
            wrong += failed;
        }

        return wrong == 0 ? 0 : 1;
    }

    {
        const Validator validator(arguments.validatorDll);

        if (!validator.Available()) {
            printf("wrong: the validator cannot be loaded, no module is validated: %s\n", arguments.validatorDll.c_str());
            wrong++;
        }

        const uint32_t failed = RunMadeChecks(validator);
        printf("checks on what the test makes: %u wrong\n", failed);
        const uint32_t failedCompiled = RunCompiledChecks(validator, Compiler(arguments.compiler));
        printf("checks on what the test compiles: %u wrong\n", failedCompiled);
        wrong += failed + failedCompiled;
        const uint32_t failedBones = RunBoneChecks(validator);
        printf("checks on the bones read apart: %u wrong\n", failedBones);
        const uint32_t failedCompiledBones = RunBoneCompiledChecks(validator, Compiler(arguments.compiler));
        printf("checks on the bones read apart, compiled: %u wrong\n", failedCompiledBones);
        wrong += failedBones + failedCompiledBones;
        const uint32_t failedMemory = RunMemoryChecks(Compiler(arguments.compiler));
        printf("checks on the memory kept between programs: %u wrong\n", failedMemory);
        wrong += failedMemory;
    }

    {
        const uint32_t failed = RunGroundChecks();
        printf("checks on the ground: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunFarGroundChecks();
        printf("checks on the far ground: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunBuildingChecks();
        printf("checks on the buildings: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunModelChecks();
        printf("checks on the models: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunPassChecks();
        printf("checks on the passes: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunFogChecks();
        printf("checks on the fog: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunSkyChecks();
        printf("checks on the sky: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunGrassChecks();
        printf("checks on the grass: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunDecalChecks();
        printf("checks on the decals: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunWaterChecks();
        printf("checks on the water: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunBendingChecks();
        printf("checks on the particles that bend: %u wrong\n", failed);
        wrong += failed;
    }

    {
        const uint32_t failed = RunSmoothingChecks();
        printf("checks on the smoothing: %u wrong\n", failed);
        wrong += failed;
    }

    if (!arguments.folder.empty()) {
        if (ContainersOf(arguments.folder).empty()) {
            printf("no container in %s\n", arguments.folder.string().c_str());
            return 2;
        }

        if (arguments.damaged == 0) {
            const uint32_t failedGround = RunGroundFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the ground's programs of the folder: %u wrong\n", failedGround);
            wrong += failedGround;
            const uint32_t failedFar = RunFarGroundFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the far ground's programs of the folder: %u wrong\n", failedFar);
            wrong += failedFar;
            const uint32_t failedBuildings = RunBuildingFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the buildings' programs of the folder: %u wrong\n", failedBuildings);
            wrong += failedBuildings;
            const uint32_t failedModels = RunModelFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the models' programs of the folder: %u wrong\n", failedModels);
            wrong += failedModels;
            const uint32_t failedBones = RunBoneFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the bones apart of the folder: %u wrong\n", failedBones);
            wrong += failedBones;
            const uint32_t failedPasses = RunPassFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the passes' programs of the folder: %u wrong\n", failedPasses);
            wrong += failedPasses;
            const uint32_t failedList = RunListFolderChecks(arguments.folder, arguments.validatorDll, arguments.threads);
            printf("checks on the list of programs with the folder: %u wrong\n", failedList);
            wrong += failedList;
            const uint32_t failedFog = RunFogFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the fog's programs of the folder: %u wrong\n", failedFog);
            wrong += failedFog;
            const uint32_t failedSky = RunSkyFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the sky's programs of the folder: %u wrong\n", failedSky);
            wrong += failedSky;

            const uint32_t failedGrass = RunGrassFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the grass's programs of the folder: %u wrong\n", failedGrass);
            wrong += failedGrass;

            const uint32_t failedDecals = RunDecalFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the decals' programs of the folder: %u wrong\n", failedDecals);
            wrong += failedDecals;

            const uint32_t failedWater = RunWaterFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the water's programs of the folder: %u wrong\n", failedWater);
            wrong += failedWater;

            const uint32_t failedBending = RunBendingFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the programs of the folder that bend: %u wrong\n", failedBending);
            wrong += failedBending;

            const uint32_t failedSmoothing = RunSmoothingFolderChecks(arguments.folder, Validator(arguments.validatorDll));
            printf("checks on the smoothing's programs of the folder: %u wrong\n", failedSmoothing);
            wrong += failedSmoothing;
            wrong += RunFolder(arguments);
        } else {
            DamagedOptions options;
            options.files = { arguments.folder };
            options.first = arguments.damagedFirst;
            options.cases = arguments.damaged;
            options.seed = arguments.seed;
            wrong += RunDamaged(argv[0], options);
        }
    }

    return wrong == 0 ? 0 : 1;
}
