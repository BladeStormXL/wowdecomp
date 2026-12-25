// The file that keeps the translations of the start (ProgramPack.h) and the start that fills it (ProgramSetup.h). The checks
// work on files made here, around bytes no translator can read, and on a translator of their own: what is checked is which
// programs are translated, when, and what the file gives back, whatever a run before it left.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <new>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Program.h"

#include "engine/graphics/device/vulkan/ProgramPack.h"
#include "engine/graphics/device/vulkan/ProgramSetup.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using GxVk::ProgramFile;
using GxVk::ProgramPack;
using GxVk::ProgramSetup;
using GxVk::TranslatedPrograms;
using ModernPrograms::Stage;
using ModernPrograms::TranslateOptions;
using ModernPrograms::TranslationKey;
using ModernProgramsTest::Bytes;
using ModernProgramsTest::NO_PROGRAM;
using Outcome = ProgramSetup::Outcome;

constexpr TranslateOptions NORMAL = TranslatedPrograms::NORMAL_OPTIONS;
constexpr TranslateOptions APART = { ModernPrograms::RecordForm::NumberedByDraw, true };
/// A program whose code has this many bytes is refused by the translator of the checks.
constexpr size_t REFUSED_CODE_BYTES = 777;

fs::path Work(const char* name) {
    return fs::temp_directory_path() / "GxVulkanTest" / "packs" / name;
}

/// The words the translator of the checks gives for a program: the same for the same program and options, and for no other.
std::vector<uint32_t> WordsOf(std::span<const std::byte> program, const TranslateOptions& options) {
    uint64_t seed = options.Key();

    for (size_t at = 0; at < program.size(); at += 97) {
        seed = seed * 0x100000001B3ull ^ std::to_integer<uint64_t>(program[at]) ^ (program.size() << 20);
    }

    ModernProgramsTest::Random random{ seed };
    std::vector<uint32_t> words(300 + random.Under(4000));
    words[0] = spv::MagicNumber;

    // Runs of the same word, as a real module has them: the file deflates them.
    for (size_t at = 1; at < words.size(); at++) {
        words[at] = at % 8 ? words[at - 1] : static_cast<uint32_t>(random.Next());
    }

    return words;
}

/** The translator of the checks, and what was asked of it. */
struct Translator {
    std::atomic<uint32_t> calls = 0;
    /// Milliseconds each call takes.
    uint32_t slow = 0;

    ProgramSetup::Translate Get() {
        return [this](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* reason) {
            this->calls++;

            if (this->slow) {
                Sleep(this->slow);
            }

            ModernPrograms::ProgramParts parts;

            if (!ModernPrograms::ReadProgram(program, parts, reason)) {
                return false;
            }

            if (parts.bitcode.size() == REFUSED_CODE_BYTES) {
                *reason = "refused by the check";
                return false;
            }

            translation.stage = parts.stage;
            translation.spirv = WordsOf(program, options);
            return true;
        };
    }
};

/** The files of a game, and what was read of them. */
struct Game {
    std::map<std::string, Bytes> files;
    std::atomic<uint32_t> wholeReads = 0;
    std::atomic<uint32_t> startReads = 0;
    std::atomic<uint64_t> startBytes = 0;

    ProgramSetup::ReadFile Read() {
        return [this](const std::string& name, size_t most, Bytes& bytes) {
            const auto found = this->files.find(ProgramPack::SourceName(name));
            this->wholeReads++;

            if (found == this->files.end() || found->second.size() > most) {
                return false;
            }

            bytes = found->second;
            return true;
        };
    }

    ProgramSetup::ReadStart ReadStart() {
        return [this](const std::string& name, size_t most, Bytes& bytes, uint64_t& fileBytes) {
            const auto found = this->files.find(ProgramPack::SourceName(name));

            if (found == this->files.end()) {
                return false;
            }

            this->startReads++;
            fileBytes = found->second.size();
            bytes.assign(found->second.begin(), found->second.begin() + std::min(most, found->second.size()));
            this->startBytes += bytes.size();
            return true;
        };
    }
};

Bytes Program(Stage stage, uint64_t seed, size_t codeBytes = 0) {
    ModernProgramsTest::Random random{ seed };
    const size_t bytes = codeBytes ? codeBytes : 600 + random.Under(5000);
    return ModernProgramsTest::MakeProgram(stage == Stage::Vertex ? 1 : stage == Stage::Compute ? 5 : 0, ModernProgramsTest::NoiseAsCode(bytes, seed));
}

std::string NameOf(Stage stage, const char* container) {
    return ProgramPack::SourceName(TranslatedPrograms::FileName(container, stage));
}

/** What a game of the checks holds: programs by number, and the files with the numbers of their entries. */
struct Layout {
    struct File {
        std::string name;
        Stage stage;
        std::vector<uint32_t> entries;
    };

    std::vector<File> files;

    /// The program of a number, another one for each stage. 7 is refused.
    static Bytes Make(Stage stage, uint32_t number) { return Program(stage, number >= 1000 ? number : number + (stage == Stage::Vertex ? 50000 : 0), number == 7 ? REFUSED_CODE_BYTES : 0); }

    void Fill(Game& game) const {
        for (const File& file : this->files) {
            std::vector<uint32_t> numbers;
            std::vector<Bytes> programs;
            std::vector<uint32_t> entries;

            for (const uint32_t number : file.entries) {
                if (number == NO_PROGRAM) {
                    entries.push_back(NO_PROGRAM);
                    continue;
                }

                auto known = std::find(numbers.begin(), numbers.end(), number);

                if (known == numbers.end()) {
                    numbers.push_back(number);
                    programs.push_back(Make(file.stage, number));
                    known = numbers.end() - 1;
                }

                entries.push_back(static_cast<uint32_t>(known - numbers.begin()));
            }

            game.files[file.name] = ModernProgramsTest::MakeContainer(programs, entries);
        }
    }

    std::vector<ProgramFile> List(bool apart = false) const {
        std::vector<ProgramFile> list;

        for (const File& file : this->files) {
            list.push_back({ file.name, file.stage, 0, file.stage == Stage::Vertex && apart ? std::vector<TranslateOptions>{ NORMAL, APART } : std::vector<TranslateOptions>{ NORMAL } });
        }

        return list;
    }
};

/// Two files of pixel programs and two of vertex programs: entries that share a program, entries without one, a program
/// that is refused (7), and one program in two files (1000).
Layout UsualLayout() {
    Layout layout;
    layout.files.push_back({ NameOf(Stage::Pixel, "first"), Stage::Pixel, { 1, 2, NO_PROGRAM, 2, 3, 1000, 7, 4, 1 } });
    layout.files.push_back({ NameOf(Stage::Pixel, "second"), Stage::Pixel, { 10, 1000, 11, NO_PROGRAM, 12, 12, 13, 14, 15, 16, 17, 18 } });
    layout.files.push_back({ NameOf(Stage::Vertex, "first"), Stage::Vertex, { 1, 2, 3, 3, NO_PROGRAM, 4 } });
    layout.files.push_back({ NameOf(Stage::Vertex, "third"), Stage::Vertex, { 20, 21, 22 } });
    return layout;
}

/// The different programs of a layout, each counted once for each set of options.
uint32_t DistinctOf(const Layout& layout, bool apart = false) {
    std::set<std::pair<int, uint32_t>> seen;
    uint32_t count = 0;

    for (const Layout::File& file : layout.files) {
        for (const uint32_t number : file.entries) {
            if (number != NO_PROGRAM && seen.insert({ static_cast<int>(file.stage), number }).second) {
                count += file.stage == Stage::Vertex && apart ? 2 : 1;
            }
        }
    }

    return count;
}

ProgramSetup::Job JobOf(const fs::path& folder, Game& game, Translator& translator, uint32_t threads = 4) {
    ProgramSetup::Job job;
    job.packFile = (folder / "Programs.pack").string();
    job.oldFolder = (folder / "Programs").string();
    job.threads = threads;
    job.read = game.Read();
    job.readStart = game.ReadStart();
    job.translate = translator.Get();
    return job;
}

