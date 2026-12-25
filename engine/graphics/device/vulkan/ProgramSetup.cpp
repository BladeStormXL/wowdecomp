#include "engine/graphics/device/vulkan/ProgramSetup.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <windows.h>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/modern-programs/Bytes.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

using ModernPrograms::Stage;
using ModernPrograms::TranslateOptions;
using ModernPrograms::TranslationKey;
using Clock = std::chrono::steady_clock;

namespace {

double MsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

/// What is read of a file before its tables are known to be longer.
constexpr size_t FIRST_BYTES = 64u << 10;
/// While another client makes the pack: how often it is asked whether the file is free, and how often its index is read.
constexpr uint32_t WAIT_STEP_MS = 50;
constexpr double WAIT_LOOK_MS = 500.0;
/// With less memory left to give, the system counts as short of it.
constexpr uint64_t SHORT_MEMORY_BYTES = 512ull << 20;

/** Some threads that do the items of a list while the thread that asks waits for them, and that wait for the next list. */
class Crew {
    public:
    /// @param atEnd  called by each thread as its last act; may be empty
    Crew(uint32_t threads, std::function<void()> atEnd) : m_atEnd(std::move(atEnd)) {
        for (uint32_t number = 0; number < std::max(threads, 1u); number++) {
            try {
                this->m_threads.emplace_back([this, number] { this->Work(number); });
            } catch (const std::system_error&) {
                // The system has no more: those that started do the work, or the thread that asks when none did.
                break;
            }
        }
    }

    ~Crew() {
        {
            const std::lock_guard lock(this->m_lock);
            this->m_end = true;
        }

        this->m_wake.notify_all();

        for (std::thread& thread : this->m_threads) {
            if (this->m_abandoned) {
                thread.detach();
            } else {
                thread.join();
            }
        }
    }

    Crew(const Crew&) = delete;
    Crew& operator=(const Crew&) = delete;

    uint32_t Size() const { return std::max(static_cast<uint32_t>(this->m_threads.size()), 1u); }

    /**
     * Calls `item(index, thread)` for each index below `count`, and returns when all are done. An item must not throw.
     *
     * @param stop  asked while it waits; may be empty
     * @param stopWaitMs  once `stop` says yes, how long the threads have to come back from the item they are in
     * @return false when a thread did not come back in that time: the crew is left behind, with all its threads, and must
     *     neither be used nor destroyed any more, nor anything an item reads or writes
     */
    bool Do(size_t count, std::function<void(size_t index, uint32_t thread)> item, const std::function<bool()>& stop, double stopWaitMs) {
        {
            const std::lock_guard lock(this->m_lock);
            this->m_item = std::move(item);
            this->m_count = count;
            this->m_next = 0;
            this->m_busy = static_cast<uint32_t>(this->m_threads.size());
            this->m_round++;
        }

        if (this->m_threads.empty()) {
            this->Take(0);
            return true;
        }

        this->m_wake.notify_all();
        std::unique_lock lock(this->m_lock);
        std::optional<Clock::time_point> asked;

        while (!this->m_done.wait_for(lock, std::chrono::milliseconds(100), [this] { return this->m_busy == 0; })) {
            lock.unlock();
            const bool stopping = stop && stop();
            lock.lock();

            if (stopping && !asked) {
                asked = Clock::now();
            }

            if (asked && MsSince(*asked) >= stopWaitMs && this->m_busy != 0) {
                this->m_abandoned = true;
                this->m_end = true;
                lock.unlock();
                // Those that wait for work end now; those in an item end when they come back from it.
                this->m_wake.notify_all();
                return false;
            }
        }

        return true;
    }

    private:
    void Take(uint32_t thread) {
        for (size_t index = this->m_next++; index < this->m_count && !this->m_abandoned; index = this->m_next++) {
            try {
                this->m_item(index, thread);
            } catch (...) {
                // An item answers for what it throws; nothing may leave a thread.
            }
        }
    }

    void Work(uint32_t number) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        uint64_t round = 0;
        std::unique_lock lock(this->m_lock);

        while (true) {
            this->m_wake.wait(lock, [&] { return this->m_end || this->m_round != round; });

            if (this->m_end) {
                lock.unlock();

                if (this->m_atEnd) {
                    this->m_atEnd();
                }

                return;
            }

            round = this->m_round;
            lock.unlock();
            this->Take(number);
            lock.lock();

            if (--this->m_busy == 0) {
                this->m_done.notify_all();
            }
        }
    }

    std::vector<std::thread> m_threads;
    std::mutex m_lock;
    std::condition_variable m_wake;
    std::condition_variable m_done;
    std::function<void(size_t, uint32_t)> m_item;
    const std::function<void()> m_atEnd;
    size_t m_count = 0;
    std::atomic<size_t> m_next = 0;
    uint32_t m_busy = 0;
    uint64_t m_round = 0;
    bool m_end = false;
    std::atomic<bool> m_abandoned = false;
};

/// True when the system has little memory left to give: a program that ends the client then may not be the cause.
bool IsMemoryShort() {
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) && status.ullAvailPageFile < SHORT_MEMORY_BYTES;
}

/**
 * A small file beside the pack that says which program each thread translates. It is mapped: what a thread writes there
 * stays when the client ends without a word, and costs no call of the system. The next run reads which programs were on
 * their way then: one of them may be what ended the client. A run that ended while the system had little memory left says
 * nothing against its programs: they are translated alone like the others, but never refused for it.
 */
class Journal {
    public:
    static constexpr uint32_t MOST_THREADS = 256;
    static constexpr uint32_t MOST_SUSPECTS = 256;
    /// How many runs may end on a program before it is refused.
    static constexpr uint32_t MOST_ENDS = 2;

