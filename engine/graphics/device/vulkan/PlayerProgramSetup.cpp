#include "engine/graphics/device/vulkan/PlayerProgramSetup.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <windows.h>
#include <psapi.h>
#include <ankerl/unordered_dense.h>
#include "engine/base/Processor.h"
#include "engine/blizzard-core/files/File.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/MPQGlobals.h"
#include "engine/blizzard-core/mpq/SFileArchives.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/vulkan/GameFile.h"
#include "engine/platform/OsFile.h"

namespace GxVk {

using ModernPrograms::Stage;
using Clock = std::chrono::steady_clock;

const char* const PLAYER_PROGRAM_FOLDER = "Cache\\Vulkan\\Programs";

namespace {

const char* const PACK_FOLDER = "Cache\\Vulkan";
const char* const PACK_FILE = "Cache\\Vulkan\\Programs.pack";

/** A folder of the game whose files are programs of one stage. */
struct ProgramFolder {
    Stage stage;
    std::string_view path;
};

constexpr ProgramFolder FOLDERS[] = {
    { Stage::Vertex, "shaders\\vertex\\dx_6_0\\" },
    { Stage::Pixel, "shaders\\pixel\\dx_6_0\\" },
    { Stage::Compute, "shaders\\compute\\dx_6_0\\" },
    { Stage::Geometry, "shaders\\geometry\\dx_6_0\\" },
};

/// The memory of the process: what it has now, and the most it had.
PROCESS_MEMORY_COUNTERS MemoryNow() {
    PROCESS_MEMORY_COUNTERS memory = {};
    memory.cb = sizeof(memory);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    return memory;
}

double MsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::string Lower(std::string_view name) {
    return ProgramPack::SourceName(name);
}

/// The folder a name of the game is in, when it is the name of a file of programs.
const ProgramFolder* FolderOf(std::string_view lowerName) {
    for (const ProgramFolder& folder : FOLDERS) {
        if (lowerName.size() > folder.path.size() + 4 && lowerName.starts_with(folder.path) && lowerName.ends_with(".bls") && lowerName.find('\\', folder.path.size()) == std::string_view::npos) {
            return &folder;
        }
    }

    return nullptr;
}

/**
 * Every set of options the programs of a file are translated with: what the list of the library says of the file with the
 * choices of this client, which for a file the library does not name is these choices alone. No file is left out.
 */
std::vector<ModernPrograms::TranslateOptions> OptionsOf(std::string_view lowerName, const ProgramFolder& folder) {
    // As the library names a file: no folder, no extension.
    const std::string_view container = lowerName.substr(folder.path.size(), lowerName.size() - folder.path.size() - 4);
    std::array<ModernPrograms::TranslateOptions, ModernPrograms::MAX_OPTIONS_OF_A_CONTAINER> options;
    const uint32_t count = ModernPrograms::ListOptions(TranslatedPrograms::CHOICES, container, folder.stage, options);
    return { options.begin(), options.begin() + count };
}

/** A file of programs by its name, with what every place that holds the name says of it without the file being opened. */
struct NameSeen {
    Stage stage = Stage::Unknown;
    /// The sum of what the places say, each place hashed with its numbers: a place more, a place less, another size or time
    /// of writing, or two places that change theirs for each other's, changes it.
    uint64_t seen = 0;
    /// False for a name no place showed: only a start before knew it.
    bool shown = false;
};

/** The names of the files of programs, in lower case, each once. */
using Names = std::map<std::string, NameSeen>;


void AddName(Names& names, const std::string& name, Stage stage, uint64_t seen) {
    NameSeen& one = names[name];
    one.stage = stage;
    one.seen += seen;
    one.shown = true;
}

/// The files of programs of a folder of the disk that holds the folders of the game.
void ListFolder(const std::string& root, Names& names) {
    for (const ProgramFolder& folder : FOLDERS) {
        WIN32_FIND_DATAA found = {};
        const HANDLE search = FindFirstFileA((root + std::string(folder.path) + "*.bls").c_str(), &found);

        if (search == INVALID_HANDLE_VALUE) {
            continue;
        }

        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                const uint64_t bytes = static_cast<uint64_t>(found.nFileSizeHigh) << 32 | found.nFileSizeLow;
                const uint64_t written = static_cast<uint64_t>(found.ftLastWriteTime.dwHighDateTime) << 32 | found.ftLastWriteTime.dwLowDateTime;
                AddName(names, Lower(std::string(folder.path) + found.cFileName), folder.stage, ProgramSetup::SeenOfPlace(root, bytes, written));
            }
        } while (FindNextFileA(search, &found));