/// Every entry of every file gives what the translator gave, read by its place.
bool AllRight(const ProgramPack& pack, const Layout& layout, bool apart = false) {
    bool right = true;
    std::vector<uint32_t> words;

    for (const Layout::File& file : layout.files) {
        for (uint32_t entry = 0; entry < file.entries.size(); entry++) {
            for (const TranslateOptions& options : { NORMAL, APART }) {
                if (options == APART && !(apart && file.stage == Stage::Vertex)) {
                    continue;
                }

                const ProgramPack::Found found = pack.ReadEntry(file.name, options.Key(), entry, file.stage, words);
                const uint32_t number = file.entries[entry];

                if (number == NO_PROGRAM) {
                    right &= found == ProgramPack::Found::Missing;
                } else if (number == 7) {
                    right &= found == ProgramPack::Found::Refused;
                } else {
                    right &= found == ProgramPack::Found::Words && words == WordsOf(Layout::Make(file.stage, number), options);
                }
            }
        }
    }

    return right;
}

fs::path Fresh(const char* name) {
    const fs::path folder = Work(name);
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

void ChangeByte(const fs::path& file, uint64_t at) {
    std::fstream stream(file, std::ios::in | std::ios::out | std::ios::binary);
    stream.seekg(static_cast<std::streamoff>(at));
    char byte = 0;
    stream.get(byte);
    stream.seekp(static_cast<std::streamoff>(at));
    stream.put(static_cast<char>(byte ^ 0x5A));
}

TranslationKey KeyOf(const Bytes& program, const TranslateOptions& options) {
    TranslationKey key;
    ModernPrograms::KeyOf(program, options, key);
    return key;
}

/// The file alone: what is added comes back, a refusal too, and only what an index names.
void CheckFile() {
    const fs::path folder = Fresh("file");
    const std::string file = (folder / "Programs.pack").string();
    const Bytes a = Program(Stage::Pixel, 1);
    const Bytes b = Program(Stage::Vertex, 2);
    const Bytes c = Program(Stage::Pixel, 3);
    std::vector<uint32_t> words;
    std::string reason;

    {
        ProgramPack pack;
        Expect(pack.Open(file) == ProgramPack::State::Missing && pack.Add(KeyOf(a, NORMAL), Stage::Pixel, WordsOf(a, NORMAL), {}) == ProgramPack::NO_RECORD, "no file: nothing is there, and nothing is added before the file is taken");
        Expect(pack.BeginWrite(), "the file is made");
        const uint32_t first = pack.Add(KeyOf(a, NORMAL), Stage::Pixel, WordsOf(a, NORMAL), {});
        const uint32_t second = pack.Add(KeyOf(b, NORMAL), Stage::Vertex, WordsOf(b, NORMAL), {});
        const uint32_t apart = pack.Add(KeyOf(b, APART), Stage::Vertex, WordsOf(b, APART), {});
        const uint32_t refused = pack.Add(KeyOf(c, NORMAL), Stage::Pixel, {}, "no reason");
        Expect(first == 0 && second == 1 && apart == 2 && refused == 3 && pack.Add(KeyOf(a, NORMAL), Stage::Pixel, WordsOf(c, NORMAL), {}) == first, "translations are added once for a key, the options are part of it");
        Expect(pack.Read(KeyOf(a, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words && words == WordsOf(a, NORMAL) && pack.Read(KeyOf(b, APART), Stage::Vertex, words) == ProgramPack::Found::Words
                && words == WordsOf(b, APART),
            "and read back before any index is written");
        Expect(pack.Read(KeyOf(c, NORMAL), Stage::Pixel, words, &reason) == ProgramPack::Found::Refused && reason == "no reason" && words.empty(), "a refusal comes back with its reason");
        Expect(pack.Read(KeyOf(c, APART), Stage::Pixel, words) == ProgramPack::Found::Missing, "what was not added is missing");

        ProgramPack other;
        Expect(other.Open(file) != ProgramPack::State::Ready && !other.BeginWrite(), "a second client finds no index yet, and cannot write");
        Expect(pack.Checkpoint(), "an index is written");
        Expect(other.Open(file) == ProgramPack::State::Ready && other.Read(KeyOf(b, NORMAL), Stage::Vertex, words) == ProgramPack::Found::Words && words == WordsOf(b, NORMAL) && !other.BeginWrite(),
            "then the second client reads what the first has finished, and still cannot write");

        // Added after the index, and never named: the client ends here.
        pack.Add(KeyOf(c, APART), Stage::Pixel, WordsOf(c, APART), {});
    }

    ProgramPack pack;
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 4 && pack.Describe().refused == 1, "a writer that ends without a word leaves the last index it finished");
    Expect(pack.Read(KeyOf(c, APART), Stage::Pixel, words) == ProgramPack::Found::Missing && pack.Read(KeyOf(a, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words && words == WordsOf(a, NORMAL),
        "with all it names, and nothing else");
    Expect(pack.Read(KeyOf(a, NORMAL), Stage::Vertex, words) == ProgramPack::Found::Damaged && words.empty(), "a module asked for another stage is not given");
    pack.ForgetDamage();
    TranslationKey older = KeyOf(a, NORMAL);
    older.version++;
    Expect(!pack.Has(older), "a key of another version of the translator is not there");

    // The next writer goes on after the index.
    Expect(pack.BeginWrite() && pack.Add(KeyOf(c, APART), Stage::Pixel, WordsOf(c, APART), {}) == 4 && pack.EndWrite(), "the next writer adds to it");
    pack.Close();
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 5 && pack.Read(KeyOf(c, APART), Stage::Pixel, words) == ProgramPack::Found::Words && words == WordsOf(c, APART),
        "and what it added is there at the next start");
    const ProgramPack::Contents contents = pack.Describe();
    const size_t raw = (WordsOf(a, NORMAL).size() + WordsOf(b, NORMAL).size() + WordsOf(b, APART).size() + WordsOf(c, APART).size()) * sizeof(uint32_t);
    printf("  %llu bytes for %zu bytes of modules\n", static_cast<unsigned long long>(contents.bytes), raw);
    Expect(contents.bytes < raw / 2 && contents.usedBytes <= contents.bytes, "the modules are deflated");
    pack.Close();
}

/// What a damaged file gives.
void CheckDamage() {
    const fs::path folder = Fresh("damage");
    const fs::path path = folder / "Programs.pack";
    const std::string file = path.string();
    const Bytes a = Program(Stage::Pixel, 1);
    const Bytes b = Program(Stage::Pixel, 2);
    std::vector<uint32_t> words;
    ProgramPack pack;
    pack.Open(file);
    pack.BeginWrite();
    pack.Add(KeyOf(a, NORMAL), Stage::Pixel, WordsOf(a, NORMAL), {});
    pack.Checkpoint();
    const uint64_t firstEnd = fs::file_size(path);
    pack.Add(KeyOf(b, NORMAL), Stage::Pixel, WordsOf(b, NORMAL), {});
    pack.EndWrite();
    pack.Close();
    const fs::path whole = folder / "whole";
    fs::copy_file(path, whole);
    const uint64_t size = fs::file_size(path);

    // The first module.
    ChangeByte(path, 300);
    Expect(pack.Open(file) == ProgramPack::State::Ready && !pack.DamageNoted() && pack.Read(KeyOf(a, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Damaged && words.empty() && pack.DamageNoted(),
        "a module that changed on the disk is not given, and a note says so for the next start");
    Expect(pack.Read(KeyOf(b, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words && words == WordsOf(b, NORMAL), "the others are");
    Expect(pack.BeginWrite() && pack.DropDamaged(3, {}) == 1 && pack.EndWrite() && !pack.Has(KeyOf(a, NORMAL)) && pack.Has(KeyOf(b, NORMAL)), "looking at every module takes the damaged one away");
    pack.ForgetDamage();
    pack.Close();
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 1 && !pack.DamageNoted() && pack.Read(KeyOf(b, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words,
        "and the file is whole again without it");
    pack.Close();

    // The last index: the one before it still counts.
    fs::copy_file(whole, path, fs::copy_options::overwrite_existing);
    ChangeByte(path, size - 9);
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 1 && pack.Has(KeyOf(a, NORMAL)) && !pack.Has(KeyOf(b, NORMAL)), "a damaged index gives way to the one written before it");
    Expect(pack.BeginWrite() && pack.Add(KeyOf(b, NORMAL), Stage::Pixel, WordsOf(b, NORMAL), {}) == 1 && pack.EndWrite(), "which is written after again");
    pack.Close();
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 2 && pack.Read(KeyOf(b, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words && words == WordsOf(b, NORMAL),
        "and read at the next start");
    pack.Close();

    // Cut inside the last index, then inside the first.
    fs::copy_file(whole, path, fs::copy_options::overwrite_existing);
    fs::resize_file(path, size - 20);
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 1, "a file cut short gives the index that is whole");
    pack.Close();
    fs::resize_file(path, firstEnd - 20);
    Expect(pack.Open(file) == ProgramPack::State::Damaged && pack.Describe().records == 0, "and none when no index is");
    Expect(pack.BeginWrite() && pack.Add(KeyOf(b, NORMAL), Stage::Pixel, WordsOf(b, NORMAL), {}) == 0 && pack.EndWrite(), "such a file is made again");
    pack.Close();

    // Both headers.
    fs::copy_file(whole, path, fs::copy_options::overwrite_existing);
    ChangeByte(path, 20);
    ChangeByte(path, 148);
    Expect(pack.Open(file) == ProgramPack::State::Damaged, "damaged headers: no file");
    pack.Close();

    // Not ours at all.
    std::ofstream(path, std::ios::binary | std::ios::trunc) << "some other file";
    Expect(pack.Open(file) == ProgramPack::State::Damaged, "another file under the name: no file");
    pack.Close();

    // No more room after the first module.
    fs::remove(path);
    pack.Open(file);
    pack.BeginWrite();
    pack.Add(KeyOf(a, NORMAL), Stage::Pixel, WordsOf(a, NORMAL), {});
    pack.Checkpoint();
    pack.LimitWrites(fs::file_size(path) + 100);
    Expect(pack.Add(KeyOf(b, NORMAL), Stage::Pixel, WordsOf(b, NORMAL), {}) == ProgramPack::NO_RECORD && !pack.Checkpoint() && !pack.Has(KeyOf(b, NORMAL)), "a disk that is full refuses a module, and nothing is written after it");
    pack.EndWrite();
    pack.LimitWrites(UINT64_MAX);
    pack.Close();
    Expect(pack.Open(file) == ProgramPack::State::Ready && pack.Describe().records == 1 && pack.Read(KeyOf(a, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Words, "what was written before it is good");
    pack.Close();
}

/// The start: everything once, then nothing, then only what is new.
void CheckStart() {
    const fs::path folder = Fresh("start");
    Game game;
    Translator translator;
    Layout layout = UsualLayout();
    layout.Fill(game);
    std::vector<ProgramFile> list = layout.List(true);
    ProgramSetup::Job job = JobOf(folder, game, translator);
    const uint32_t distinct = DistinctOf(layout, true);
    ProgramPack pack;

    // A game without any of the files.
    {
        Game none;
        ProgramSetup::Job empty = JobOf(folder, none, translator);
        const ProgramSetup::Result result = ProgramSetup::Run(pack, list, empty);
        Expect(result.outcome == Outcome::NoFiles && !pack.IsOpen() && !fs::exists(job.packFile) && !none.wholeReads, "none of the files: nothing is opened, read or written");
    }

    uint32_t shows = 0;
    ProgramSetup::Progress last;
    bool forward = true;
    job.show = [&](const ProgramSetup::Progress& progress) {
        forward &= progress.doneBytes >= last.doneBytes && progress.doneBytes <= progress.totalBytes && progress.totalBytes == (last.totalBytes ? last.totalBytes : progress.totalBytes);
        last = progress;
        shows++;
    };
    ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.files == 4 && result.filesToDo == 4 && result.translated + result.refused == distinct && translator.calls == distinct && result.refused == 1,
        "a first start translates every program of every file once for each set of options, however many entries and files name it");
    Expect(result.programs == distinct + 1 && result.known == 1, "the program that two files hold is translated for the first and known for the second");
    printf("  %u calls for the progress, %llu of %llu bytes, %u of %u files, forward %d\n", shows, static_cast<unsigned long long>(last.doneBytes), static_cast<unsigned long long>(last.totalBytes), last.files, last.totalFiles, forward);
    Expect(forward && shows > 20 && last.doneBytes == last.totalBytes && last.totalBytes && last.files == 4 && last.totalFiles == 4, "the progress only goes forward, to the end");
    Expect(AllRight(pack, layout, true), "every entry gives its translation by its place, a refused one its refusal");
    pack.Close();

    // The second start.
    translator.calls = 0;
    game.wholeReads = 0;
    game.startBytes = 0;
    job.show = [&](const ProgramSetup::Progress&) { shows = UINT32_MAX; };
    shows = 0;
    result = ProgramSetup::Run(pack, list, job);
    uint64_t tables = 0;

    for (const auto& [name, bytes] : game.files) {
        tables += bytes.size();
    }

    printf("  a start that finds everything read %llu of %llu bytes, in %.3f ms\n", static_cast<unsigned long long>(game.startBytes.load()), static_cast<unsigned long long>(tables), result.wholeMs);
    Expect(result.outcome == Outcome::AllThere && !translator.calls && !game.wholeReads && !shows && result.filesToDo == 0, "the second start translates nothing, reads no file whole and shows nothing");
    Expect(AllRight(pack, layout, true), "and gives the same");
    pack.Close();

    // One program of one file changes, another file gains an entry, a third file is new.
    layout.files[0].entries[4] = 30;
    layout.files[2].entries.push_back(31);
    layout.files.push_back({ NameOf(Stage::Pixel, "new"), Stage::Pixel, { 1, 40, 41 } });
    layout.Fill(game);
    list = layout.List(true);
    translator.calls = 0;
    job.show = {};
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.filesToDo == 3 && translator.calls == 5 && result.translated == 5, "after a change only the programs that are new are translated: one, two for a vertex one, two of a new file");
    Expect(AllRight(pack, layout, true), "and every entry gives what it should, the moved ones too");
    pack.Close();

    // A file goes: what the pack knew of it goes at the next writing.
    game.files.erase(layout.files[3].name);
    Layout::File gone = layout.files[3];
    layout.files.erase(layout.files.begin() + 3);
    layout.files[0].entries[0] = 50;
    layout.Fill(game);
    result = ProgramSetup::Run(pack, list, job);
    std::vector<uint32_t> words;
    ProgramPack::Source source;
    Expect(result.outcome == Outcome::Made && result.translated == 1 && !pack.GetSource(gone.name, NORMAL.Key(), source) && pack.ReadEntry(gone.name, NORMAL.Key(), 0, Stage::Vertex, words) == ProgramPack::Found::Missing,
        "a file that is gone is forgotten");
    Expect(AllRight(pack, layout, true), "the others stay");
    pack.Close();

    // A set of options more for a file that is there.
    list = layout.List(true);
    list[0].options.push_back(APART);
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.filesToDo == 1 && translator.calls == 7 && pack.ReadEntry(layout.files[0].name, APART.Key(), 1, Stage::Pixel, words) == ProgramPack::Found::Words
            && words == WordsOf(Layout::Make(Stage::Pixel, 2), APART),
        "a new set of options for a file translates that file alone, with these options alone");
    pack.Close();

    // A file that is no file of programs, and one of the other stage.
    game.files[NameOf(Stage::Pixel, "nothing")] = ModernProgramsTest::Noise(5000, 3);
    game.files[NameOf(Stage::Pixel, "vertices")] = game.files[layout.files[2].name];
    // A file that cannot be read as programs is damaged, whatever its lister saw of it: it is looked at again at each start.
    list.push_back({ NameOf(Stage::Pixel, "nothing"), Stage::Pixel, 500, { NORMAL } });
    list.push_back({ NameOf(Stage::Pixel, "vertices"), Stage::Pixel, 0, { NORMAL } });
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.filesToDo == 2 && !translator.calls, "a file that holds no programs for its folder is read once");
    pack.Close();
    game.wholeReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.filesToDo == 1 && game.wholeReads == 1 && !translator.calls, "the one of another stage is not read again; the one that cannot be read is, alone");
    game.files.erase(NameOf(Stage::Pixel, "nothing"));
    list.erase(list.end() - 2);
    pack.Close();

    // The one who lists the files says what it saw of each without opening it: the pack writes it down, and a file seen the
    // same again is not opened.
    for (size_t at = 0; at < list.size(); at++) {
        list[at].seen = list[at].seen ? list[at].seen : 100 + at;
    }

    pack.Open(job.packFile);
    game.startReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::AllThere && game.startReads >= list.size(), "files seen for the first time are opened, and nothing is translated");
    pack.Close();
    pack.Open(job.packFile);
    game.startReads = 0;
    game.wholeReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    printf("  a start that sees every file as the pack does: %.3f ms\n", result.wholeMs);
    Expect(result.outcome == Outcome::AllThere && !game.startReads && !game.wholeReads && result.files == list.size() && pack.ReadEntry(layout.files[0].name, NORMAL.Key(), 1, Stage::Pixel, words) == ProgramPack::Found::Words,
        "files seen as the pack saw them are not opened, and their programs are found");
    // One is seen otherwise and is the same inside; then one is seen otherwise and has changed.
    list[1].seen = 999;
    result = ProgramSetup::Run(pack, list, job);
    const uint32_t opened = game.startReads;
    game.startReads = 0;
    const ProgramSetup::Result again = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::AllThere && opened >= 1 && opened <= 2 && again.outcome == Outcome::AllThere && !game.startReads, "a file seen otherwise is opened alone, once");
    layout.files[1].entries[0] = 60;
    layout.Fill(game);
    list[1].seen = 1000;
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.filesToDo == 1 && translator.calls == 1 && pack.ReadEntry(layout.files[1].name, NORMAL.Key(), 0, Stage::Pixel, words) == ProgramPack::Found::Words
            && words == WordsOf(Layout::Make(Stage::Pixel, 60), NORMAL),
        "and one that changed is translated");
    game.startReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::AllThere && !game.startReads, "after which no file is opened again");
    pack.Close();

    // A file whose head gives tables far past its end: no more is asked of it than it has, and it holds no program.
    Bytes& wrong = game.files[NameOf(Stage::Pixel, "wronghead")];
    wrong = game.files[layout.files[0].name];
    const uint32_t many = 0x7FFFFFF0;
    memcpy(wrong.data() + 16, &many, sizeof(many));
    memcpy(wrong.data() + 28, &many, sizeof(many));
    list.push_back({ NameOf(Stage::Pixel, "wronghead"), Stage::Pixel, 0, { NORMAL } });
    uint64_t mostAsked = 0;
    const ProgramSetup::ReadStart readStart = job.readStart;
    job.readStart = [&](const std::string& name, size_t most, Bytes& bytes, uint64_t& fileBytes) {
        mostAsked = std::max<uint64_t>(mostAsked, most);
        return readStart(name, most, bytes, fileBytes);
    };
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && !translator.calls && mostAsked <= (64u << 20) && pack.GetSource(NameOf(Stage::Pixel, "wronghead"), NORMAL.Key(), source) && source.entries.empty()
            && source.damaged && !source.complete && result.damagedFiles == 1,
        "a file whose head gives tables past its end is asked for no more than a file can hold, and is kept as damaged, with no program");
    pack.Close();
}