    explicit Journal(const std::string& file) : m_fileName(file) {
        // Not shared: one client makes the pack at a time.
        const HANDLE handle = CreateFileA(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (handle == INVALID_HANDLE_VALUE) {
            return;
        }

        if (const HANDLE mapping = CreateFileMappingA(handle, nullptr, PAGE_READWRITE, 0, sizeof(Content), nullptr)) {
            this->m_content = static_cast<Content*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Content)));
            CloseHandle(mapping);
        }

        this->m_file = handle;

        if (!this->m_content) {
            return;
        }

        Content& content = *this->m_content;

        if (content.magic != MAGIC || content.version != ModernPrograms::VERSION || content.suspects > MOST_SUSPECTS) {
            memset(static_cast<void*>(&content), 0, sizeof(content));
            content.magic = MAGIC;
            content.version = ModernPrograms::VERSION;
        }

        // What the threads of the run before were at when it ended.
        for (Slot& slot : content.slots) {
            if (slot.busy) {
                Suspect* known = this->Find(slot.key);

                if (!known && content.suspects < MOST_SUSPECTS) {
                    known = &content.list[content.suspects++];
                    *known = { slot.key, 0 };
                }

                if (known && !slot.shortMemory) {
                    known->ends++;
                }

                slot.busy = 0;
            }
        }
    }

    ~Journal() {
        const bool empty = !this->m_content || this->m_content->suspects == 0;

        if (this->m_content) {
            UnmapViewOfFile(this->m_content);
        }

        if (this->m_file) {
            CloseHandle(this->m_file);

            if (empty) {
                DeleteFileA(this->m_fileName.c_str());
            }
        }
    }

    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;

    /**
     * Whether a run ended while this program was translated.
     *
     * @param ends  how many did while memory was not short
     */
    bool IsSuspect(const TranslationKey& key, uint32_t& ends) const {
        const std::lock_guard lock(this->m_lock);
        const Suspect* const known = this->m_content ? this->Find(key) : nullptr;
        ends = known ? known->ends : 0;
        return known != nullptr;
    }

    /// The program was translated, or refused for good: no run ends on it any more.
    void Clear(const TranslationKey& key) {
        const std::lock_guard lock(this->m_lock);
        Suspect* const known = this->m_content ? this->Find(key) : nullptr;

        if (known) {
            Content& content = *this->m_content;
            *known = content.list[--content.suspects];
        }
    }

    void Begin(uint32_t thread, const TranslationKey& key) {
        if (this->m_content && thread < MOST_THREADS) {
            Slot& slot = this->m_content->slots[thread];
            slot.key = key;
            slot.shortMemory = IsMemoryShort() ? 1 : 0;
            slot.busy = 1;
        }
    }

    void End(uint32_t thread) {
        if (this->m_content && thread < MOST_THREADS) {
            this->m_content->slots[thread].busy = 0;
        }
    }

    private:
    static constexpr uint32_t MAGIC = 0x324F4E50;

    struct Slot {
        TranslationKey key;
        uint32_t busy;
        uint32_t shortMemory;
    };

    struct Suspect {
        TranslationKey key;
        uint32_t ends;
    };

    struct Content {
        uint32_t magic;
        uint32_t version;
        uint32_t suspects;
        uint32_t unused;
        std::array<Slot, MOST_THREADS> slots;
        std::array<Suspect, MOST_SUSPECTS> list;
    };

    Suspect* Find(const TranslationKey& key) const {
        Content& content = *this->m_content;
        const auto end = content.list.begin() + content.suspects;
        const auto found = std::find_if(content.list.begin(), end, [&](const Suspect& suspect) { return suspect.key == key; });
        return found == end ? nullptr : &*found;
    }

    std::string m_fileName;
    void* m_file = nullptr;
    Content* m_content = nullptr;
    mutable std::mutex m_lock;
};

/** A file of the game that is there, with what the pack has to learn of it. */
struct Wanted {
    const ProgramFile* file = nullptr;
    ProgramPack::Stamp stamp;
    /// For each set of options: whether the pack lacks something of it.
    std::vector<uint8_t> toDo;
};

/** A file read whole, while its programs are translated. */
struct Loaded {
    const Wanted* wanted = nullptr;
    std::vector<std::byte> bytes;
    ModernPrograms::Container container;
    /// The entries that hold a program.
    std::vector<uint32_t> present;
    /// For each set of options, the record of each entry.
    std::vector<std::vector<uint32_t>> records;
    /// For each entry: its program could not be read from the file as it is. Written by the thread that has the entry.
    std::vector<uint8_t> damaged;
    /// The tables of the file could not be read at all.
    bool unreadable = false;
};

/** A program of a file: one of the entries that share it, and all of them. */
struct Work {
    Loaded* loaded = nullptr;
    std::vector<uint32_t> entries;
    /// What it counts for in the progress.
    uint64_t share = 0;
};

/** A program a run ended on, kept for the end of this one. */
struct Deferred {
    const Wanted* wanted = nullptr;
    uint32_t option = 0;
    std::vector<uint32_t> entries;
    std::vector<uint32_t> present;
    std::vector<std::byte> program;
    TranslationKey key;
};

struct IdentityHash {
    using is_avalanching = void;
    uint64_t operator()(const std::array<std::byte, 16>& identity) const noexcept { return ankerl::unordered_dense::detail::hash_bytes(identity.data(), identity.size()); }
};

/** The times of one thread. */
struct alignas(64) Times {
    double inflateMs = 0.0;
    double translateMs = 0.0;
};

/**
 * One run. It lives on the heap: when a thread does not come back from a translation after the work was cancelled, the run
 * ends without it and all of this is left behind for that thread, which may still read and write it.
 */
class Making {
    public:
    Making(ProgramPack& pack, std::span<const ProgramFile> files, const ProgramSetup::Job& job) : m_pack(pack), m_files(files), m_job(job) {}

    ProgramSetup::Result Run();
    bool IsAbandoned() const { return this->m_abandoned; }

    private:
    /// For the thread that asked for the run, or with m_lock in a run that left no thread behind: what is asked is the
    /// asking thread's, and may be gone for a thread that is left behind.
    bool Cancelled() {
        if (this->m_job.cancelled && this->m_job.cancelled()) {
            this->m_cancelSeen = true;
        }

        return this->m_cancelSeen;
    }