        FindClose(search);
    }
}

/** What the pack keeps of an archive: what tells it from another, and the files of programs its list of names has. */
struct ArchiveSeen {
    std::string name;
    int64_t bytes = 0;
    uint64_t written = 0;
    /// False for an archive without a list of names.
    bool listed = false;
    std::vector<std::string> programs;

    bool IsSame(const ArchiveSeen& other) const { return this->name == other.name && this->bytes == other.bytes && this->written == other.written; }
};

constexpr uint32_t NOTE_MAGIC = 0x32435241;
/// The fewest bytes an archive, and a name, take in the note.
constexpr size_t NOTE_ARCHIVE_BYTES = sizeof(uint32_t) + sizeof(int64_t) + sizeof(uint64_t) + 2 * sizeof(uint32_t);
constexpr size_t NOTE_NAME_BYTES = sizeof(uint32_t);

void Put(std::vector<std::byte>& note, const void* data, size_t bytes) {
    const size_t at = note.size();
    note.resize(at + bytes);
    memcpy(note.data() + at, data, bytes);
}

void PutText(std::vector<std::byte>& note, const std::string& text) {
    const uint32_t size = static_cast<uint32_t>(text.size());
    Put(note, &size, sizeof(size));
    Put(note, text.data(), text.size());
}

std::vector<std::byte> WriteNote(const std::vector<ArchiveSeen>& archives) {
    std::vector<std::byte> note;
    const uint32_t head[2] = { NOTE_MAGIC, static_cast<uint32_t>(archives.size()) };
    Put(note, head, sizeof(head));

    for (const ArchiveSeen& archive : archives) {
        const uint32_t counts[2] = { archive.listed ? 1u : 0u, static_cast<uint32_t>(archive.programs.size()) };
        PutText(note, archive.name);
        Put(note, &archive.bytes, sizeof(archive.bytes));
        Put(note, &archive.written, sizeof(archive.written));
        Put(note, counts, sizeof(counts));

        for (const std::string& program : archive.programs) {
            PutText(note, program);
        }
    }

    return note;
}

/// @return nothing for a note that is not whole: every archive is then listed again
std::vector<ArchiveSeen> ReadNote(const std::vector<std::byte>& bytes) {
    std::span<const std::byte> note = bytes;
    const auto take = [&note](void* data, size_t size) {
        if (size > note.size()) {
            return false;
        }

        memcpy(data, note.data(), size);
        note = note.subspan(size);
        return true;
    };
    const auto takeText = [&](std::string& text) {
        uint32_t size = 0;

        if (!take(&size, sizeof(size)) || size > note.size()) {
            return false;
        }

        text.resize(size);
        return take(text.data(), size);
    };
    uint32_t head[2] = {};
    std::vector<ArchiveSeen> archives;

    if (!take(head, sizeof(head)) || head[0] != NOTE_MAGIC || head[1] > note.size() / NOTE_ARCHIVE_BYTES) {
        return {};
    }

    archives.resize(head[1]);

    for (ArchiveSeen& archive : archives) {
        uint32_t counts[2] = {};

        if (!takeText(archive.name) || !take(&archive.bytes, sizeof(archive.bytes)) || !take(&archive.written, sizeof(archive.written)) || !take(counts, sizeof(counts)) || counts[1] > note.size() / NOTE_NAME_BYTES) {
            return {};
        }

        archive.listed = counts[0] != 0;
        archive.programs.resize(counts[1]);

        for (std::string& program : archive.programs) {
            if (!takeText(program)) {
                return {};
            }
        }
    }

    return archives;
}

int32_t AddProgramName(const char* fileName, void* param) {
    // Most names of an archive are no programs: they are told by their first letters, before any memory is taken.
    if (_strnicmp(fileName, "shaders", 7) != 0 || (fileName[7] != '\\' && fileName[7] != '/')) {
        return 1;
    }

    const std::string name = Lower(fileName);

    if (FolderOf(name)) {
        static_cast<std::vector<std::string>*>(param)->push_back(name);
    }

    return 1;
}

/** While it lives, a read of this thread that fails says so and no more: a damaged archive does not end the client. */
class QuietReads {
    public:
    QuietReads() { SFile::SetReadFatal(false); }
    ~QuietReads() { SFile::SetReadFatal(true); }
    QuietReads(const QuietReads&) = delete;
    QuietReads& operator=(const QuietReads&) = delete;
};