/// Cancelled, out of room, and written again without what is no longer used.
void CheckStops() {
    const fs::path folder = Fresh("stops");
    Game game;
    Translator translator;
    Layout layout = UsualLayout();
    layout.Fill(game);
    const std::vector<ProgramFile> list = layout.List();
    ProgramSetup::Job job = JobOf(folder, game, translator, 2);
    const uint32_t distinct = DistinctOf(layout);
    ProgramPack pack;

    // The player cancels after a few programs.
    job.cancelled = [&] { return translator.calls >= 6; };
    ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    const uint32_t first = translator.calls;
    Expect(result.outcome == Outcome::Stopped && first >= 6 && first < distinct, "a cancelled start stops between programs");
    pack.Close();
    job.cancelled = {};
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == distinct, "the next start translates what is left, and nothing twice");
    Expect(AllRight(pack, layout), "and every entry is right");
    pack.Close();

    // No more room in the middle of a start.
    fs::remove(job.packFile);
    translator.calls = 0;
    pack.Open(job.packFile);
    pack.BeginWrite();
    pack.LimitWrites(20000);
    result = ProgramSetup::Run(pack, list, job);
    const uint32_t before = translator.calls;
    Expect(result.outcome == Outcome::NoDisk && before < distinct, "a disk that is full stops the start");
    pack.LimitWrites(UINT64_MAX);
    pack.Close();
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && AllRight(pack, layout), "with room again, the next start ends the work");
    printf("  %u programs translated before the disk was full, %u after\n", before, translator.calls - before);
    pack.Close();

    // Most programs change: the file is written again without the old ones.
    const uint64_t large = fs::file_size(job.packFile);

    for (Layout::File& file : layout.files) {
        for (uint32_t& number : file.entries) {
            number = number == NO_PROGRAM || number == 1 ? number : number + 100;
        }
    }

    layout.Fill(game);
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.compacted && AllRight(pack, layout), "when most of the file is no longer used it is written again without the rest, and gives the same");
    printf("  %llu bytes before, %llu with the new programs and without the old\n", static_cast<unsigned long long>(large), static_cast<unsigned long long>(fs::file_size(job.packFile)));
    pack.Close();
    Expect(pack.Open(job.packFile) == ProgramPack::State::Ready && ProgramSetup::Run(pack, list, job).outcome == Outcome::AllThere && AllRight(pack, layout), "and so at the next start");
    pack.Close();

    // Another client holds the pack and writes nothing: this one waits, and is cancelled while it does.
    fs::remove(job.packFile);
    ProgramPack other;
    other.Open(job.packFile);
    other.BeginWrite();
    translator.calls = 0;
    uint32_t waits = 0;
    job.show = [&](const ProgramSetup::Progress& progress) { waits += progress.waiting; };
    Clock::time_point began = Clock::now();
    job.cancelled = [&] { return Clock::now() - began > std::chrono::milliseconds(300); };
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Stopped && !translator.calls && result.waitedMs >= 250.0 && waits >= 1, "while another client writes the pack, this one waits and translates nothing; cancelled, it stops waiting");
    pack.Close();

    // The other one lets the pack go without having done the work: this one does it.
    job.cancelled = {};
    waits = 0;
    std::thread release([&] {
        Sleep(400);
        other.EndWrite();
        other.Close();
    });
    result = ProgramSetup::Run(pack, list, job);
    release.join();
    Expect(result.outcome == Outcome::Made && result.waitedMs >= 300.0 && waits >= 1 && translator.calls == result.translated + result.refused && result.translated && AllRight(pack, layout),
        "when the other client lets the pack go, this one takes the work over");
    pack.Close();

    // The window comes before the files are opened when the pack does not know them, and not at all when it does.
    Layout more = layout;
    uint32_t readsAtFirst = UINT32_MAX;
    uint64_t totalAtFirst = UINT64_MAX;
    uint32_t shows = 0;
    job.show = [&](const ProgramSetup::Progress& progress) {
        if (!shows++) {
            readsAtFirst = game.startReads;
            totalAtFirst = progress.totalBytes;
        }
    };
    fs::remove(job.packFile);
    pack.Open(job.packFile);
    game.startReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && readsAtFirst == 0 && totalAtFirst == 0 && shows > 1, "at a first start the work is shown before any file is opened, without totals yet");
    shows = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::AllThere && !shows, "a start with nothing to do shows nothing");
    more.files.push_back({ NameOf(Stage::Pixel, "later"), Stage::Pixel, { 70, 71 } });
    more.Fill(game);
    const std::vector<ProgramFile> longer = more.List();
    shows = 0;
    readsAtFirst = UINT32_MAX;
    game.startReads = 0;
    result = ProgramSetup::Run(pack, longer, job);
    Expect(result.outcome == Outcome::Made && readsAtFirst == 0 && totalAtFirst == 0, "a file more is shown before it is opened too");
    pack.Close();
}