    /// What ends the work before its end: a cancel the asking thread has seen, a disk that refuses, memory that lacks.
    bool Stopping() const { return this->m_noDisk || this->m_noMemory || this->m_cancelSeen; }
    /// Runs one item on a thread of the crew, the asking thread waiting. False when the run is left behind for it.
    bool DoOne(std::function<void(uint32_t thread)> item);
    /// Finds what the pack lacks of the files that are there.
    void Compare();
    /// Whether the pack has the file with what its lister saw of it: its stamp is then the one of the pack, and it is not opened.
    bool IsSeen(const ProgramFile& file, ProgramPack::Stamp& stamp) const;
    bool SeenChanged() const;
    /// Whether the file has to be opened to be known and the pack never knew it as it is listed now.
    bool IsNew(const ProgramFile& file) const;
    /**
     * Waits for the client that writes the pack, showing what it has done.
     *
     * @return true once this run holds the pack for writing; false when it was cancelled, or the pack cannot be written
     */
    bool WaitForWriter();
    void WriteSeen();
    void Show();
    /// Something of a file that could not be read as it should: kept for the log, the first ones in full.
    void Note(const std::string& text);
    /// @return false when the file cannot be read now: nothing is said of it
    bool Load(const Wanted& wanted, Loaded& loaded);
    /// @return false when the run is left behind by a thread
    bool DoBatch();
    /// @param counted  false for a second try, which the progress has counted already
    void DoWork(const Work& work, uint32_t thread, bool counted);
    void DoOptions(const Work& work, uint32_t thread);
    /// @return the record, or NO_RECORD when the program is not kept now: the disk refuses, memory lacks, it is left for the
    ///     end of the run, or it is damaged
    uint32_t Make(const Work& work, uint32_t option, std::span<const std::byte> program, uint32_t thread);
    uint32_t Translate(std::span<const std::byte> program, TranslateOptions options, const TranslationKey& key, Stage stage, uint32_t thread);
    /// Adds to the pack, and tells a disk that refuses from memory that lacks.
    uint32_t Add(const TranslationKey& key, Stage stage, std::span<const uint32_t> words, std::string_view reason);
    void MarkDamaged(const Work& work, const std::string& reason);
    /// Whether an entry of a loaded file still waits for a record that is not kept back by damage.
    static bool LacksOther(const Loaded& loaded, uint32_t option, uint32_t entry) { return loaded.records[option][entry] == ProgramPack::NO_RECORD && !loaded.damaged[entry]; }
    void DoDeferred();

    ProgramPack& m_pack;
    const std::span<const ProgramFile> m_files;
    /// A copy: a thread left behind may still be in its translator.
    const ProgramSetup::Job m_job;
    ProgramSetup::Result m_result;
    std::vector<Wanted> m_wanted;
    std::unique_ptr<Journal> m_journal;
    std::unique_ptr<Crew> m_crew;
    std::vector<std::unique_ptr<Loaded>> m_batch;
    std::vector<Work> m_works;
    std::vector<Times> m_times;
    std::mutex m_lock;
    /// With m_lock.
    ProgramSetup::Progress m_progress;
    std::vector<Deferred> m_deferred;
    /// The programs the threads are at now. With m_flightLock.
    std::mutex m_flightLock;
    std::condition_variable m_flightDone;
    std::vector<TranslationKey> m_inFlight;
    /// For a file of this run that has damage: its entries that could not be read. With m_lock.
    std::map<const Wanted*, std::vector<uint32_t>> m_damagedEntries;
    /// When the index was last written.
    Clock::time_point m_written;
    std::atomic<uint32_t> m_translated = 0;
    std::atomic<uint32_t> m_known = 0;
    std::atomic<uint32_t> m_taken = 0;
    std::atomic<uint32_t> m_refused = 0;
    std::atomic<uint32_t> m_damagedPrograms = 0;
    std::atomic<bool> m_noDisk = false;
    std::atomic<bool> m_noMemory = false;
    /// Set with m_lock: a thread that holds it and finds this false may call what the asking thread gave.
    std::atomic<bool> m_abandoned = false;
    std::atomic<bool> m_cancelSeen = false;
};

bool Making::DoOne(std::function<void(uint32_t thread)> item) {
    if (this->m_crew->Do(1, [item = std::move(item)](size_t, uint32_t thread) { item(thread); }, [this] { return this->Cancelled(); }, this->m_job.stopWaitMs)) {
        return true;
    }

    const std::lock_guard lock(this->m_lock);
    this->m_abandoned = true;
    return false;
}

void Making::Compare() {
    this->m_result.filesToDo = 0;

    for (Wanted& wanted : this->m_wanted) {
        const ProgramFile& file = *wanted.file;
        wanted.toDo.assign(file.options.size(), 0);

        for (size_t option = 0; option < file.options.size(); option++) {
            ProgramPack::Source source;
            const bool same = this->m_pack.GetSource(file.name, file.options[option].Key(), source) && source.stamp == wanted.stamp && source.stage == file.stage;

            // What the pack has of a file that is still the same may be read by its place, even when some is missing.
            if (same) {
                this->m_pack.KeepSource(file.name, file.options[option].Key());
            }

            // A file with damage is looked at again at each start: a copy that repairs it may have its size and its time.
            wanted.toDo[option] = !same || !source.complete;
        }

        this->m_result.filesToDo += std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) != wanted.toDo.end();
    }
}

bool Making::IsSeen(const ProgramFile& file, ProgramPack::Stamp& stamp) const {
    if (!file.seen || !this->m_pack.IsOpen()) {
        return false;
    }

    for (size_t option = 0; option < file.options.size(); option++) {
        ProgramPack::Source source;

        // A file with damage is opened: it may have been repaired without anything its lister sees having changed.
        if (!this->m_pack.GetSource(file.name, file.options[option].Key(), source) || source.damaged || source.seen != file.seen || source.stage != file.stage || (option && !(source.stamp == stamp))) {
            return false;
        }

        stamp = source.stamp;
    }

    return true;
}

bool Making::SeenChanged() const {
    for (const Wanted& wanted : this->m_wanted) {
        for (const TranslateOptions& options : wanted.file->options) {
            ProgramPack::Source source;

            if (this->m_pack.GetSource(wanted.file->name, options.Key(), source) && source.stamp == wanted.stamp && source.seen != wanted.file->seen) {
                return true;
            }
        }
    }

    return false;
}