/// The names of the files the library knows, in lower case, each once, in order.
const std::vector<std::string>& KnownNames() {
    static const std::vector<std::string> s_names = [] {
        std::vector<std::string> names;

        for (const ModernPrograms::ContainerUse& use : ModernPrograms::ListContainers(TranslatedPrograms::CHOICES)) {
            std::string name = Lower(TranslatedPrograms::FileName(use.container, use.stage));

            if (FolderOf(name)) {
                names.push_back(std::move(name));
            }
        }

        std::sort(names.begin(), names.end());
        names.erase(std::unique(names.begin(), names.end()), names.end());
        return names;
    }();
    return s_names;
}

/**
 * The files of programs of an archive: those its list of names has, and those of the names the library knows that the
 * archive holds, since a list may be missing or may lack names.
 *
 * @return false for an archive without a list of names that can be read
 */
bool ListArchive(System_SFile::ARCHIVEREC* record, std::vector<std::string>& programs) {
    const QuietReads quiet;
    SArchive archive = { SARCHIVE_MPQ, record };
    const bool listed = SFile::List(&archive, AddProgramName, &programs) != 0;
    std::sort(programs.begin(), programs.end());
    programs.erase(std::unique(programs.begin(), programs.end()), programs.end());
    const size_t fromList = programs.size();

    for (const std::string& name : KnownNames()) {
        SFileImpl* file = nullptr;

        if (!std::binary_search(programs.begin(), programs.begin() + fromList, name) && SFile::OpenEx(&archive, name.c_str(), 0, &file)) {
            SFileCloseFile(file);
            programs.push_back(name);
        }
    }

    return listed;
}

/** What the listing of the files of programs found. */
struct Listed {
    Names names;
    uint32_t archivesRead = 0;
    uint32_t archivesWithoutList = 0;
    /// What the archives without a list of names say of themselves, together: such an archive may hold, of the files the
    /// library does not know, any.
    uint64_t unlisted = 0;
    bool noteChanged = false;
};

/**
 * The files of programs the game can open: loose in its folders, in the folders opened as archives, and in the archives.
 * An archive is asked for its list of names, and for each name the library knows, when the pack does not know the archive
 * as it is now.
 */
Listed ListProgramFiles(ProgramPack& pack) {
    Listed listed;
    char base[260] = {};
    SFile::GetBasePath(base, sizeof(base));
    ListFolder(base, listed.names);
    ListFolder(std::string(base) + System_SFile2::s_dataPath, listed.names);

    if (System_SFile2::s_dataPath2[0]) {
        ListFolder(System_SFile2::s_dataPath2, listed.names);
    }

    std::vector<System_SFile::ARCHIVEREC*> archives;

    {
        Blizzard::Lock::ScopedMutex lock(System_MPQGlobals::GetArchiveLock()->m_mutex);
        const System_MPQGlobals::ArchiveList* list = System_MPQGlobals::GetArchiveList();
        archives.assign(list->begin(), list->end());
    }

    const std::vector<ArchiveSeen> before = ReadNote(pack.GetNote());
    std::vector<ArchiveSeen> now;

    for (System_SFile::ARCHIVEREC* record : archives) {
        if (!record->directPath.empty()) {
            std::string root = record->directPath;

            if (!Blizzard::File::GetRootChars(root.c_str())) {
                char absolute[260] = {};
                System_SFile::ConvertRelativePathName(record->directPath.c_str(), absolute);
                root = absolute;
            }

            if (!root.empty() && root.back() != '\\' && root.back() != '/') {
                root += '\\';
            }

            ListFolder(root, listed.names);
            continue;
        }

        ArchiveSeen seen;
        seen.name = record->name;
        seen.bytes = record->archiveEnd;
        WIN32_FILE_ATTRIBUTE_DATA data = {};

        if (GetFileAttributesExA(record->name, GetFileExInfoStandard, &data) || GetFileAttributesExA((std::string(base) + record->name).c_str(), GetFileExInfoStandard, &data)) {
            seen.written = static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime;
        }

        // An archive may be opened again as a view of a part of itself: the same name twice.
        if (std::any_of(now.begin(), now.end(), [&](const ArchiveSeen& other) { return other.IsSame(seen); })) {
            continue;
        }

        const auto known = std::find_if(before.begin(), before.end(), [&](const ArchiveSeen& other) { return other.IsSame(seen); });

        if (known != before.end()) {
            seen = *known;
        } else {
            seen.listed = ListArchive(record, seen.programs);
            listed.archivesRead++;
            listed.noteChanged = true;
        }

        listed.archivesWithoutList += !seen.listed;
        const uint64_t hash = ProgramSetup::SeenOfPlace(seen.name, static_cast<uint64_t>(seen.bytes), seen.written);
        // An archive without a list of names may hold files nothing names here.
        listed.unlisted += seen.listed ? 0 : hash;

        for (const std::string& program : seen.programs) {
            if (const ProgramFolder* const folder = FolderOf(program)) {
                AddName(listed.names, program, folder->stage, hash);
            }
        }

        now.push_back(std::move(seen));
    }

    listed.noteChanged |= now.size() != before.size();

    if (listed.noteChanged) {
        pack.SetNote(WriteNote(now));
    }

    return listed;
}

