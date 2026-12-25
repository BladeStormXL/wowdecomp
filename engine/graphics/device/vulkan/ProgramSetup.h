#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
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
 * The memory it takes does not grow with the number of programs: some files at a time, Job::batchBytes together unless one
 * alone is larger, and one program a thread.
 *
 * The pack is written every few seconds: a run that is cancelled, or ended from outside, has lost that much at most, and the
 * next one goes on from there. One client makes the pack at a time: a run that finds another one at it waits, showing what
 * the other has done, and takes the work over as soon as the other has ended, however it ended. A program that was being
 * translated when a run ended without a word is translated alone by the next run, after all others; one that ends that
 * run too is refused from then on.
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
    /// What Job::batchBytes is unless it is set.
    static constexpr size_t MOST_BATCH_BYTES = 16u << 20;
    /// What a thread that translates may take at its most: what its translator keeps, a program and its module.
    static constexpr uint64_t MEMORY_OF_A_THREAD = 48ull << 20;
    /// Whether there is a thread for each logical processor or for each core. Measured, both do the whole work in the same
    /// time: one for each core takes less memory and leaves the computer free for other work.
    static constexpr bool PREFERS_ALL_PROCESSORS = false;
    /// How many remarks on damaged files a run keeps in full.
    static constexpr size_t MOST_NOTES = 16;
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
        /// Another client makes the pack and this one waits for it: the bytes and the files are those the other has done, as
        /// its last writing of the index tells them, and the programs are not counted.
        bool waiting = false;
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
        /// Once cancelled, how long the threads have to come back from the program they translate. After that the run ends
        /// without them: they are left where they are, with all they use, and write nothing more.
        double stopWaitMs = 5000.0;
        /// Files are read together until the next one would bring them over this; a batch that is done is what a client
        /// that waits for this one sees of the work.
        size_t batchBytes = MOST_BATCH_BYTES;
        /// Called by any thread, one at a time; may be empty. The first call comes before any file is read whole; when files
        /// the pack does not know have to be opened to be known, it comes before that, without totals yet.
        std::function<void(const Progress&)> show;
    };

    enum class Outcome {
        /// None of the files is there: the pack was not opened.
        NoFiles,
        /// The pack held everything: nothing was read but the first bytes of the files.
        AllThere,
        Made,
        /// Cancelled, while it worked or while it waited for another client: what was done is in the pack.
        Stopped,
        /// The disk refused a write, or the file of the pack cannot be written at all: what was written before is in the pack.
        NoDisk,
        /// Memory lacked, even for one program at a time: what was done is in the pack, and nothing is said of the programs
        /// that are not, which the next run translates.
        NoMemory,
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
        /**
         * Files whose tables, or some of whose programs, could not be read as they should (a block that does not inflate, a
         * program that does not match its digest), and those programs. Nothing is kept of them: the file is looked at again
         * at each start.
         */
        uint32_t damagedFiles = 0;
        uint32_t damagedPrograms = 0;
        /// What was wrong with the first of them, one line each.
        std::vector<std::string> notes;
        /// Memory lacked at some time; what it left was tried again one program at a time.
        bool memoryLacked = false;
        /// A thread did not come back from a translation after the cancel: it was left behind.
        bool abandoned = false;
        bool compacted = false;
        uint32_t threads = 0;
        /// Milliseconds this run waited for another client that was making the pack.
        double waitedMs = 0.0;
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
     * How many threads translate: as many as the processor does the work soonest with, and no more than the memory the
     * system has left to give lets them all work at once, so that a computer with little memory is not made to swap.
     *
     * @param cores  the cores this process may use
     * @param processors  the logical processors this process may use
     * @param freeMemory  the bytes of memory the system can give now
     * @return 1 at least
     */
    static uint32_t ChooseThreads(uint32_t cores, uint32_t processors, uint64_t freeMemory);

    /**
     * What a place that holds a file of programs says of it without the file being opened. The sum over the places of a name
     * is ProgramFile::seen: it changes when a place is added or taken away, when a size or a time of writing changes, and
     * when two places change theirs for each other's.
     *
     * @param place  the folder or the archive
     */
    static uint64_t SeenOfPlace(std::string_view place, uint64_t bytes, uint64_t written);

    /**
     * Removes from the old folder the files whose translation the pack holds, then the folder when nothing is left in it.
     * Only files named as TranslatedPrograms names them are looked at.
     *
     * @return how many were removed
     */
    static uint32_t RemoveOldFiles(const ProgramPack& pack, const std::string& oldFolder);
};

} // namespace GxVk