void Making::WriteSeen() {
    for (const Wanted& wanted : this->m_wanted) {
        for (size_t option = 0; option < wanted.file->options.size(); option++) {
            const uint32_t options = wanted.file->options[option].Key();
            ProgramPack::Source source;

            // Only of a file the pack knows as it was read. One that was to do and still lacks something that is not damage
            // keeps what it had: it was not looked at to the end.
            if (this->m_pack.GetSource(wanted.file->name, options, source) && source.stamp == wanted.stamp && source.stage == wanted.file->stage
                && (source.complete || source.damaged || !wanted.toDo[option])) {
                this->m_pack.SetSeen(wanted.file->name, options, wanted.file->seen);
            }
        }
    }
}

bool Making::IsNew(const ProgramFile& file) const {
    // Asked before the files are looked at: of a pack that is not open yet nothing is said.
    if (!this->m_pack.IsOpen()) {
        return false;
    }

    for (const TranslateOptions& options : file.options) {
        ProgramPack::Source source;

        // A file that is seen otherwise than the pack saw it is new too. One whose lister saw nothing is opened at each start.
        if (!this->m_pack.GetSource(file.name, options.Key(), source) || (file.seen && source.seen != file.seen)) {
            return true;
        }
    }

    return false;
}

bool Making::WaitForWriter() {
    uint64_t total = 0;

    for (const Wanted& wanted : this->m_wanted) {
        total += std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) != wanted.toDo.end() ? wanted.stamp.fileBytes : 0;
    }

    const uint32_t totalFiles = this->m_result.filesToDo;
    Clock::time_point looked = Clock::now() - std::chrono::seconds(1);
    bool taken = false;

    while (!taken && !this->Cancelled()) {
        // What the other client has written of its work since.
        if (MsSince(looked) >= WAIT_LOOK_MS) {
            looked = Clock::now();
            this->m_pack.Refresh();
            this->Compare();
            uint64_t left = 0;

            for (const Wanted& wanted : this->m_wanted) {
                left += std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) != wanted.toDo.end() ? wanted.stamp.fileBytes : 0;
            }

            const std::lock_guard lock(this->m_lock);
            this->m_progress.waiting = true;
            this->m_progress.totalBytes = std::max<uint64_t>(total, 1);
            this->m_progress.doneBytes = std::max(this->m_progress.doneBytes, total - std::min(left, total));
            this->m_progress.totalFiles = totalFiles;
            this->m_progress.files = std::max(this->m_progress.files, totalFiles - std::min(this->m_result.filesToDo, totalFiles));
            this->Show();
        }

        // The file is free as soon as the other client has ended its writing, or has ended in any way: nothing is waited
        // for that the system does not answer for.
        taken = this->m_pack.BeginWrite();

        if (!taken && !this->m_pack.IsWriterElsewhere()) {
            break;
        }

        if (!taken) {
            Sleep(WAIT_STEP_MS);
        }
    }

    const std::lock_guard lock(this->m_lock);
    this->m_progress = {};
    return taken;
}

void Making::Show() {
    if (this->m_job.show) {
        this->m_job.show(this->m_progress);
    }
}

void Making::Note(const std::string& text) {
    const std::lock_guard lock(this->m_lock);

    if (this->m_result.notes.size() < ProgramSetup::MOST_NOTES) {
        this->m_result.notes.push_back(text);
    }
}

bool Making::Load(const Wanted& wanted, Loaded& loaded) {
    const ProgramFile& file = *wanted.file;
    loaded.wanted = &wanted;
    loaded.records.assign(file.options.size(), {});
    const Clock::time_point start = Clock::now();
    const bool read = this->m_job.read && this->m_job.read(file.name, ProgramSetup::MOST_FILE_BYTES, loaded.bytes);
    this->m_result.readMs += MsSince(start);

    if (!read) {
        return false;
    }

    std::string reason;

    // Tables that cannot be read are damage: nothing is said of the programs of the file, and the file is looked at again
    // when it is seen otherwise.
    if (!loaded.container.Open(loaded.bytes, &reason)) {
        loaded.bytes = {};
        loaded.container = {};
        loaded.unreadable = true;
        this->m_result.damagedFiles++;
        this->Note(file.name + ": " + reason);
        return true;
    }

    // A file of programs for another stage has none to translate here: the pack says so, and the file is not read again
    // until it changes.
    if (loaded.container.EntryCount() && loaded.container.ProgramStage() != file.stage) {
        loaded.bytes = {};
        loaded.container = {};
        return true;
    }

    loaded.damaged.assign(loaded.container.EntryCount(), 0);

    for (uint32_t entry = 0; entry < loaded.container.EntryCount(); entry++) {
        if (loaded.container.Present(entry)) {
            loaded.present.push_back(entry);
        }
    }

    for (size_t option = 0; option < file.options.size(); option++) {
        ProgramPack::Source source;
        loaded.records[option].assign(loaded.container.EntryCount(), ProgramPack::NO_RECORD);

        // A run that was cut short left some of them.
        if (this->m_pack.GetSource(file.name, file.options[option].Key(), source) && source.stamp == wanted.stamp && source.stage == file.stage && source.entries.size() == loaded.records[option].size()) {
            loaded.records[option] = std::move(source.entries);
        }
    }

    return true;
}

uint32_t Making::Add(const TranslationKey& key, Stage stage, std::span<const uint32_t> words, std::string_view reason) {
    bool noMemory = false;
    const uint32_t record = this->m_pack.Add(key, stage, words, reason, &noMemory);

    if (record == ProgramPack::NO_RECORD) {
        (noMemory ? this->m_noMemory : this->m_noDisk) = true;
    }

    return record;
}

