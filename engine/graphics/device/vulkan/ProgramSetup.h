#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>
#include "engine/graphics/device/modern-programs/Translate.h"
#include "engine/graphics/device/vulkan/ProgramPack.h"

namespace GxVk {

/** A file of programs of the game, and the sets of options each of its programs is translated with. */
struct ProgramFile {
    /// As the game names it: "Shaders\Pixel\dx_6_0\terrain.bls".
    std::string name;
    /// The one its folder is for: a file of programs of another stage is left alone.
    ModernPrograms::Stage stage = ModernPrograms::Stage::Unknown;
    /**
     * What the one who lists the files knows of this one without opening it, and that changes when the file does: the size
     * and the time of writing of every place that holds the name. 0 for nothing. A file the pack has with the same value is
     * not opened at all.
     */
    uint64_t seen = 0;
    std::vector<ModernPrograms::TranslateOptions> options;
};

/**
 * Translates, before the game starts, every program of the files the player has that the pack does not hold yet, on several
 * threads, and writes them to the pack as they come. It knows neither the device nor the archives of the game: it is given
 * the names of the files and the way to read them.
 *
 * A file is known by its size and by its tables, which name each program it holds: a changed, added or removed program
 * changes them, and they are the first bytes of the file. A file whose lister saw what the pack wrote down of it
 * (ProgramFile::seen) is not even opened: a start that finds every file so reads the index of the pack and nothing else.
 * The programs of a changed file that the pack has under the same key are not translated again.
 *
 * The memory it takes does not grow with the number of programs: some files at a time, MOST_FILE_BYTES together unless one
 * alone is larger, and one program a thread.
 *
 * The pack is written every few seconds: a run that is cancelled, or ended from outside, has lost that much at most, and the
 * next one goes on from there. A program that was being translated when a run ended without a word is translated alone by
 * the next run, after all others; one that ends that run too is refused from then on.
 */
class ProgramSetup {
    public:
    /// Reads a whole file of the game unless it is larger than `most` bytes. From one thread. False without the bytes.
    using ReadFile = std::function<bool(const std::string& name, size_t most, std::vector<std::byte>& bytes)>;
    /// Reads the first `most` bytes of a file of the game, or all of a shorter one, and tells its size. False when there is none.
    using ReadStart = std::function<bool(const std::string& name, size_t most, std::vector<std::byte>& bytes, uint64_t& fileBytes)>;
    using Translate = std::function<bool(std::span<const std::byte> program, const ModernPrograms::TranslateOptions& options, ModernPrograms::Translation& translation, std::string* reason)>;

    /// A larger file is not read.
    static constexpr size_t MOST_FILE_BYTES = 64u << 20;
    /// The files read together hold no more, unless one alone does.
    static constexpr size_t MOST_BATCH_BYTES = 16u << 20;
    /// How much work a run that is ended from outside may lose.
    static constexpr double CHECKPOINT_SECONDS = 2.0;

    struct Progress {
        /// Of the files to do: the bytes whose programs are done, and all of them.
        uint64_t doneBytes = 0;
        uint64_t totalBytes = 0;
        uint32_t programs = 0;
        /// The files begun, and all those to do.
        uint32_t files = 0;
        uint32_t totalFiles = 0;
    };

    struct Job {
        std::string packFile;
        /// Where a thread kept its translations while the game was played (TranslatedPrograms): what the pack takes over is
        /// read from there once, then removed. Empty: none.
        std::string oldFolder;
        uint32_t threads = 1;
        ReadFile read;
        ReadStart readStart;
        /// Empty: ModernPrograms::Translate.
        Translate translate;
        /// Asked by every thread between programs; may be empty.
        std::function<bool()> cancelled;
        /// Called by any thread, one at a time; may be empty. The first call comes before any file is read whole.
        std::function<void(const Progress&)> show;
    };

    enum class Outcome {
        /// None of the files is there: the pack was not opened.
        NoFiles,
        /// The pack held everything: nothing was read but the first bytes of the files.
        AllThere,
        Made,
        /// Cancelled: what was done is in the pack.
        Stopped,
        /// Another client writes the pack: this one goes on with what the pack had.
        Busy,
        /// The disk refused a write: what was written before is in the pack.
        NoDisk,
    };

    struct Result {
        Outcome outcome = Outcome::NoFiles;
        /// The files that are there, and those whose programs had to be looked at.
        uint32_t files = 0;
        uint32_t filesToDo = 0;
        /// The different programs of the files to do, each counted once for each set of options.
        uint32_t programs = 0;
        uint32_t translated = 0;
        /// The pack had them under the same key.
        uint32_t known = 0;
        /// Taken from the old folder.
        uint32_t taken = 0;
        uint32_t refused = 0;
        /// Left for a later run: another one ended while it translated them.
        uint32_t suspected = 0;
        /// Modules of the pack that were found damaged and taken away.
        uint32_t dropped = 0;
        uint32_t oldFilesRemoved = 0;
        bool compacted = false;
        uint32_t threads = 0;
        /// Milliseconds: until it was known what there is to do; then all of the run.
        double checkMs = 0.0;
        double wholeMs = 0.0;
        /// By all threads together.
        double readMs = 0.0;
        double inflateMs = 0.0;
        double translateMs = 0.0;
        double deflateMs = 0.0;
        /// Writing the modules, the wait of the threads for one another included.
        double writeMs = 0.0;
        ProgramPack::Contents contents;
    };

    /**
     * @param pack  closed, or open on job.packFile; left open unless the outcome is NoFiles
     */
    static Result Run(ProgramPack& pack, std::span<const ProgramFile> files, const Job& job);

    /// What tells a file of the game from another of the same name. False when there is no such file.
    static bool StampOf(const ReadStart& readStart, const std::string& name, ProgramPack::Stamp& stamp);

    /**
     * Removes from the old folder the files whose translation the pack holds, then the folder when nothing is left in it.
     * Only files named as TranslatedPrograms names them are looked at.
     *
     * @return how many were removed
     */
    static uint32_t RemoveOldFiles(const ProgramPack& pack, const std::string& oldFolder);
};

} // namespace GxVk
