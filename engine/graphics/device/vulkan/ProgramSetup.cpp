#include "engine/graphics/device/vulkan/ProgramSetup.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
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
/// Where the header of a file of programs says how many bytes stand before its blocks: the header and the tables.
constexpr uint64_t TABLES_END_OFFSET = 28;
constexpr uint32_t HEADER_BYTES = 40;

/**
 * Some threads that do the items of a list together with the thread that asks, and wait for the next list. With one thread
 * no other is started.
 */
class Crew {
    public:
    explicit Crew(uint32_t threads) {
        for (uint32_t number = 1; number < std::max(threads, 1u); number++) {
            try {
                this->m_threads.emplace_back([this, number] { this->Work(number); });
            } catch (const std::system_error&) {
                // The system has no more: those that started do the work.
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
            thread.join();
        }
    }

    Crew(const Crew&) = delete;
    Crew& operator=(const Crew&) = delete;

    uint32_t Size() const { return static_cast<uint32_t>(this->m_threads.size()) + 1; }

    /// Calls `item(index, thread)` for each index below `count`, thread 0 being the caller's, and returns when all are done.
    void Do(size_t count, const std::function<void(size_t index, uint32_t thread)>& item) {
        {
            const std::lock_guard lock(this->m_lock);
            this->m_item = &item;
            this->m_count = count;
            this->m_next = 0;
            this->m_busy = static_cast<uint32_t>(this->m_threads.size());
            this->m_round++;
        }

        this->m_wake.notify_all();
        this->Take(0);
        std::unique_lock lock(this->m_lock);
        this->m_done.wait(lock, [this] { return this->m_busy == 0; });
        this->m_item = nullptr;
    }

    private:
    void Take(uint32_t thread) {
        for (size_t index = this->m_next++; index < this->m_count; index = this->m_next++) {
            (*this->m_item)(index, thread);
        }
    }

    void Work(uint32_t number) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        uint64_t round = 0;
        std::unique_lock lock(this->m_lock);

        while (true) {
            this->m_wake.wait(lock, [&] { return this->m_end || this->m_round != round; });

            if (this->m_end) {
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
    const std::function<void(size_t, uint32_t)>* m_item = nullptr;
    size_t m_count = 0;
    std::atomic<size_t> m_next = 0;
    uint32_t m_busy = 0;
    uint64_t m_round = 0;
    bool m_end = false;
};

/**
 * A small file beside the pack that says which program each thread translates. It is mapped: what a thread writes there
 * stays when the client ends without a word, and costs no call of the system. The next run reads which programs were on
 * their way then: one of them may be what ended the client.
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
                Suspect* const known = this->Find(slot.key);

                if (known) {
                    known->ends++;
                } else if (content.suspects < MOST_SUSPECTS) {
                    content.list[content.suspects++] = { slot.key, 1 };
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

    /// How many runs ended while this program was translated.
    uint32_t EndsOn(const TranslationKey& key) const {
        const std::lock_guard lock(this->m_lock);
        const Suspect* const known = this->m_content ? this->Find(key) : nullptr;
        return known ? known->ends : 0;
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
            this->m_content->slots[thread].key = key;
            this->m_content->slots[thread].busy = 1;
        }
    }

    void End(uint32_t thread) {
        if (this->m_content && thread < MOST_THREADS) {
            this->m_content->slots[thread].busy = 0;
        }
    }

    private:
    static constexpr uint32_t MAGIC = 0x574F4E50;

    struct Slot {
        TranslationKey key;
        uint32_t busy;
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

/** One run. */
class Making {
    public:
    Making(ProgramPack& pack, std::span<const ProgramFile> files, const ProgramSetup::Job& job) : m_pack(pack), m_files(files), m_job(job) {}

    ProgramSetup::Result Run();

    private:
    bool Cancelled() const { return this->m_job.cancelled && this->m_job.cancelled(); }
    /// Finds what the pack lacks of the files that are there.
    void Compare();
    /// Whether the pack has the file with what its lister saw of it: its stamp is then the one of the pack, and it is not opened.
    bool IsSeen(const ProgramFile& file, ProgramPack::Stamp& stamp) const;
    bool SeenChanged() const;
    void WriteSeen();
    void Show();
    bool Load(const Wanted& wanted, Loaded& loaded);
    void DoBatch(Crew& crew, std::vector<std::unique_ptr<Loaded>>& batch);
    void DoWork(const Work& work, uint32_t thread);
    /// @return the record, or NO_RECORD when the disk refuses or the program is left for the end of the run
    uint32_t Make(const Work& work, uint32_t option, std::span<const std::byte> program, uint32_t thread);
    uint32_t Translate(std::span<const std::byte> program, const TranslateOptions& options, const TranslationKey& key, Stage stage, uint32_t thread);
    void DoDeferred();

    ProgramPack& m_pack;
    const std::span<const ProgramFile> m_files;
    const ProgramSetup::Job& m_job;
    ProgramSetup::Result m_result;
    std::vector<Wanted> m_wanted;
    std::unique_ptr<Journal> m_journal;
    std::vector<Times> m_times;
    std::mutex m_lock;
    /// With m_lock.
    ProgramSetup::Progress m_progress;
    std::vector<Deferred> m_deferred;
    /// When the index was last written.
    Clock::time_point m_written;
    std::atomic<uint32_t> m_translated = 0;
    std::atomic<uint32_t> m_known = 0;
    std::atomic<uint32_t> m_taken = 0;
    std::atomic<uint32_t> m_refused = 0;
    std::atomic<bool> m_noDisk = false;
};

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

        if (!this->m_pack.GetSource(file.name, file.options[option].Key(), source) || source.seen != file.seen || source.stage != file.stage || (option && !(source.stamp == stamp))) {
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
        for (const TranslateOptions& options : wanted.file->options) {
            ProgramPack::Source source;

            // Only of a file the pack knows as it was read.
            if (this->m_pack.GetSource(wanted.file->name, options.Key(), source) && source.stamp == wanted.stamp && source.stage == wanted.file->stage) {
                this->m_pack.SetSeen(wanted.file->name, options.Key(), wanted.file->seen);
            }
        }
    }
}

void Making::Show() {
    if (this->m_job.show) {
        this->m_job.show(this->m_progress);
    }
}

bool Making::Load(const Wanted& wanted, Loaded& loaded) {
    const ProgramFile& file = *wanted.file;
    loaded.wanted = &wanted;
    loaded.records.assign(file.options.size(), {});
    const Clock::time_point start = Clock::now();
    const bool read = this->m_job.read && this->m_job.read(file.name, ProgramSetup::MOST_FILE_BYTES, loaded.bytes);
    this->m_result.readMs += MsSince(start);

    // A file that is no file of programs, or of programs for another stage, has none to translate: the pack says so, and
    // the file is not read again until it changes.
    if (!read || !loaded.container.Open(loaded.bytes, nullptr) || (loaded.container.EntryCount() && loaded.container.ProgramStage() != file.stage)) {
        loaded.bytes = {};
        loaded.container = {};
        return read;
    }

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

uint32_t Making::Translate(std::span<const std::byte> program, const TranslateOptions& options, const TranslationKey& key, Stage stage, uint32_t thread) {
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
        // Most often without memory: left for another run.
        if (this->m_journal) {
            this->m_journal->End(thread);
        }

        return ProgramPack::NO_RECORD;
    }

    if (this->m_journal) {
        this->m_journal->End(thread);
    }

    this->m_times[thread].translateMs += MsSince(start);

    if (translated && translation.stage != stage) {
        translated = false;
        reason = "the program is for another stage";
    }

    if (!translated) {
        translation.spirv.clear();
    }

    const uint32_t record = this->m_pack.Add(key, stage, translation.spirv, reason);

    if (record == ProgramPack::NO_RECORD) {
        this->m_noDisk = true;
    } else if (translated) {
        this->m_translated++;
    } else {
        this->m_refused++;
    }

    return record;
}

uint32_t Making::Make(const Work& work, uint32_t option, std::span<const std::byte> program, uint32_t thread) {
    const ProgramFile& file = *work.loaded->wanted->file;
    const TranslateOptions& options = file.options[option];
    TranslationKey key;

    if (!ModernPrograms::KeyOf(program, options, key)) {
        // No program: nothing tells it from another such entry but this, kept as a refusal of no size.
        key = {};
        key.options = options.Key();
        key.version = ModernPrograms::VERSION;
        const uint32_t record = this->m_pack.Add(key, file.stage, {}, "the entry holds no program");
        this->m_noDisk = this->m_noDisk || record == ProgramPack::NO_RECORD;
        return record;
    }

    // The same program in another file, or of a run before.
    if (const uint32_t record = this->m_pack.RecordOf(key); record != ProgramPack::NO_RECORD) {
        this->m_known++;
        return record;
    }

    std::vector<uint32_t> words;

    if (!this->m_job.oldFolder.empty() && TranslatedPrograms::ReadCacheFile(this->m_job.oldFolder, key, file.stage, words)) {
        const uint32_t record = this->m_pack.Add(key, file.stage, words, {});
        this->m_noDisk = this->m_noDisk || record == ProgramPack::NO_RECORD;
        this->m_taken += record != ProgramPack::NO_RECORD;
        return record;
    }

    const uint32_t ends = this->m_journal ? this->m_journal->EndsOn(key) : 0;

    if (ends >= Journal::MOST_ENDS) {
        const uint32_t record = this->m_pack.Add(key, file.stage, {}, "former runs did not come to the end of it");
        this->m_noDisk = this->m_noDisk || record == ProgramPack::NO_RECORD;

        if (record != ProgramPack::NO_RECORD) {
            this->m_journal->Clear(key);
            this->m_refused++;
        }

        return record;
    }

    if (ends) {
        const std::lock_guard lock(this->m_lock);
        this->m_deferred.push_back({ work.loaded->wanted, option, work.entries, work.loaded->present, std::vector<std::byte>(program.begin(), program.end()), key });
        return ProgramPack::NO_RECORD;
    }

    return this->Translate(program, options, key, file.stage, thread);
}

void Making::DoWork(const Work& work, uint32_t thread) {
    Loaded& loaded = *work.loaded;
    const ProgramFile& file = *loaded.wanted->file;

    if (!this->m_noDisk && !this->Cancelled()) {
        std::vector<std::byte> program;
        bool inflated = false;

        for (uint32_t option = 0; option < file.options.size() && !this->m_noDisk; option++) {
            if (loaded.records[option][work.entries.front()] != ProgramPack::NO_RECORD) {
                continue;
            }

            if (!inflated) {
                const Clock::time_point start = Clock::now();
                inflated = true;

                if (!loaded.container.Program(work.entries.front(), program, nullptr)) {
                    program.clear();
                }

                this->m_times[thread].inflateMs += MsSince(start);
            }

            const uint32_t record = this->Make(work, option, program, thread);

            for (const uint32_t entry : work.entries) {
                loaded.records[option][entry] = record;
            }
        }
    }

    const std::lock_guard lock(this->m_lock);
    this->m_progress.doneBytes += work.share;
    this->m_progress.programs++;
    this->Show();

    // What is translated is in the index soon after, whatever becomes of this run: the next one finds it by its key.
    if (std::chrono::duration<double>(Clock::now() - this->m_written).count() >= ProgramSetup::CHECKPOINT_SECONDS) {
        this->m_noDisk = !this->m_pack.Checkpoint() || this->m_noDisk;
        this->m_written = Clock::now();
    }
}

void Making::DoBatch(Crew& crew, std::vector<std::unique_ptr<Loaded>>& batch) {
    std::vector<Work> works;

    for (const std::unique_ptr<Loaded>& loaded : batch) {
        // Entries that name the same program are one piece of work.
        ankerl::unordered_dense::map<std::array<std::byte, 16>, size_t, IdentityHash> byIdentity;
        const size_t first = works.size();

        for (const uint32_t entry : loaded->present) {
            const auto [place, added] = byIdentity.try_emplace(loaded->container.Identity(entry), works.size());

            if (added) {
                works.push_back({ loaded.get(), {}, 0 });
            }

            works[place->second].entries.push_back(entry);
        }

        const size_t count = works.size() - first;
        const uint64_t bytes = loaded->wanted->stamp.fileBytes;

        for (size_t at = first; at < works.size(); at++) {
            works[at].share = bytes / count + (at - first < bytes % count ? 1 : 0);
        }

        const std::lock_guard lock(this->m_lock);
        this->m_progress.files++;
        // A file without programs is done as soon as it is read.
        this->m_progress.doneBytes += count ? 0 : bytes;
        this->m_result.programs += static_cast<uint32_t>(count * loaded->wanted->file->options.size());
    }

    crew.Do(works.size(), [&](size_t index, uint32_t thread) { this->DoWork(works[index], thread); });

    for (const std::unique_ptr<Loaded>& loaded : batch) {
        const ProgramFile& file = *loaded->wanted->file;

        for (size_t option = 0; option < file.options.size(); option++) {
            ProgramPack::Source source;
            source.file = file.name;
            source.options = file.options[option].Key();
            source.stage = file.stage;
            source.stamp = loaded->wanted->stamp;
            source.entries = std::move(loaded->records[option]);
            source.complete = std::all_of(loaded->present.begin(), loaded->present.end(), [&](uint32_t entry) { return source.entries[entry] != ProgramPack::NO_RECORD; });
            this->m_pack.SetSource(std::move(source));
        }
    }

    batch.clear();
}

void Making::DoDeferred() {
    // One at a time: if the client ends now, the next run knows which program it was.
    for (const Deferred& deferred : this->m_deferred) {
        if (this->m_noDisk || this->Cancelled()) {
            return;
        }

        const ProgramFile& file = *deferred.wanted->file;
        uint32_t record = this->m_pack.RecordOf(deferred.key);

        if (record == ProgramPack::NO_RECORD) {
            record = this->Translate(deferred.program, file.options[deferred.option], deferred.key, file.stage, 0);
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

            source.complete = std::all_of(deferred.present.begin(), deferred.present.end(), [&](uint32_t entry) { return entry < source.entries.size() && source.entries[entry] != ProgramPack::NO_RECORD; });
            this->m_pack.SetSource(std::move(source));
        }
    }
}

ProgramSetup::Result Making::Run() {
    const Clock::time_point start = Clock::now();
    ProgramSetup::Result& result = this->m_result;

    for (const ProgramFile& file : this->m_files) {
        ProgramPack::Stamp stamp;

        if (!file.options.empty() && (this->IsSeen(file, stamp) || ProgramSetup::StampOf(this->m_job.readStart, file.name, stamp))) {
            this->m_wanted.push_back({ &file, stamp, {} });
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
        if (this->SeenChanged() && this->m_pack.BeginWrite()) {
            this->Compare();
            this->WriteSeen();
            this->m_pack.Checkpoint();
            this->m_pack.EndWrite();
        }

        return end(ProgramSetup::Outcome::AllThere);
    }

    if (!this->m_pack.BeginWrite()) {
        return end(ProgramSetup::Outcome::Busy);
    }

    // Another client may have made it since this one looked.
    this->Compare();
    damage = this->m_pack.DamageNoted();
    Crew crew(std::min(this->m_job.threads, Journal::MOST_THREADS));
    result.threads = crew.Size();
    this->m_times.assign(crew.Size(), {});

    if (damage) {
        result.dropped = this->m_pack.DropDamaged(crew.Size(), this->m_job.cancelled);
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

    std::vector<std::unique_ptr<Loaded>> batch;
    size_t batchBytes = 0;
    this->m_written = Clock::now();

    for (const Wanted& wanted : this->m_wanted) {
        if (this->m_noDisk || this->Cancelled()) {
            break;
        }

        if (std::find(wanted.toDo.begin(), wanted.toDo.end(), 1) == wanted.toDo.end()) {
            continue;
        }

        // Before the next file would pass the measure: the files of a batch are in memory together.
        if (!batch.empty() && batchBytes + wanted.stamp.fileBytes > ProgramSetup::MOST_BATCH_BYTES) {
            this->DoBatch(crew, batch);
            batchBytes = 0;
        }

        auto loaded = std::make_unique<Loaded>();

        if (this->Load(wanted, *loaded)) {
            batchBytes += loaded->bytes.size();
            batch.push_back(std::move(loaded));
        } else {
            // It was there a moment ago: left for the next start.
            const std::lock_guard lock(this->m_lock);
            this->m_progress.files++;
            this->m_progress.doneBytes += wanted.stamp.fileBytes;
        }
    }

    if (!batch.empty()) {
        this->DoBatch(crew, batch);
    }

    this->DoDeferred();
    const bool stopped = this->Cancelled();

    if (!stopped && !this->m_noDisk) {
        // The files that are gone take what the pack knew of them along.
        std::vector<std::pair<std::string, uint32_t>> kept;

        for (const Wanted& wanted : this->m_wanted) {
            for (const TranslateOptions& options : wanted.file->options) {
                kept.emplace_back(wanted.file->name, options.Key());
            }
        }

        this->m_pack.KeepOnlySources(kept);
    }

    if (!this->m_noDisk) {
        this->WriteSeen();
    }

    const bool written2 = this->m_pack.Checkpoint();

    if (written2 && !this->m_noDisk && !stopped) {
        if (damage) {
            this->m_pack.ForgetDamage();
        }

        result.compacted = this->m_pack.Compact();
    }

    this->m_pack.EndWrite();
    this->m_journal.reset();
    return end(this->m_noDisk || !written2 ? ProgramSetup::Outcome::NoDisk : stopped ? ProgramSetup::Outcome::Stopped : ProgramSetup::Outcome::Made);
}

} // namespace

ProgramSetup::Result ProgramSetup::Run(ProgramPack& pack, std::span<const ProgramFile> files, const Job& job) {
    Making making(pack, files, job);
    return making.Run();
}

bool ProgramSetup::StampOf(const ReadStart& readStart, const std::string& name, ProgramPack::Stamp& stamp) {
    std::vector<std::byte> bytes;
    uint64_t fileBytes = 0;

    if (!readStart || !readStart(name, FIRST_BYTES, bytes, fileBytes) || !fileBytes || fileBytes > MOST_FILE_BYTES) {
        return false;
    }

    // The tables stand before the blocks. A file whose header says otherwise is told by its first bytes alone: it is no
    // file of programs, and what the pack keeps of it is that it has none.
    uint32_t tablesEnd = 0;

    if (bytes.size() >= HEADER_BYTES && ModernPrograms::ReadWord(bytes, TABLES_END_OFFSET, tablesEnd) && tablesEnd > bytes.size() && tablesEnd <= fileBytes) {
        if (!readStart(name, tablesEnd, bytes, fileBytes)) {
            return false;
        }
    }

    stamp.fileBytes = static_cast<uint32_t>(fileBytes);
    stamp.tablesHash = ankerl::unordered_dense::detail::hash_bytes(bytes.data(), std::min<size_t>(bytes.size(), std::max<size_t>(tablesEnd, HEADER_BYTES)));
    return true;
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

        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && TranslatedPrograms::ParseCacheName(found.cFileName, key) && pack.Has(key)) {
            removed += DeleteFileA((oldFolder + "\\" + found.cFileName).c_str()) != 0;
        }
    } while (FindNextFileA(search, &found));

    FindClose(search);
    // Only when nothing is left in it.
    RemoveDirectoryA(oldFolder.c_str());
    return removed;
}

} // namespace GxVk