uint32_t Making::Translate(std::span<const std::byte> program, TranslateOptions options, const TranslationKey& key, Stage stage, uint32_t thread) {
    ModernPrograms::Translation translation;
    std::string reason;
    bool translated = false;
    const Clock::time_point start = Clock::now();

    if (this->m_journal) {
        this->m_journal->Begin(thread, key);
    }

    try {
        translated = this->m_job.translate ? this->m_job.translate(program, options, translation, &reason) : ModernPrograms::Translate(program, options, translation, &reason);
    } catch (const std::exception&) {
        // Without memory, as far as anything is known: nothing is said of the program, which another run translates.
        if (this->m_journal) {
            this->m_journal->End(thread);
        }

        this->m_noMemory = true;
        return ProgramPack::NO_RECORD;
    }

    if (this->m_journal) {
        this->m_journal->End(thread);
    }

    // The thread came back after the run went on without it: nothing is written any more.
    if (this->m_abandoned) {
        return ProgramPack::NO_RECORD;
    }

    this->m_times[thread].translateMs += MsSince(start);

    if (translated && translation.stage != stage) {
        translated = false;
        reason = "the program is for another stage";
    }

    if (!translated) {
        translation.spirv.clear();
    }

    const uint32_t record = this->Add(key, stage, translation.spirv, reason);

    if (record != ProgramPack::NO_RECORD) {
        // A module too large for the pack is kept as a refusal.
        (translated && translation.spirv.size() <= ProgramPack::MOST_WORDS ? this->m_translated : this->m_refused)++;
    }

    return record;
}

void Making::MarkDamaged(const Work& work, const std::string& reason) {
    Loaded& loaded = *work.loaded;

    if (!loaded.damaged[work.entries.front()]) {
        this->m_damagedPrograms++;
        this->Note(loaded.wanted->file->name + ", entry " + std::to_string(work.entries.front()) + ": " + reason);
    }

    for (const uint32_t entry : work.entries) {
        loaded.damaged[entry] = 1;
    }
}

uint32_t Making::Make(const Work& work, uint32_t option, std::span<const std::byte> program, uint32_t thread) {
    const ProgramFile& file = *work.loaded->wanted->file;
    // Copies: the list of the files is the asking thread's, and may be gone for a thread that is left behind.
    const TranslateOptions options = file.options[option];
    const Stage stage = file.stage;
    TranslationKey key;
    ModernPrograms::ProgramDigest digest;

    // The key holds the digest the program carries: it names the program only when the bytes are those it was made of.
    // Bytes that are not are damage of this file, and nothing is kept of them under the key of the good program.
    if (!ModernPrograms::KeyOf(program, options, key)) {
        this->MarkDamaged(work, "the entry does not hold a program");
        return ProgramPack::NO_RECORD;
    }

    // Of the bytes the program says it has: a container may give some more behind them, which are no part of it.
    program = program.first(key.programBytes);

    if (!ModernPrograms::ComputeProgramDigest(program, digest) || digest != key.digest) {
        this->MarkDamaged(work, "the program does not match its digest");
        return ProgramPack::NO_RECORD;
    }

    // The same program in another file, or of a run before. One that another thread is at is waited for, not made twice.
    {
        std::unique_lock lock(this->m_flightLock);

        while (std::find(this->m_inFlight.begin(), this->m_inFlight.end(), key) != this->m_inFlight.end()) {
            this->m_flightDone.wait_for(lock, std::chrono::milliseconds(100));

            if (this->m_abandoned) {
                return ProgramPack::NO_RECORD;
            }
        }

        if (const uint32_t record = this->m_pack.RecordOf(key); record != ProgramPack::NO_RECORD) {
            this->m_known++;
            return record;
        }

        this->m_inFlight.push_back(key);
    }

    /** Says, when the thread leaves, that it is no longer at the program. */
    struct Landing {
        Making& making;
        const TranslationKey& key;

        ~Landing() {
            {
                const std::lock_guard lock(this->making.m_flightLock);
                std::erase(this->making.m_inFlight, this->key);
            }

            this->making.m_flightDone.notify_all();
        }
    };

    const Landing landing{ *this, key };
    std::vector<uint32_t> words;

    if (!this->m_job.oldFolder.empty() && TranslatedPrograms::ReadCacheFile(this->m_job.oldFolder, key, file.stage, words)) {
        const uint32_t record = this->Add(key, file.stage, words, {});
        this->m_taken += record != ProgramPack::NO_RECORD;
        return record;
    }

    uint32_t ends = 0;
    const bool suspect = this->m_journal && this->m_journal->IsSuspect(key, ends);

    if (ends >= Journal::MOST_ENDS) {
        const uint32_t record = this->Add(key, file.stage, {}, "former runs did not come to the end of it");

        if (record != ProgramPack::NO_RECORD) {
            this->m_journal->Clear(key);
            this->m_refused++;
        }

        return record;
    }

    if (suspect) {
        const std::lock_guard lock(this->m_lock);
        this->m_deferred.push_back({ work.loaded->wanted, option, work.entries, work.loaded->present, std::vector<std::byte>(program.begin(), program.end()), key });
        return ProgramPack::NO_RECORD;
    }

    return this->Translate(program, options, key, stage, thread);
}

void Making::DoOptions(const Work& work, uint32_t thread) {
    Loaded& loaded = *work.loaded;
    const ProgramFile& file = *loaded.wanted->file;
    std::vector<std::byte> program;
    bool inflated = false;

    for (uint32_t option = 0; option < file.options.size() && !this->m_noDisk && !this->m_noMemory && !this->m_abandoned; option++) {
        if (loaded.records[option][work.entries.front()] != ProgramPack::NO_RECORD) {
            continue;
        }

        if (!inflated) {
            const Clock::time_point start = Clock::now();
            std::string reason;
            inflated = true;

            // Blocks that do not inflate are damage of this file.
            if (!loaded.container.Program(work.entries.front(), program, &reason)) {
                this->MarkDamaged(work, reason);
                return;
            }

            this->m_times[thread].inflateMs += MsSince(start);
        }

        const uint32_t record = this->Make(work, option, program, thread);

        if (this->m_abandoned) {
            return;
        }

        for (const uint32_t entry : work.entries) {
            loaded.records[option][entry] = record;
        }
    }
}