/// The translations a thread made while the game was played, and the modules that were damaged since.
void CheckPlaying() {
    const fs::path folder = Fresh("playing");
    Game game;
    Translator translator;
    const Layout layout = UsualLayout();
    layout.Fill(game);
    const std::vector<ProgramFile> list = layout.List();
    // One thread: the modules are in the file in the order of the entries.
    ProgramSetup::Job job = JobOf(folder, game, translator, 1);
    const auto pack = std::make_shared<ProgramPack>();
    const ModernPrograms::ProgramName first = { "first", 0, Stage::Pixel };
    const ModernPrograms::ProgramName shared = { "second", 1, Stage::Pixel };
    const ModernPrograms::ProgramName refused = { "first", 6, Stage::Pixel };
    const ModernPrograms::ProgramName vertex = { "third", 2, Stage::Vertex };
    uint32_t playing = 0;
    const auto whilePlaying = [&](std::span<const std::byte> program, ModernPrograms::Translation& translation, std::string* reason) {
        playing++;
        return translator.Get()(program, NORMAL, translation, reason);
    };
    const auto wait = [](TranslatedPrograms& programs, const ModernPrograms::ProgramName& name) {
        std::optional<std::span<const uint32_t>> words;

        for (uint32_t tries = 0; tries < 500 && !(words = programs.Find(name)); tries++) {
            Sleep(10);
        }

        return words ? std::vector<uint32_t>(words->begin(), words->end()) : std::vector<uint32_t>{ 0 };
    };

    // A session without a pack leaves files of its own.
    {
        TranslatedPrograms programs(game.Read(), job.oldFolder, whilePlaying);
        Expect(wait(programs, first) == WordsOf(Layout::Make(Stage::Pixel, 1), NORMAL) && wait(programs, vertex) == WordsOf(Layout::Make(Stage::Vertex, 22), NORMAL) && playing == 2, "without a pack, a session translates what it is asked");
    }

    uint32_t old = 0;

    for (const fs::directory_entry& entry : fs::directory_iterator(job.oldFolder)) {
        old += entry.path().extension() == ".spv";
    }

    // Not ours: it must stay.
    std::ofstream(fs::path(job.oldFolder) / "notes.spv") << "kept";
    ProgramSetup::Result result = ProgramSetup::Run(*pack, list, job);
    Expect(old == 2 && result.outcome == Outcome::Made && result.taken == 2 && translator.calls == DistinctOf(layout) && result.oldFilesRemoved == 2, "the start takes these over without translating them again, and removes them");
    Expect(fs::exists(fs::path(job.oldFolder) / "notes.spv") && std::distance(fs::directory_iterator(job.oldFolder), fs::directory_iterator()) == 1, "and no other file of that folder");
    fs::remove_all(job.oldFolder);

    // With the pack, a program is there at the first question.
    {
        playing = 0;
        game.wholeReads = 0;
        TranslatedPrograms programs(game.Read(), job.oldFolder, whilePlaying, pack);
        const auto a = programs.Find(first);
        const auto b = programs.Find(shared);
        const auto c = programs.Find(refused);
        const auto d = programs.Find(vertex, NORMAL);
        Expect(a && b && c && d && std::vector<uint32_t>(a->begin(), a->end()) == WordsOf(Layout::Make(Stage::Pixel, 1), NORMAL) && std::vector<uint32_t>(b->begin(), b->end()) == WordsOf(Layout::Make(Stage::Pixel, 1000), NORMAL)
                && c->empty() && std::vector<uint32_t>(d->begin(), d->end()) == WordsOf(Layout::Make(Stage::Vertex, 22), NORMAL),
            "with the pack, a program is given at the first question, and a refused one is said to be none");
        const TranslatedPrograms::Counts counts = programs.GetCounts();
        Expect(counts.fromPack == 4 && !counts.translated && !counts.fromCache && !playing && !game.wholeReads, "nothing is translated while playing, and no file of the game is read");

        // Options the start did not translate: the thread does, as before.
        const std::vector<uint32_t> apart = wait(programs, { "third", 2, Stage::Vertex });
        const auto other = programs.Find(vertex, APART);
        Expect(!other && apart == WordsOf(Layout::Make(Stage::Vertex, 22), NORMAL), "the same program with other options is another one, which the pack does not have");

        for (uint32_t tries = 0; tries < 500 && !programs.Find(vertex, APART); tries++) {
            Sleep(10);
        }

        Expect(programs.GetCounts().translated == 1 && playing == 1, "the thread translates it");
    }

    fs::remove_all(job.oldFolder);
    pack->Close();

    // A module of the pack changes on the disk.
    ProgramPack::Source source;
    pack->Open(job.packFile);
    pack->GetSource(layout.files[0].name, NORMAL.Key(), source);
    pack->Close();
    ChangeByte(job.packFile, 256 + 40);
    translator.calls = 0;
    result = ProgramSetup::Run(*pack, list, job);
    Expect(result.outcome == Outcome::AllThere, "a start does not read the modules: it sees nothing of a damaged one");
    uint32_t damaged = 0;

    {
        playing = 0;
        TranslatedPrograms programs(game.Read(), job.oldFolder, whilePlaying, pack);
        std::vector<std::vector<uint32_t>> all;

        for (const Layout::File& file : layout.files) {
            for (uint32_t entry = 0; entry < file.entries.size(); entry++) {
                if (file.entries[entry] != NO_PROGRAM && file.entries[entry] != 7) {
                    const std::string container = fs::path(file.name).stem().string();
                    damaged += wait(programs, { container, entry, file.stage }) != WordsOf(Layout::Make(file.stage, file.entries[entry]), NORMAL);
                }
            }
        }

        Expect(!damaged && playing == 1 && programs.GetCounts().translated == 1 && pack->DamageNoted(), "the session that meets it translates that program itself, and leaves a note");
    }

    pack->Close();
    translator.calls = 0;
    result = ProgramSetup::Run(*pack, list, job);
    printf("  after the damage: outcome %d, %u dropped, %u taken, %u translated, note %d\n", static_cast<int>(result.outcome), result.dropped, result.taken, translator.calls.load(), pack->DamageNoted());
    Expect(result.outcome == Outcome::Made && result.dropped == 1 && result.taken == 1 && !translator.calls && !pack->DamageNoted() && AllRight(*pack, layout),
        "the next start looks at every module, takes the damaged one away and puts in what that session translated");
    pack->Close();
    result = ProgramSetup::Run(*pack, list, job);
    Expect(result.outcome == Outcome::AllThere && AllRight(*pack, layout), "and the start after it has nothing to do");
    pack->Close();
}