/// Why programs were refused: a line for each reason, with how many programs and entries have it and one of them.
void LogRefusals(const ProgramPack& pack) {
    struct Reason {
        std::vector<uint32_t> records;
        uint32_t entries = 0;
        const ProgramPack::Refusal* first = nullptr;
    };

    const std::vector<ProgramPack::Refusal> refusals = pack.Refusals();
    std::map<std::string, Reason> reasons;

    for (const ProgramPack::Refusal& refusal : refusals) {
        Reason& reason = reasons[refusal.reason];
        reason.entries++;
        reason.first = reason.first ? reason.first : &refusal;

        if (std::find(reason.records.begin(), reason.records.end(), refusal.record) == reason.records.end()) {
            reason.records.push_back(refusal.record);
        }
    }

    for (const auto& [text, reason] : reasons) {
        CGxDevice::Log("Program pack: %u programs refused in %u entries, as entry %u of %s: %s", static_cast<uint32_t>(reason.records.size()), reason.entries, reason.first->entry, reason.first->file.c_str(), text.c_str());
    }
}

} // namespace


std::shared_ptr<ProgramPack> GetPlayerProgramPack() {
    static const std::shared_ptr<ProgramPack> s_pack = std::make_shared<ProgramPack>();
    return s_pack;
}

ProgramSetup::Result PreparePlayerPrograms(const std::function<bool()>& cancelled, const std::function<void(const ProgramSetup::Progress&)>& show) {
    const Clock::time_point start = Clock::now();
    const PROCESS_MEMORY_COUNTERS memoryBefore = MemoryNow();
    ProgramPack& pack = *GetPlayerProgramPack();
    pack.Open(PACK_FILE);
    Listed listed = ListProgramFiles(pack);

    // An archive without a list of names says nothing of its files: those a start before knew are asked for again.
    for (const std::string& name : pack.SourceFiles()) {
        if (const ProgramFolder* const folder = FolderOf(name); folder && !listed.names.contains(name)) {
            listed.names[name].stage = folder->stage;
        }
    }

    const double listMs = MsSince(start);
    std::vector<ProgramFile> files;
    files.reserve(listed.names.size());

    for (const auto& [name, one] : listed.names) {
        // A name no place showed is opened to be known: it says nothing without that.
        const uint64_t seen = one.shown ? std::max<uint64_t>(one.seen + listed.unlisted, 1) : 0;

        if (const ProgramFolder* const folder = FolderOf(name)) {
            files.push_back({ name, one.stage, seen, OptionsOf(name, *folder) });
        }
    }

    ProgramSetup::Job job;
    job.packFile = PACK_FILE;
    job.oldFolder = PLAYER_PROGRAM_FOLDER;
    // The thread that asks waits for them, while the window answers on its own.
    const Processor::Layout layout = Processor::GetLayout();
    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof(memory);
    GlobalMemoryStatusEx(&memory);
    job.threads = ProgramSetup::ChooseThreads(static_cast<uint32_t>(layout.cores.size()), layout.processors, std::min(memory.ullAvailPhys, memory.ullAvailPageFile));

    // Debug feature: the environment variable WOW_VK_SETUP_THREADS gives the number of threads, to measure with.
    if (const char* const asked = getenv("WOW_VK_SETUP_THREADS"); asked && atoi(asked) > 0) {
        job.threads = static_cast<uint32_t>(atoi(asked));
    }
    job.read = ReadGameFile;
    job.readStart = ReadGameFileStart;
    job.cancelled = cancelled;
    job.show = show;

    if (!files.empty() || listed.noteChanged) {
        OsCreateDirectory(PACK_FOLDER, 1);
    }

    const ProgramSetup::Result result = ProgramSetup::Run(pack, files, job);

    // What was learnt of the archives is kept even when no program was translated: their lists are not read again.
    if (listed.noteChanged && (result.outcome == ProgramSetup::Outcome::NoFiles || result.outcome == ProgramSetup::Outcome::AllThere) && pack.BeginWrite()) {
        pack.EndWrite();
    }

    const double megabytes = static_cast<double>(result.contents.bytes) / 1048576.0;

    if (result.waitedMs > 0.0) {
        CGxDevice::Log("Program pack: another client was making it, waited %.0f ms for it", result.waitedMs);
    }

    for (const std::string& note : result.notes) {
        CGxDevice::Log("Program pack: damaged: %s", note.c_str());
    }

    if (result.damagedFiles) {
        CGxDevice::Log("Program pack: %u files are damaged (%u programs could not be read): nothing is kept of them, they are read again when they change", result.damagedFiles, result.damagedPrograms);
    }

    if (result.memoryLacked) {
        CGxDevice::Log("Program pack: memory lacked while the programs were translated%s", result.outcome == ProgramSetup::Outcome::NoMemory ? ": the rest is left for the next start" : ", the rest was done one at a time");
    }

    if (result.abandoned) {
        CGxDevice::Log("Program pack: a translation did not end after the work was stopped, its thread is left behind");
    }

    switch (result.outcome) {
        case ProgramSetup::Outcome::NoFiles:
            break;
        case ProgramSetup::Outcome::AllThere:
            CGxDevice::Log("Program pack: %u files, %u modules, %.1f MB, checked in %.2f ms (names %.2f)", result.files, result.contents.records, megabytes, listMs + result.wholeMs, listMs);
            break;
        default:
            CGxDevice::Log("Program pack: %u of %u files had programs to look at, %u programs: %u translated, %u known, %u taken from the old files, %u refused, %u left%s", result.filesToDo, result.files, result.programs,
                result.translated, result.known, result.taken, result.refused, result.suspected,
                result.outcome == ProgramSetup::Outcome::Stopped ? ", stopped by the player" : result.outcome == ProgramSetup::Outcome::NoDisk ? ", the pack cannot be written" : result.outcome == ProgramSetup::Outcome::NoMemory ? ", memory lacked" : "");
            CGxDevice::Log("Program pack: made in %.0f ms on %u threads: names %.0f, check %.0f; by all threads: files %.0f, inflating %.0f, translation %.0f, deflating %.0f, writing %.0f", listMs + result.wholeMs,
                result.threads, listMs, result.checkMs, result.readMs, result.inflateMs, result.translateMs, result.deflateMs, result.writeMs);
            CGxDevice::Log("Program pack: %u modules, %u refused, %.1f MB of which %.1f in use%s%s", result.contents.records, result.contents.refused, megabytes,
                static_cast<double>(result.contents.usedBytes) / 1048576.0, result.compacted ? ", written again without the rest" : "", result.dropped ? ", damaged modules taken away" : "");
            LogRefusals(pack);
            CGxDevice::Log("Program pack: the client held %.1f MB before, %.1f MB at most while it was made", static_cast<double>(memoryBefore.WorkingSetSize) / 1048576.0,
                static_cast<double>(MemoryNow().PeakWorkingSetSize) / 1048576.0);
            break;
    }

    if (listed.archivesRead) {
        CGxDevice::Log("Program pack: %u archives asked for their programs; %u archives have no list of names, their programs are found by the names the client knows and by those other places give", listed.archivesRead, listed.archivesWithoutList);
    }

    if (result.oldFilesRemoved) {
        CGxDevice::Log("Program pack: %u files of %s removed, the pack holds them", result.oldFilesRemoved, PLAYER_PROGRAM_FOLDER);
    }

    return result;
}

void ClosePlayerPrograms() {
    GetPlayerProgramPack()->Close();
}

void LogPlayerPrograms(const TranslatedPrograms::Counts& counts) {
    if (counts.fromPack || counts.translated || counts.fromCache || counts.refused) {
        CGxDevice::Log("Player programs: %u from the pack, %u translated while playing, %u from the files of a former session, %u without a translation", counts.fromPack, counts.translated,
            counts.fromCache, counts.refused);
    }

    if (counts.packMilliseconds > 0.0) {
        CGxDevice::Log("Player programs: read from the pack by the thread that draws in %.1f ms, the longest read %.2f ms", counts.packMilliseconds, counts.longestPackMilliseconds);
    }
}

} // namespace GxVk