void Making::DoWork(const Work& work, uint32_t thread, bool counted) {
    {
        // A thread asks what the asking thread gave only under the lock, and only in a run that has not left it behind.
        const std::lock_guard lock(this->m_lock);

        if (this->m_abandoned) {
            return;
        }

        this->Cancelled();
    }

    try {
        if (!this->Stopping()) {
            this->DoOptions(work, thread);
        }
    } catch (const std::exception&) {
        // Without memory for the bytes of a program or of a module: nothing is said of the program. Fewer threads at a
        // time may do it, or the next start.
        this->m_noMemory = true;
    }

    if (!counted) {
        return;
    }

    const std::lock_guard lock(this->m_lock);

    // Under the lock: a run that leaves this thread behind says so with it, and what is called below is the asking thread's.
    if (this->m_abandoned) {
        return;
    }

    this->m_progress.doneBytes += work.share;
    this->m_progress.programs++;
    this->Show();

    // What is translated is in the index soon after, whatever becomes of this run: the next one finds it by its key.
    if (std::chrono::duration<double>(Clock::now() - this->m_written).count() >= ProgramSetup::CHECKPOINT_SECONDS) {
        try {
            this->m_noDisk = !this->m_pack.Checkpoint() || this->m_noDisk;
        } catch (const std::exception&) {
            this->m_noMemory = true;
        }

        this->m_written = Clock::now();
    }
}

bool Making::DoBatch() {
    this->m_works.clear();

    for (const std::unique_ptr<Loaded>& loaded : this->m_batch) {
        // Entries that name the same program are one piece of work.
        ankerl::unordered_dense::map<std::array<std::byte, 16>, size_t, IdentityHash> byIdentity;
        const size_t first = this->m_works.size();

        for (const uint32_t entry : loaded->present) {
            const auto [place, added] = byIdentity.try_emplace(loaded->container.Identity(entry), this->m_works.size());

            if (added) {
                this->m_works.push_back({ loaded.get(), {}, 0 });
            }

            this->m_works[place->second].entries.push_back(entry);
        }

        const size_t count = this->m_works.size() - first;
        const uint64_t bytes = loaded->wanted->stamp.fileBytes;

        for (size_t at = first; at < this->m_works.size(); at++) {
            this->m_works[at].share = bytes / count + (at - first < bytes % count ? 1 : 0);
        }

        const std::lock_guard lock(this->m_lock);
        this->m_progress.files++;
        // A file without programs is done as soon as it is read.
        this->m_progress.doneBytes += count ? 0 : bytes;
        this->m_result.programs += static_cast<uint32_t>(count * loaded->wanted->file->options.size());
    }

    if (!this->m_crew->Do(this->m_works.size(), [this](size_t index, uint32_t thread) { this->DoWork(this->m_works[index], thread, true); }, [this] { return this->Cancelled(); }, this->m_job.stopWaitMs)) {
        const std::lock_guard lock(this->m_lock);
        this->m_abandoned = true;
        return false;
    }

    // Memory lacked while all threads worked together: what is left of this batch once more, one program at a time, on
    // a thread of the crew so that a cancel still ends the run.
    if (this->m_noMemory && !this->m_noDisk && !this->Cancelled()) {
        this->m_noMemory = false;
        this->m_result.memoryLacked = true;

        for (size_t index = 0; index < this->m_works.size(); index++) {
            if (!this->DoOne([this, index](uint32_t thread) { this->DoWork(this->m_works[index], thread, false); })) {
                return false;
            }
        }
    }

    for (const std::unique_ptr<Loaded>& loaded : this->m_batch) {
        const ProgramFile& file = *loaded->wanted->file;
        std::vector<uint32_t> damaged;

        for (const uint32_t entry : loaded->present) {
            if (loaded->damaged[entry]) {
                damaged.push_back(entry);
            }
        }

        this->m_result.damagedFiles += !damaged.empty();

        for (uint32_t option = 0; option < file.options.size(); option++) {
            const bool lacksOther = std::any_of(loaded->present.begin(), loaded->present.end(), [&](uint32_t entry) { return LacksOther(*loaded, option, entry); });
            const bool hasDamage = loaded->unreadable || !damaged.empty();
            ProgramPack::Source source;
            source.file = file.name;
            source.options = file.options[option].Key();
            source.stage = file.stage;
            source.stamp = loaded->wanted->stamp;
            source.entries = std::move(loaded->records[option]);
            source.complete = !hasDamage && !lacksOther;
            // Only when nothing else is missing: what a cancel or a full disk left is asked for at the next start.
            source.damaged = hasDamage && !lacksOther;
            this->m_pack.SetSource(std::move(source));
        }

        if (!damaged.empty()) {
            const std::lock_guard lock(this->m_lock);
            this->m_damagedEntries[loaded->wanted] = std::move(damaged);
        }
    }

    this->m_works.clear();
    this->m_batch.clear();
    return true;
}

void Making::DoDeferred() {
    // One at a time: if the client ends now, the next run knows which program it was.
    for (const Deferred& deferred : this->m_deferred) {
        if (this->Cancelled() || this->Stopping()) {
            return;
        }

        const ProgramFile& file = *deferred.wanted->file;
        uint32_t record = this->m_pack.RecordOf(deferred.key);

        if (record == ProgramPack::NO_RECORD) {
            // On a thread of the crew: a cancel ends the run even when this program does not come to its end. What the
            // thread uses is the run's or a copy.
            const auto made = std::make_shared<std::atomic<uint32_t>>(ProgramPack::NO_RECORD);
            const TranslateOptions options = file.options[deferred.option];
            const Stage stage = file.stage;

            if (!this->DoOne([this, made, options, stage, &deferred](uint32_t thread) {
                    try {
                        *made = this->Translate(deferred.program, options, deferred.key, stage, thread);
                    } catch (const std::exception&) {
                        this->m_noMemory = true;
                    }
                })) {
                return;
            }

            record = *made;
        }

        if (record == ProgramPack::NO_RECORD) {
            continue;
        }

        this->m_journal->Clear(deferred.key);
        ProgramPack::Source source;

        if (this->m_pack.GetSource(file.name, file.options[deferred.option].Key(), source) && source.stamp == deferred.wanted->stamp) {
            for (const uint32_t entry : deferred.entries) {
                if (entry < source.entries.size()) {
                    source.entries[entry] = record;
                }
            }

            const auto damagedOf = this->m_damagedEntries.find(deferred.wanted);
            const std::vector<uint32_t> none;
            const std::vector<uint32_t>& damaged = damagedOf == this->m_damagedEntries.end() ? none : damagedOf->second;
            const bool lacksOther = std::any_of(deferred.present.begin(), deferred.present.end(), [&](uint32_t entry) {
                return (entry >= source.entries.size() || source.entries[entry] == ProgramPack::NO_RECORD) && std::find(damaged.begin(), damaged.end(), entry) == damaged.end();
            });
            source.complete = damaged.empty() && !lacksOther;
            source.damaged = !damaged.empty() && !lacksOther;
            this->m_pack.SetSource(std::move(source));
        }
    }
}