/// A file whose tables are longer than what a start reads first, and what a change deep in them does.
void CheckLongTables() {
    const fs::path folder = Fresh("long");
    Game game;
    Translator translator;
    Layout layout;
    layout.files.push_back({ NameOf(Stage::Pixel, "long"), Stage::Pixel, {} });

    // 24 bytes an entry: more than 64 KiB of table.
    for (uint32_t entry = 0; entry < 4000; entry++) {
        layout.files[0].entries.push_back(entry % 5);
    }

    layout.Fill(game);
    const std::vector<ProgramFile> list = layout.List();
    ProgramSetup::Job job = JobOf(folder, game, translator);
    ProgramPack pack;
    ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == 5, "4000 entries of five programs: five translations");
    pack.Close();
    layout.files[0].entries[3900] = 6;
    layout.Fill(game);
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == 1 && AllRight(pack, layout), "a change in the last entries of a long table is seen, and one program is translated");
    pack.Close();
}

/// This program once more. @return null when it does not start
/// One file of pixel programs with these numbers, as the game of the checks holds it.
void PutFile(Game& game, const std::string& name, const std::vector<uint32_t>& numbers) {
    Layout layout;
    layout.files.push_back({ name, Stage::Pixel, numbers });
    layout.Fill(game);
}

/// Damage of a file is never the last word on its programs, memory that lacks neither, and one program that cannot be kept
/// stops no other.
void CheckRepairs() {
    const fs::path folder = Fresh("repairs");
    Game game;
    Translator translator;
    ProgramSetup::Job job = JobOf(folder, game, translator, 4);
    ProgramPack pack;
    std::vector<uint32_t> words;
    const std::string name = NameOf(Stage::Pixel, "hurt");
    const std::vector<uint32_t> numbers = { 1, 2, 3, 4, 5, 6 };
    Layout layout;
    layout.files.push_back({ name, Stage::Pixel, numbers });
    std::vector<ProgramFile> list = { { name, Stage::Pixel, 11, { NORMAL } } };
    ProgramPack::Source source;

    // Tables that cannot be read.
    game.files[name] = ModernProgramsTest::Noise(9000, 5);
    ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && result.damagedFiles == 1 && result.notes.size() == 1 && !translator.calls && pack.GetSource(name, NORMAL.Key(), source) && source.damaged && !source.complete,
        "a file whose tables cannot be read is kept as damaged, with a line that says why");
    printf("  %s\n", result.notes.empty() ? "" : result.notes[0].c_str());
    pack.Close();
    game.wholeReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && game.wholeReads == 1 && !translator.calls && result.damagedFiles == 1, "it is read again at the next start, and still nothing is kept of it");
    pack.Close();
    // Copied again with the size and the time it had: nothing its lister sees has changed.
    PutFile(game, name, numbers);
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == 6 && !result.damagedFiles && AllRight(pack, layout), "repaired, and seen as before, all its programs are translated");
    pack.Close();

    // A block that does not inflate: the last bytes of the file are those of its last blocks.
    fs::remove(job.packFile);
    translator.calls = 0;
    const Bytes good = game.files[name];
    Bytes& file = game.files[name];

    for (size_t at = file.size() - 40; at < file.size() - 8; at++) {
        file[at] ^= std::byte{ 0xA5 };
    }

    result = ProgramSetup::Run(pack, list, job);
    const uint32_t hurt = result.damagedPrograms;
    uint32_t refusedKeys = 0;
    uint32_t missing = 0;

    for (uint32_t entry = 0; entry < numbers.size(); entry++) {
        refusedKeys += pack.Read(KeyOf(Layout::Make(Stage::Pixel, numbers[entry]), NORMAL), Stage::Pixel, words) == ProgramPack::Found::Refused;
        missing += pack.ReadEntry(name, NORMAL.Key(), entry, Stage::Pixel, words) == ProgramPack::Found::Missing;
    }

    printf("  a block that does not inflate: %u programs could not be read, %u translated; %s\n", hurt, translator.calls.load(), result.notes.empty() ? "" : result.notes[0].c_str());
    Expect(result.outcome == Outcome::Made && result.damagedFiles == 1 && hurt >= 1 && hurt + translator.calls == 6 && missing == hurt && !refusedKeys && !pack.Describe().refused,
        "a block that does not inflate leaves its programs without a record, refuses none, and the others are translated");
    pack.Close();
    translator.calls = 0;
    game.wholeReads = 0;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && game.wholeReads == 1 && !translator.calls && result.damagedPrograms == hurt, "the file is read again at the next start, and its damaged programs still have no record");
    pack.Close();
    file = good;
    list[0].seen = 13;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == hurt && AllRight(pack, layout), "repaired, the programs that were missing are translated, and only they");
    pack.Close();

    // A program that does not match its digest, in a file its lister sees nothing of: looked at again at each start.
    fs::remove(job.packFile);
    translator.calls = 0;
    list[0].seen = 0;
    {
        std::vector<Bytes> programs;
        std::vector<uint32_t> entries;

        for (const uint32_t number : numbers) {
            entries.push_back(static_cast<uint32_t>(programs.size()));
            programs.push_back(Layout::Make(Stage::Pixel, number));
        }

        programs[2][programs[2].size() - 9] ^= std::byte{ 1 };
        // Bytes behind the end a program gives are no damage: files of the game have them.
        programs[4].resize(programs[4].size() + 13, std::byte{ 0x33 });
        file = ModernProgramsTest::MakeContainer(programs, entries);
    }

    result = ProgramSetup::Run(pack, list, job);
    printf("  a wrong digest: %s\n", result.notes.empty() ? "" : result.notes[0].c_str());
    Expect(result.outcome == Outcome::Made && result.damagedPrograms == 1 && translator.calls == 5 && pack.Read(KeyOf(Layout::Make(Stage::Pixel, 3), NORMAL), Stage::Pixel, words) == ProgramPack::Found::Missing
            && pack.ReadEntry(name, NORMAL.Key(), 2, Stage::Pixel, words) == ProgramPack::Found::Missing && !pack.Describe().refused,
        "a program that does not match its digest is not given to the translator, and nothing is kept under the key of the good one");
    pack.Close();
    // Same size, and nothing seen: the repair is found all the same.
    file = good;
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::Made && translator.calls == 6 && AllRight(pack, layout), "repaired, it is translated at the next start");
    pack.Close();
    result = ProgramSetup::Run(pack, list, job);
    Expect(result.outcome == Outcome::AllThere, "after which nothing is left to do");
    pack.Close();

    // Two archives that change their files for each other's.
    const uint64_t before = ProgramSetup::SeenOfPlace("patch-a.mpq", 1000, 77) + ProgramSetup::SeenOfPlace("patch-b.mpq", 2000, 88);
    const uint64_t swapped = ProgramSetup::SeenOfPlace("patch-a.mpq", 2000, 88) + ProgramSetup::SeenOfPlace("patch-b.mpq", 1000, 77);
    const uint64_t turned = ProgramSetup::SeenOfPlace("patch-b.mpq", 2000, 88) + ProgramSetup::SeenOfPlace("patch-a.mpq", 1000, 77);
    Expect(before != swapped && before == turned, "two places that swap their files are seen otherwise, whatever the order they are listed in");

    // The threads: what the processor gives, held back by the memory that is left.
    const uint32_t most = ProgramSetup::PREFERS_ALL_PROCESSORS ? 32 : 16;
    Expect(ProgramSetup::ChooseThreads(16, 32, 64ull << 30) == most && ProgramSetup::ChooseThreads(4, 4, 8ull << 30) == 4 && ProgramSetup::ChooseThreads(1, 1, 8ull << 30) == 1,
        "with memory to spare the threads are those the processor is for");
    Expect(ProgramSetup::ChooseThreads(16, 32, 5 * ProgramSetup::MEMORY_OF_A_THREAD) == 5 && ProgramSetup::ChooseThreads(16, 32, 0) == 1 && ProgramSetup::ChooseThreads(0, 0, 1ull << 30) == 1,
        "with little memory left there are fewer, and one at least");

    // Memory lacks on the threads: what they left is done one at a time.
    fs::remove(job.packFile);
    Layout usual = UsualLayout();
    Game other;
    usual.Fill(other);
    const std::vector<ProgramFile> usualList = usual.List();
    Translator second;
    ProgramSetup::Job lacking = JobOf(folder, other, second, 4);
    const ProgramSetup::Translate translate = lacking.translate;
    std::atomic<uint32_t> thrown = 0;
    std::atomic<bool> always = false;
    const Bytes unlucky = Layout::Make(Stage::Pixel, 12);
    lacking.translate = [&](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* reason) {
        const bool isUnlucky = program.size() == unlucky.size() && !memcmp(program.data(), unlucky.data(), unlucky.size());

        // Once: the threads stop at the first lack, and a second one while the rest is done alone would end the start.
        if (always ? isUnlucky : thrown++ < 1) {
            throw std::bad_alloc();
        }

        return translate(program, options, translation, reason);
    };
    result = ProgramSetup::Run(pack, usualList, lacking);
    Expect(result.outcome == Outcome::Made && result.memoryLacked && result.refused == 1 && AllRight(pack, usual), "a thread that gets no memory ends nothing: its programs are translated after, one at a time, and none is refused for it");
    pack.Close();
    fs::remove(job.packFile);
    always = true;
    result = ProgramSetup::Run(pack, usualList, lacking);
    Expect(result.outcome == Outcome::NoMemory && result.memoryLacked && pack.Read(KeyOf(unlucky, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Missing && pack.Describe().refused <= 1,
        "a program that gets no memory even alone is left without a record");
    pack.Close();
    always = false;
    thrown = 1;
    second.calls = 0;
    result = ProgramSetup::Run(pack, usualList, lacking);
    Expect(result.outcome == Outcome::Made && !result.memoryLacked && second.calls >= 1 && AllRight(pack, usual), "and the next start translates it");
    pack.Close();

    // Reading a file takes memory too.
    fs::remove(job.packFile);
    ProgramSetup::Job unread = JobOf(folder, other, second, 4);
    const ProgramSetup::ReadFile read = unread.read;
    bool failed = false;
    unread.read = [&](const std::string& wanted, size_t most, Bytes& bytes) {
        if (!failed) {
            failed = true;
            throw std::bad_alloc();
        }

        return read(wanted, most, bytes);
    };
    result = ProgramSetup::Run(pack, usualList, unread);
    Expect(result.outcome == Outcome::NoMemory, "a file that gets no memory to be read stops the start");
    pack.Close();
    result = ProgramSetup::Run(pack, usualList, unread);
    Expect(result.outcome == Outcome::Made && AllRight(pack, usual), "and the next one does the work");
    pack.Close();

    // A module too large for the pack: its program is refused, the others are not touched, and the next start has nothing to do.
    fs::remove(job.packFile);
    ProgramSetup::Job large = JobOf(folder, other, second, 4);
    large.translate = [&](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* reason) {
        if (!translate(program, options, translation, reason)) {
            return false;
        }

        if (program.size() == unlucky.size() && !memcmp(program.data(), unlucky.data(), unlucky.size())) {
            translation.spirv.resize(ProgramPack::MOST_WORDS + 1, 7);
        }

        return true;
    };
    result = ProgramSetup::Run(pack, usualList, large);
    std::string reason;
    uint32_t right = 0;
    uint32_t entriesOfAll = 0;

    for (const Layout::File& one : usual.files) {
        for (uint32_t entry = 0; entry < one.entries.size(); entry++) {
            const uint32_t number = one.entries[entry];
            const ProgramPack::Found found = pack.ReadEntry(one.name, NORMAL.Key(), entry, one.stage, words);
            entriesOfAll++;
            right += number == NO_PROGRAM ? found == ProgramPack::Found::Missing
                : number == 7 || (number == 12 && one.stage == Stage::Pixel) ? found == ProgramPack::Found::Refused
                : found == ProgramPack::Found::Words && words == WordsOf(Layout::Make(one.stage, number), NORMAL);
        }
    }

    Expect(result.outcome == Outcome::Made && result.refused == 2 && right == entriesOfAll && pack.Read(KeyOf(unlucky, NORMAL), Stage::Pixel, words, &reason) == ProgramPack::Found::Refused && !reason.empty(),
        "a module larger than the pack keeps is a refusal of its program alone, and the start goes to its end");
    printf("  %s\n", reason.c_str());
    pack.Close();
    second.calls = 0;
    result = ProgramSetup::Run(pack, usualList, large);
    Expect(result.outcome == Outcome::AllThere && !second.calls, "and the next start has nothing to do");
    pack.Close();

    // Cancelled before it began, as by a player who cancelled the work that comes before: the pack is opened and used, no
    // file is opened, nothing is translated.
    std::vector<ProgramFile> seenList = usualList;

    for (size_t at = 0; at < seenList.size(); at++) {
        seenList[at].seen = 40 + at;
    }

    fs::remove(job.packFile);
    ProgramSetup::Job plain = JobOf(folder, other, second, 4);
    result = ProgramSetup::Run(pack, seenList, plain);
    pack.Close();
    usual.files[3].entries = { 20, 21, 23 };
    usual.Fill(other);
    seenList[3].seen = 99;
    other.startReads = 0;
    other.wholeReads = 0;
    second.calls = 0;
    plain.cancelled = [] { return true; };
    uint32_t shown = 0;
    plain.show = [&](const ProgramSetup::Progress&) { shown++; };
    result = ProgramSetup::Run(pack, seenList, plain);
    Expect(pack.IsOpen() && !other.startReads && !other.wholeReads && !second.calls && !shown && pack.ReadEntry(usual.files[0].name, NORMAL.Key(), 0, Stage::Pixel, words) == ProgramPack::Found::Words
            && words == WordsOf(Layout::Make(Stage::Pixel, 1), NORMAL) && pack.ReadEntry(usual.files[3].name, NORMAL.Key(), 2, Stage::Vertex, words) == ProgramPack::Found::Missing,
        "a start that is cancelled before it begins opens the pack and gives what it holds of the files that did not change, opens no file and shows nothing");
    pack.Close();
    plain.cancelled = {};
    plain.show = {};
    result = ProgramSetup::Run(pack, seenList, plain);
    Expect(result.outcome == Outcome::Made && second.calls == 1 && AllRight(pack, usual), "and the next start does what was left");
    pack.Close();

    // A file that cannot be opened for a moment is not forgotten, in a start that has work to do and forgets the files
    // that are gone.
    seenList[1].seen = 77;
    usual.files[0].entries[0] = 61;
    usual.Fill(other);
    seenList[0].seen = 78;
    const ProgramSetup::ReadStart readStart = plain.readStart;
    bool away = true;
    plain.readStart = [&](const std::string& wanted, size_t most, Bytes& bytes, uint64_t& fileBytes) { return !(away && wanted == seenList[1].name) && readStart(wanted, most, bytes, fileBytes); };
    result = ProgramSetup::Run(pack, seenList, plain);
    Expect(result.outcome == Outcome::Made && result.files == seenList.size() - 1 && pack.GetSource(seenList[1].name, NORMAL.Key(), source) && source.complete, "a file its lister saw and that cannot be opened keeps what the pack knows of it");
    pack.Close();
    away = false;
    second.calls = 0;
    result = ProgramSetup::Run(pack, seenList, plain);
    Expect(result.outcome == Outcome::AllThere && !second.calls && AllRight(pack, usual), "and nothing of it is translated again when it is back");
    pack.Close();

    // A folder of programs that comes later, here the one of another stage: its files alone are translated, the totals
    // shown are theirs, and what the pack had stays.
    usual.files.push_back({ NameOf(Stage::Compute, "later"), Stage::Compute, { 2000, 2001, NO_PROGRAM, 2002, 2001 } });
    usual.files.push_back({ NameOf(Stage::Compute, "latest"), Stage::Compute, { 2003, 2004 } });
    usual.Fill(other);
    seenList.push_back({ usual.files[4].name, Stage::Compute, 300, { NORMAL } });
    seenList.push_back({ usual.files[5].name, Stage::Compute, 301, { NORMAL } });
    const uint32_t recordsBefore = pack.Open(job.packFile) == ProgramPack::State::Ready ? pack.Describe().records : 0;
    second.calls = 0;
    other.wholeReads = 0;
    ProgramSetup::Progress last;
    plain.show = [&](const ProgramSetup::Progress& progress) { last = progress; };
    result = ProgramSetup::Run(pack, seenList, plain);
    plain.show = {};
    Expect(result.outcome == Outcome::Made && result.files == 6 && result.filesToDo == 2 && second.calls == 5 && other.wholeReads == 2 && pack.Describe().records == recordsBefore + 5 && AllRight(pack, usual),
        "files of a folder that comes later are translated alone, and what the pack had stays");
    Expect(last.totalFiles == 2 && last.files == 2 && last.totalBytes == other.files[usual.files[4].name].size() + other.files[usual.files[5].name].size() && last.doneBytes == last.totalBytes && last.programs == 5,
        "and what is shown counts these files alone, to their end");
    pack.Close();

    // A translation that never ends: a cancel still ends the start, which leaves its thread behind.
    fs::remove(job.packFile);
    Translator third;
    ProgramSetup::Job stuck = JobOf(Fresh("stuck"), other, third, 4);
    const ProgramSetup::Translate inner = stuck.translate;
    static std::atomic<bool> s_release = false;
    std::atomic<bool> entered = false;
    stuck.translate = [inner, unlucky, &entered](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* why) {
        if (program.size() == unlucky.size() && !memcmp(program.data(), unlucky.data(), unlucky.size())) {
            entered = true;

            while (!s_release) {
                Sleep(10);
            }
        }

        return inner(program, options, translation, why);
    };
    const Clock::time_point start = Clock::now();
    stuck.cancelled = [&] { return entered && std::chrono::duration<double, std::milli>(Clock::now() - start).count() >= 300.0; };
    stuck.stopWaitMs = 400.0;
    ProgramPack stuckPack;
    result = ProgramSetup::Run(stuckPack, usualList, stuck);
    const double took = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    printf("  a translation that never ends: the cancelled start ended after %.0f ms\n", took);
    Expect(result.outcome == Outcome::Stopped && result.abandoned && took < 3000.0, "a cancel ends a start whose translation never ends");
    stuckPack.Close();
    ProgramPack after;
    Expect(after.Open(stuck.packFile) == ProgramPack::State::Ready && after.BeginWrite() && after.Read(KeyOf(unlucky, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Missing,
        "the pack is whole and free after it, without the program that did not end");
    after.EndWrite();
    after.Close();
    // The same when the program that does not end is one that is done alone, after memory lacked.
    Translator fourth;
    ProgramSetup::Job alone = JobOf(Fresh("alone"), other, fourth, 4);
    const ProgramSetup::Translate plainTranslate = alone.translate;
    std::atomic<uint32_t> lacks = 0;
    std::atomic<bool> inside = false;
    alone.translate = [plainTranslate, unlucky, &lacks, &inside](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* why) {
        if (program.size() == unlucky.size() && !memcmp(program.data(), unlucky.data(), unlucky.size())) {
            if (lacks++ == 0) {
                throw std::bad_alloc();
            }

            inside = true;

            while (!s_release) {
                Sleep(10);
            }
        }

        return plainTranslate(program, options, translation, why);
    };
    const Clock::time_point aloneStart = Clock::now();
    alone.cancelled = [&] { return inside && std::chrono::duration<double, std::milli>(Clock::now() - aloneStart).count() >= 300.0; };
    alone.stopWaitMs = 400.0;
    ProgramPack alonePack;
    result = ProgramSetup::Run(alonePack, usualList, alone);
    const double aloneTook = std::chrono::duration<double, std::milli>(Clock::now() - aloneStart).count();
    Expect(inside && result.outcome == Outcome::Stopped && result.abandoned && aloneTook < 3000.0, "a cancel ends a start whose program done alone never ends");
    alonePack.Close();

    // A cancel while the files are opened to be known: no other file is opened.
    Game cold;
    usual.Fill(cold);
    Translator fifth;
    ProgramSetup::Job opening = JobOf(Fresh("opening"), cold, fifth, 4);
    opening.cancelled = [&] { return cold.startReads >= 2; };
    ProgramPack openingPack;
    result = ProgramSetup::Run(openingPack, usualList, opening);
    Expect(cold.startReads == 2 && !cold.wholeReads && !fifth.calls && result.outcome != Outcome::Made, "a cancel while the files are opened to be known stops the opening, and nothing is translated");
    openingPack.Close();

    // The thread comes back long after: it finds the start gone and writes nothing.
    s_release = true;
    Sleep(200);
    Expect(after.Open(stuck.packFile) == ProgramPack::State::Ready && after.Read(KeyOf(unlucky, NORMAL), Stage::Pixel, words) == ProgramPack::Found::Missing, "and a thread that comes back later writes nothing");
    after.Close();
}

HANDLE StartSelf(const char* mode, const fs::path& folder, uint32_t value) {
    char self[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, self, sizeof(self));
    std::string command = "\"" + std::string(self) + "\" " + mode + " \"" + folder.string() + "\" " + std::to_string(value);
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};

    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) {
        return nullptr;
    }

    CloseHandle(process.hThread);
    return process.hProcess;
}

uint32_t WaitFor(HANDLE process, uint32_t milliseconds) {
    DWORD code = 99;

    if (process) {
        WaitForSingleObject(process, milliseconds);
        GetExitCodeProcess(process, &code);
        CloseHandle(process);
    }

    return code;
}

/// A game with many programs, the same in every process.
Layout LargeLayout() {
    Layout layout;

    for (uint32_t file = 0; file < 6; file++) {
        const Stage stage = file % 2 ? Stage::Vertex : Stage::Pixel;
        layout.files.push_back({ NameOf(stage, ("large" + std::to_string(file)).c_str()), stage, {} });

        for (uint32_t entry = 0; entry < 60; entry++) {
            layout.files.back().entries.push_back(100 + file * 100 + entry);
        }
    }

    return layout;
}

/// A client that is ended from outside in the middle of its start, and two that start together.
void CheckEnded() {
    const fs::path folder = Fresh("ended");
    Game game;
    Translator translator;
    const Layout layout = LargeLayout();
    layout.Fill(game);
    const std::vector<ProgramFile> list = layout.List();
    ProgramSetup::Job job = JobOf(folder, game, translator);
    ProgramPack pack;

    // 360 programs of 60 ms on 4 threads: more than five seconds, the index written every two. Ended after three and a half.
    // This client starts one second after it, waits, and takes the work over when the other is gone.
    HANDLE child = StartSelf("-pack-slow", folder, 60);
    bool running = false;
    std::thread ender([&] {
        Sleep(3500);
        running = child && WaitForSingleObject(child, 0) == WAIT_TIMEOUT;

        if (child) {
            TerminateProcess(child, 9);
        }
    });
    Sleep(1000);
    uint32_t waits = 0;
    uint64_t doneWhileWaiting = 0;
    job.show = [&](const ProgramSetup::Progress& progress) {
        waits += progress.waiting;
        doneWhileWaiting = progress.waiting ? std::max(doneWhileWaiting, progress.doneBytes) : doneWhileWaiting;
    };
    ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    ender.join();
    WaitFor(child, 5000);
    job.show = {};
    printf("  waited %.0f ms for the other client, shown %u times, %llu bytes of files done by it meanwhile\n", result.waitedMs, waits, static_cast<unsigned long long>(doneWhileWaiting));
    Expect(result.waitedMs >= 1500.0 && waits >= 2 && doneWhileWaiting > 0, "a client that starts while another makes the pack waits and shows what the other has done");
    printf("  after a start ended from outside: %u known, %u translated, %u left for the end\n", result.known, result.translated, result.suspected);
    Expect(running && result.outcome == Outcome::Made && result.translated >= 1 && result.translated <= 300 && translator.calls == result.translated, "a start that is ended from outside has kept what it did up to the last seconds, and the client that waited goes on from there");
    // None when the end fell while the threads waited for the index to be written.
    Expect(result.suspected <= 4 && result.refused == 0, "the programs it was at are translated last, one at a time, and none is refused");
    Expect(AllRight(pack, layout) && !fs::exists(job.packFile + ".now"), "every entry is right, and nothing is left beside the pack");
    pack.Close();

    // Two clients start together, again and again: each ends with a pack that is right, whoever wrote it.
    uint32_t wrong = 0;
    uint32_t both = 0;

    for (uint32_t round = 0; round < 4; round++) {
        fs::remove(job.packFile);
        HANDLE clients[2] = { StartSelf("-pack-slow", folder, 2), StartSelf("-pack-slow", folder, 2) };
        const uint32_t a = WaitFor(clients[0], 20000);
        const uint32_t b = WaitFor(clients[1], 20000);
        // 0: the pack is whole at its end, made by itself or waited for.
        wrong += !(a == 0 && b == 0);
        both += a == 0 && b == 0;
        translator.calls = 0;
        result = ProgramSetup::Run(pack, list, job);
        wrong += result.outcome != Outcome::AllThere || translator.calls || !AllRight(pack, layout);
        pack.Close();
    }

    printf("  two clients at once, 4 times: %u times both ended with the pack whole\n", both);
    Expect(!wrong, "of two clients that start together one makes the pack and the other waits for it, and the pack is whole");

    // A program that ends the client, each time it is translated.
    fs::remove(job.packFile);
    const uint32_t firstEnd = WaitFor(StartSelf("-pack-die", folder, 0), 20000);
    const bool marked = fs::exists(job.packFile + ".now");
    const uint32_t secondEnd = WaitFor(StartSelf("-pack-die", folder, 0), 20000);
    const uint32_t third = WaitFor(StartSelf("-pack-die", folder, 0), 20000);
    printf("  three starts with a program that ends the client: %u, %u, %u\n", firstEnd, secondEnd, third);
    Expect(firstEnd == 7 && marked && secondEnd == 7 && third == 0, "a program that ends the client ends two starts, and the third goes through");
    translator.calls = 0;
    result = ProgramSetup::Run(pack, list, job);
    std::vector<uint32_t> words;
    Expect(result.outcome == Outcome::AllThere && pack.Describe().refused == 1 && pack.ReadEntry(layout.files[2].name, NORMAL.Key(), 30, Stage::Pixel, words) == ProgramPack::Found::Refused
            && pack.ReadEntry(layout.files[2].name, NORMAL.Key(), 31, Stage::Pixel, words) == ProgramPack::Found::Words && !fs::exists(job.packFile + ".now"),
        "that program is refused from then on, and it alone");
    pack.Close();
}

} // namespace