ProgramSetup::Result Making::Run() {
    const Clock::time_point start = Clock::now();
    ProgramSetup::Result& result = this->m_result;
    // A run that is cancelled before it begins opens no file: it works with what the pack knows.
    bool cancelledFirst = this->Cancelled();

    if (cancelledFirst && !this->m_pack.IsOpen()) {
        this->m_pack.Open(this->m_job.packFile);
    }

    // Files the pack does not know are opened to be known, which takes long when the disk has not read them yet: whoever
    // shows the work is told first.
    if (!cancelledFirst && std::any_of(this->m_files.begin(), this->m_files.end(), [&](const ProgramFile& file) { return this->IsNew(file); })) {
        const std::lock_guard lock(this->m_lock);
        this->Show();
    }

    // A file its lister saw and that cannot be opened now is there all the same: what the pack knows of it stays.
    std::vector<std::pair<std::string, uint32_t>> kept;

    for (const ProgramFile& file : this->m_files) {
        ProgramPack::Stamp stamp;

        if (file.options.empty()) {
            continue;
        }

        // A cancel while the files are opened: no other one is, and the run goes on with what the pack knows.
        cancelledFirst = cancelledFirst || this->Cancelled();

        if (this->IsSeen(file, stamp) || (!cancelledFirst && ProgramSetup::StampOf(this->m_job.readStart, file.name, stamp))) {
            this->m_wanted.push_back({ &file, stamp, {} });
        }

        if (file.seen || (!this->m_wanted.empty() && this->m_wanted.back().file == &file)) {
            for (const TranslateOptions& options : file.options) {
                kept.emplace_back(file.name, options.Key());
            }
        }
    }

    result.files = static_cast<uint32_t>(this->m_wanted.size());

    if (this->m_wanted.empty()) {
        result.checkMs = result.wholeMs = MsSince(start);
        return result;
    }

    if (!this->m_pack.IsOpen()) {
        this->m_pack.Open(this->m_job.packFile);
    }

    this->Compare();
    bool damage = this->m_pack.DamageNoted();
    result.checkMs = MsSince(start);

    const auto end = [&](ProgramSetup::Outcome outcome) {
        result.outcome = outcome;
        result.translated = this->m_translated;
        result.known = this->m_known;
        result.taken = this->m_taken;
        result.refused = this->m_refused;
        result.damagedPrograms = this->m_damagedPrograms;
        result.suspected = static_cast<uint32_t>(this->m_deferred.size());
        result.oldFilesRemoved = this->m_job.oldFolder.empty() ? 0 : ProgramSetup::RemoveOldFiles(this->m_pack, this->m_job.oldFolder);
        result.contents = this->m_pack.Describe();
        result.deflateMs = this->m_pack.DeflateSeconds() * 1000.0;
        result.writeMs = this->m_pack.WriteSeconds() * 1000.0;

        for (const Times& times : this->m_times) {
            result.inflateMs += times.inflateMs;
            result.translateMs += times.translateMs;
        }

        result.wholeMs = MsSince(start);
        return result;
    };

    if (!result.filesToDo && !damage) {
        // What was seen of the files is written down, so that the next start opens none of them.
        if (this->SeenChanged() && !this->Cancelled() && this->m_pack.BeginWrite()) {
            this->Compare();
            this->WriteSeen();
            this->m_pack.Checkpoint();
            this->m_pack.EndWrite();
        }

        return end(ProgramSetup::Outcome::AllThere);
    }

    // Cancelled before it began: the pack is open and what it holds is used, nothing is translated.
    if (this->Cancelled()) {
        return end(ProgramSetup::Outcome::Stopped);
    }

    if (!this->m_pack.BeginWrite()) {
        if (!this->m_pack.IsWriterElsewhere()) {
            return end(ProgramSetup::Outcome::NoDisk);
        }

        const Clock::time_point waitStart = Clock::now();
        const bool taken = this->WaitForWriter();
        result.waitedMs = MsSince(waitStart);

        if (!taken) {
            return end(this->Cancelled() ? ProgramSetup::Outcome::Stopped : ProgramSetup::Outcome::NoDisk);
        }
    }

    // Another client may have made it since this one looked.
    this->Compare();
    damage = this->m_pack.DamageNoted();

    if (!result.filesToDo && !damage) {
        this->WriteSeen();
        this->m_pack.EndWrite();
        return end(ProgramSetup::Outcome::AllThere);
    }

    // Each thread gives back, as it ends, the memory its translator kept from one program to the next: after the last
    // program, a cancel or a lack of memory alike.
    this->m_crew = std::make_unique<Crew>(std::min(this->m_job.threads, Journal::MOST_THREADS), this->m_job.translate ? std::function<void()>() : ModernPrograms::ReleaseTranslatorMemory);
    result.threads = this->m_crew->Size();
    this->m_times.assign(this->m_crew->Size(), {});

    if (damage) {
        {
            // Every module is read: shown, without totals.
            const std::lock_guard lock(this->m_lock);
            this->Show();
        }

        result.dropped = this->m_pack.DropDamaged(this->m_crew->Size(), this->m_job.cancelled);
        this->Compare();
    }

    if (result.filesToDo) {
        this->m_journal = std::make_unique<Journal>(this->m_job.packFile + ".now");
    }

    for (const Wanted& wanted : this->m_wanted) {
        if (std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) != wanted.toDo.end()) {
            this->m_progress.totalBytes += wanted.stamp.fileBytes;
            this->m_progress.totalFiles++;
        }
    }

    {
        const std::lock_guard lock(this->m_lock);
        this->Show();
    }

    size_t batchBytes = 0;
    this->m_written = Clock::now();

    for (const Wanted& wanted : this->m_wanted) {
        if (this->m_abandoned || this->Cancelled() || this->Stopping()) {
            break;
        }

        if (std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) == wanted.toDo.end()) {
            continue;
        }

        // Before the next file would pass the measure: the files of a batch are in memory together.
        if (!this->m_batch.empty() && batchBytes + wanted.stamp.fileBytes > this->m_job.batchBytes) {
            if (!this->DoBatch()) {
                break;
            }

            batchBytes = 0;
        }

        try {
            auto loaded = std::make_unique<Loaded>();

            if (this->Load(wanted, *loaded)) {
                batchBytes += loaded->bytes.size();
                this->m_batch.push_back(std::move(loaded));
            } else {
                // It was there a moment ago: left for the next start.
                const std::lock_guard lock(this->m_lock);
                this->m_progress.files++;
                this->m_progress.doneBytes += wanted.stamp.fileBytes;
            }
        } catch (const std::exception&) {
            this->m_noMemory = true;
        }
    }

    if (!this->m_abandoned && !this->m_batch.empty()) {
        this->DoBatch();
    }

    if (!this->m_abandoned) {
        this->DoDeferred();
    }

    const bool stopped = this->m_abandoned || this->Cancelled();
    const bool cutShort = stopped || this->m_noDisk || this->m_noMemory;

    if (!cutShort) {
        // The files that are gone take what the pack knew of them along.
        this->m_pack.KeepOnlySources(kept);
    }

    if (!this->m_noDisk) {
        this->WriteSeen();
    }

    const bool indexWritten = this->m_pack.Checkpoint();

    if (indexWritten && !cutShort) {
        if (damage) {
            this->m_pack.ForgetDamage();
        }

        result.compacted = this->m_pack.Compact();
    }

    this->m_pack.EndWrite();
    result.memoryLacked = result.memoryLacked || this->m_noMemory;
    result.abandoned = this->m_abandoned;

    // A thread that is left behind still writes where it is: the journal stays with it.
    if (!this->m_abandoned) {
        this->m_journal.reset();
        this->m_crew.reset();
    }

    return end(this->m_noDisk || !indexWritten ? ProgramSetup::Outcome::NoDisk : stopped ? ProgramSetup::Outcome::Stopped : this->m_noMemory ? ProgramSetup::Outcome::NoMemory : ProgramSetup::Outcome::Made);
}

} // namespace