int RunProgramPackChild(const char* mode, const char* folder, const char* value) {
    // The refused entries of a pack, one a line: file, options, entry, record, reason.
    if (!strcmp(mode, "-pack-refused")) {
        ProgramPack held;

        if (held.Open(folder) != ProgramPack::State::Ready) {
            return 2;
        }

        for (const ProgramPack::Refusal& refusal : held.Refusals()) {
            printf("%s\t%u\t%u\t%u\t%s\n", refusal.file.c_str(), refusal.options, refusal.entry, refusal.record, refusal.reason.c_str());
        }

        return 0;
    }

    Game game;
    Translator translator;
    const Layout layout = LargeLayout();
    layout.Fill(game);
    const std::vector<ProgramFile> list = layout.List();
    ProgramSetup::Job job = JobOf(folder, game, translator);
    translator.slow = static_cast<uint32_t>(atoi(value));
    // A file at a time: each one that is done is seen by a client that waits.
    job.batchBytes = 1;
    ProgramPack pack;
    const Bytes deadly = Layout::Make(Stage::Pixel, 100 + 2 * 100 + 30);

    if (!strcmp(mode, "-pack-die")) {
        job.translate = [&](std::span<const std::byte> program, const TranslateOptions& options, ModernPrograms::Translation& translation, std::string* reason) {
            if (program.size() == deadly.size() && std::equal(program.begin(), program.end(), deadly.begin())) {
                TerminateProcess(GetCurrentProcess(), 7);
            }

            return translator.Get()(program, options, translation, reason);
        };
    }

    const ProgramSetup::Result result = ProgramSetup::Run(pack, list, job);
    return result.outcome == Outcome::Made || result.outcome == Outcome::AllThere ? 0 : 2;
}

void CheckProgramPacks() {
    CheckFile();
    CheckDamage();
    CheckStart();
    CheckStops();
    CheckPlaying();
    CheckLongTables();
    CheckRepairs();
    CheckEnded();
    // A start that left a thread behind keeps its files open.
    std::error_code error;
    fs::remove_all(Work(""), error);
}