ProgramSetup::Result ProgramSetup::Run(ProgramPack& pack, std::span<const ProgramFile> files, const Job& job) {
    // Left where it is when a thread stays in a translation that does not end: see Making.
    Making* making = nullptr;
    Result result;

    try {
        making = new Making(pack, files, job);
        result = making->Run();
    } catch (const std::exception&) {
        // Without memory on the thread that asks: what was written is in the pack. A run that left a thread behind stays
        // where it is.
        if (making && !making->IsAbandoned()) {
            delete making;
        }

        making = nullptr;

        try {
            pack.EndWrite();
        } catch (const std::exception&) {
            // The index is not written: the one before stands.
        }

        result = {};
        result.outcome = Outcome::NoMemory;
        result.memoryLacked = true;
        result.files = static_cast<uint32_t>(files.size());
    }


    if (!making) {
        return result;
    }

    if (!making->IsAbandoned()) {
        delete making;
    }

    return result;
}

bool ProgramSetup::StampOf(const ReadStart& readStart, const std::string& name, ProgramPack::Stamp& stamp) {
    std::vector<std::byte> bytes;
    uint64_t fileBytes = 0;

    if (!readStart || !readStart(name, FIRST_BYTES, bytes, fileBytes) || !fileBytes || fileBytes > MOST_FILE_BYTES) {
        return false;
    }

    // The tables end inside the file, or the file is no file of programs: it is then told by its first bytes alone, and what
    // the pack keeps of it is that it has none.
    uint64_t tablesEnd = 0;
    const bool isContainer = ModernPrograms::Container::TablesEnd(bytes, fileBytes, tablesEnd, nullptr);

    if (isContainer && tablesEnd > bytes.size() && !readStart(name, tablesEnd, bytes, fileBytes)) {
        return false;
    }

    stamp.fileBytes = static_cast<uint32_t>(fileBytes);
    stamp.tablesHash = ankerl::unordered_dense::detail::hash_bytes(bytes.data(), isContainer ? std::min<size_t>(bytes.size(), tablesEnd) : bytes.size());
    return true;
}

uint64_t ProgramSetup::SeenOfPlace(std::string_view place, uint64_t bytes, uint64_t written) {
    // The place and its numbers in one: two places that swap their files do not give the same sum.
    const uint64_t numbers[3] = { bytes, written, ankerl::unordered_dense::detail::hash_bytes(place.data(), place.size()) };
    return ankerl::unordered_dense::detail::hash_bytes(numbers, sizeof(numbers));
}

uint32_t ProgramSetup::ChooseThreads(uint32_t cores, uint32_t processors, uint64_t freeMemory) {
    const uint32_t byProcessor = PREFERS_ALL_PROCESSORS ? std::max(processors, cores) : cores;
    const uint64_t byMemory = freeMemory / MEMORY_OF_A_THREAD;
    return static_cast<uint32_t>(std::clamp<uint64_t>(std::min<uint64_t>(byProcessor, byMemory), 1, Journal::MOST_THREADS));
}

uint32_t ProgramSetup::RemoveOldFiles(const ProgramPack& pack, const std::string& oldFolder) {
    WIN32_FIND_DATAA found = {};
    const HANDLE search = FindFirstFileA((oldFolder + "\\*.spv").c_str(), &found);

    if (search == INVALID_HANDLE_VALUE) {
        return 0;
    }

    uint32_t removed = 0;

    do {
        TranslationKey key;

        // Only what an index on the disk names: a module that is written without it is lost with the next run.
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && TranslatedPrograms::ParseCacheName(found.cFileName, key) && pack.HasWritten(key)) {
            removed += DeleteFileA((oldFolder + "\\" + found.cFileName).c_str()) != 0;
        }
    } while (FindNextFileA(search, &found));

    FindClose(search);
    // Only when nothing is left in it.
    RemoveDirectoryA(oldFolder.c_str());
    return removed;
}

} // namespace GxVk
