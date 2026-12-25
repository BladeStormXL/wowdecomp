#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <mutex>
#include <ratio>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <windows.h>
#include <ankerl/unordered_dense.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/vulkan/ProgramPack.h"
#include "engine/graphics/device/vulkan/TranslationMarker.h"
#include "engine/graphics/device/vulkan/WholeFile.h"

namespace GxVk {

using ModernPrograms::Stage;
using ModernPrograms::TranslationKey;

namespace {

/** The start of a file of the cache; the words of the module follow. */
struct CacheHeader {
    std::array<char, 8> magic;
    uint32_t format;
    uint32_t stage;
    TranslationKey key;
    /// How many words follow, and nothing after them.
    uint32_t words;
    /// Another version of the hash function finds the file damaged.
    uint64_t hashFormat;
    /// Of all that stands before it, and of the words.
    uint64_t hash;
};

static_assert(std::is_trivially_copyable_v<CacheHeader>);
static_assert(sizeof(TranslationKey) == 28 && offsetof(CacheHeader, key) == 16 && offsetof(CacheHeader, words) == 44);
static_assert(offsetof(CacheHeader, hash) == 56 && sizeof(CacheHeader) == 64);

constexpr std::array<char, 8> CACHE_MAGIC = { 'G', 'X', 'V', 'K', 'P', 'R', 'O', 'G' };
/// Raise it when the layout of the file changes.
constexpr uint32_t CACHE_FORMAT = 1;
/// No program comes near it: a file that says more is damaged.
constexpr uint32_t MOST_WORDS = 4u << 20;

uint64_t HashOf(const CacheHeader& header, std::span<const uint32_t> spirv) {
    namespace hashing = ankerl::unordered_dense::detail;
    const uint64_t parts[2] = { hashing::hash_bytes(&header, offsetof(CacheHeader, hash)), hashing::hash_bytes(spirv.data(), spirv.size_bytes()) };
    return hashing::hash_bytes(parts, sizeof(parts));
}

CacheHeader MakeHeader(const TranslationKey& key, Stage stage, std::span<const uint32_t> spirv) {
    CacheHeader header = {};
    header.magic = CACHE_MAGIC;
    header.format = CACHE_FORMAT;
    header.stage = static_cast<uint32_t>(stage);
    header.key = key;
    header.words = static_cast<uint32_t>(spirv.size());
    header.hashFormat = ankerl::unordered_dense::hash<std::string_view>::format_id;
    header.hash = HashOf(header, spirv);
    return header;
}

/// A file of the cache no start has used for so long is deleted, once a run that writes one: those of a program that has changed since.
constexpr std::chrono::hours KEEP_UNUSED(24 * 180);
/// How old the time of a file may be before a use sets it: not each start writes to the disk.
constexpr std::chrono::hours KEEP_TIME(24 * 7);

std::chrono::duration<uint64_t, std::ratio<1, 10000000>> ToDuration(const FILETIME& time) {
    return std::chrono::duration<uint64_t, std::ratio<1, 10000000>>(static_cast<uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime);
}

/// Since a file was written, or last marked as used.
bool IsOlder(const FILETIME& time, std::chrono::hours age) {
    FILETIME now = {};
    GetSystemTimeAsFileTime(&now);
    return ToDuration(time) + age < ToDuration(now);
}

/// The time of the last use of a file is the one it was written at, as Windows says it.
void MarkUsed(const std::string& name) {
    const HANDLE file = CreateFileA(name.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    FILETIME time = {};

    if (GetFileTime(file, nullptr, nullptr, &time) && IsOlder(time, KEEP_TIME)) {
        GetSystemTimeAsFileTime(&time);
        SetFileTime(file, nullptr, nullptr, &time);
    }

    CloseHandle(file);
}

/// The translations, and what was left beside them.
void DeleteUnused(const std::string& folder) {
    WIN32_FIND_DATAA found = {};
    const HANDLE search = FindFirstFileA((folder + "\\*.spv*").c_str(), &found);

    if (search == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && IsOlder(found.ftLastWriteTime, KEEP_UNUSED)) {
            DeleteFileA((folder + "\\" + found.cFileName).c_str());
        }
    } while (FindNextFileA(search, &found));

    FindClose(search);
}

/** While it lives, no draw waits for this thread. Never while it holds something of the client: whoever wants that would wait longer. */
class LowPriority {
    public:
    LowPriority() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); }
    ~LowPriority() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); }
    LowPriority(const LowPriority&) = delete;
    LowPriority& operator=(const LowPriority&) = delete;
};

/// Makes a folder and those it is in.
void MakeFolders(const std::string& folder) {
    for (size_t at = folder.find_first_of("\\/"); at != std::string::npos; at = folder.find_first_of("\\/", at + 1)) {
        CreateDirectoryA(folder.substr(0, at).c_str(), nullptr);
    }

    CreateDirectoryA(folder.c_str(), nullptr);
}

} // namespace

/** What the thread works on. It uses nothing of the client but `read`, and that only while the client waits for it. */
struct TranslatedPrograms::Worker {
    struct Entry {
        std::string container;
        uint32_t entry = 0;
        Stage stage = Stage::Unknown;
        ModernPrograms::TranslateOptions options;
        /// With `mutex` held; the words are not touched any more once it is set.
        bool done = false;
        /// Of the thread alone: how many times the memory was not enough for it.
        uint32_t shortages = 0;
        std::vector<uint32_t> spirv;
    };

    /** The file the thread read last: a map asks for several programs of the same one. */
    struct OpenFile {

        std::string name;
        bool there = false;
        std::vector<std::byte> bytes;
        ModernPrograms::Container container;
        std::string reason;
    };

    void Run();
    /// @return false with the reason
    bool Make(OpenFile& file, Entry& entry, Counts& made, std::string& reason);
    /// Of a program the disk has no translation of.
    bool MakeNew(std::span<const std::byte> program, const TranslationKey& key, Entry& entry, Counts& made, std::string& reason);
    /// Says since when the translator is at work: the end of the client waits for it no longer than MOST_END.
    void SetTranslating(bool translating);
    bool WriteCache(const TranslationKey& key, Stage stage, std::span<const uint32_t> spirv);

    ReadFile read;
    /// Empty: the translator of the library, with the options of the entry.
    Translate translate;
    std::string cacheFolder;
    std::shared_ptr<ProgramPack> pack;
    /// Of the thread alone: this run has looked for old files.
    bool cleaned = false;

    mutable std::mutex mutex;
    std::condition_variable work;
    /// `translatingSince` or `ended` has changed.
    std::condition_variable changed;
    /// It only grows, at its end: an entry stays where it is.
    std::deque<Entry> entries;
    std::deque<Entry*> queue;
    Counts counts;
    std::string lastReason;
    std::optional<std::chrono::steady_clock::time_point> translatingSince;
    bool stop = false;
    bool ended = false;
};

TranslatedPrograms::TranslatedPrograms(ReadFile read, std::string cacheFolder, Translate translate, std::shared_ptr<ProgramPack> pack) : m_worker(std::make_shared<Worker>()) {
    this->m_worker->read = std::move(read);
    this->m_worker->cacheFolder = std::move(cacheFolder);
    this->m_worker->translate = std::move(translate);
    this->m_worker->pack = std::move(pack);
}

TranslatedPrograms::~TranslatedPrograms() {
    if (!this->m_thread.joinable()) {
        return;
    }

    Worker& worker = *this->m_worker;
    std::unique_lock lock(worker.mutex);
    worker.stop = true;
    worker.work.notify_one();
    bool isStuck = false;

    while (!worker.ended && !isStuck) {
        if (worker.translatingSince) {
            isStuck = std::chrono::steady_clock::now() - *worker.translatingSince >= MOST_END;

            if (!isStuck) {
                worker.changed.wait_until(lock, *worker.translatingSince + MOST_END);
            }
        } else {
            worker.changed.wait(lock);
        }
    }

    lock.unlock();

    if (isStuck) {
        this->m_thread.detach();
    } else {
        this->m_thread.join();
    }
}

std::string TranslatedPrograms::FileName(std::string_view container, Stage stage) {
    const char* const folder = stage == Stage::Vertex ? "Shaders\\Vertex\\dx_6_0\\" : stage == Stage::Compute ? "Shaders\\Compute\\dx_6_0\\"
        : stage == Stage::Geometry ? "Shaders\\Geometry\\dx_6_0\\" : "Shaders\\Pixel\\dx_6_0\\";
    return std::string(folder).append(container).append(".bls");
}

std::string TranslatedPrograms::CacheName(const TranslationKey& key) {
    constexpr std::string_view DIGITS = "0123456789abcdef";
    std::string name;

    for (std::byte byte : key.digest) {
        name += DIGITS[std::to_integer<uint32_t>(byte) >> 4];
        name += DIGITS[std::to_integer<uint32_t>(byte) & 15];
    }

    return name + "-" + std::to_string(key.programBytes) + "-" + std::to_string(key.options) + ".spv";
}

bool TranslatedPrograms::ParseCacheName(std::string_view name, TranslationKey& key) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    key = {};
    key.version = ModernPrograms::VERSION;

    if (name.size() < key.digest.size() * 2 + 8 || !name.ends_with(".spv")) {
        return false;
    }

    for (size_t at = 0; at < key.digest.size(); at++) {
        const int high = digit(name[at * 2]);
        const int low = digit(name[at * 2 + 1]);

        if (high < 0 || low < 0) {
            return false;
        }

        key.digest[at] = static_cast<std::byte>(high << 4 | low);
    }

    name = name.substr(key.digest.size() * 2, name.size() - key.digest.size() * 2 - 4);

    // "-", the bytes of the program, "-", the options: digits alone, as CacheName writes them.
    for (uint32_t* const number : { &key.programBytes, &key.options }) {
        if (name.size() < 2 || name[0] != '-' || name[1] < '0' || name[1] > '9') {
            return false;
        }

        uint64_t value = 0;
        name.remove_prefix(1);

        for (; !name.empty() && name[0] >= '0' && name[0] <= '9' && value <= UINT32_MAX; name.remove_prefix(1)) {
            value = value * 10 + static_cast<uint64_t>(name[0] - '0');
        }

        if (value > UINT32_MAX) {
            return false;
        }

        *number = static_cast<uint32_t>(value);
    }

    return name.empty();
}

std::optional<std::span<const uint32_t>> TranslatedPrograms::Find(const ModernPrograms::ProgramName& program) {
    ModernPrograms::TranslateOptions options;
    // False for a name the library does not give: the choices alone, which is what such a file is translated with.
    ModernPrograms::OptionsOf(CHOICES, program, options);
    return this->Find(program, options);
}

std::optional<std::span<const uint32_t>> TranslatedPrograms::Find(const ModernPrograms::ProgramName& program, const ModernPrograms::TranslateOptions& options) {
    Worker& worker = *this->m_worker;

    {
        const std::lock_guard lock(worker.mutex);
        const auto found = std::find_if(worker.entries.begin(), worker.entries.end(),
            [&program, &options](const Worker::Entry& entry) { return entry.entry == program.entry && entry.stage == program.stage && entry.options == options && entry.container == program.container; });

        if (found != worker.entries.end()) {
            if (found->done) {
                return found->spirv;
            }

            const bool isStuck = worker.translatingSince && std::chrono::steady_clock::now() - *worker.translatingSince >= MOST_TRANSLATION;
            return isStuck ? std::optional(std::span<const uint32_t>()) : std::nullopt;
        }

        Worker::Entry& entry = worker.entries.emplace_back();
        entry.container = program.container;
        entry.entry = program.entry;
        entry.stage = program.stage;
        entry.options = options;

        // What the start translated is there at once: no draw goes without it for a frame.
        if (worker.pack) {
            const auto start = std::chrono::steady_clock::now();
            const ProgramPack::Found found = worker.pack->ReadEntry(FileName(entry.container, entry.stage), options.Key(), entry.entry, entry.stage, entry.spirv);
            const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            worker.counts.packMilliseconds += milliseconds;
            worker.counts.longestPackMilliseconds = std::max(worker.counts.longestPackMilliseconds, milliseconds);

            if (found == ProgramPack::Found::Words || found == ProgramPack::Found::Refused) {
                worker.counts.fromPack++;
                entry.done = true;
                return entry.spirv;
            }
        }

        worker.queue.push_back(&entry);
    }

    if (!this->m_thread.joinable()) {
        try {
            this->m_thread = std::thread([worker = this->m_worker] { worker->Run(); });
        } catch (const std::system_error&) {
            // The system has no more: a later start may.
            const std::lock_guard lock(worker.mutex);
            worker.queue.clear();
            worker.entries.back().done = true;
        }
    }

    worker.work.notify_one();
    return std::nullopt;
}

TranslatedPrograms::Counts TranslatedPrograms::GetCounts() const {
    const std::lock_guard lock(this->m_worker->mutex);
    return this->m_worker->counts;
}

std::string TranslatedPrograms::LastReason() const {
    const std::lock_guard lock(this->m_worker->mutex);
    return this->m_worker->lastReason;
}

void TranslatedPrograms::Worker::Run() {
    OpenFile file;
    std::unique_lock lock(this->mutex);

    while (true) {
        if (this->queue.empty()) {
            file = {};

            // Nothing more to translate for a while: the memory the translator kept goes back.
            if (!this->translate) {
                lock.unlock();
                ModernPrograms::ReleaseTranslatorMemory();
                lock.lock();
            }
        }

        this->work.wait(lock, [this] { return this->stop || !this->queue.empty(); });

        if (this->stop) {
            this->ended = true;
            this->changed.notify_all();
            return;
        }

        Entry& entry = *this->queue.front();
        this->queue.pop_front();
        Counts made;
        std::string reason;
        lock.unlock();
        const auto start = std::chrono::steady_clock::now();
        bool good = false;
        bool again = false;

        try {
            good = this->Make(file, entry, made, reason);
        } catch (const std::bad_alloc& error) {
            // That says nothing of the program: it is tried again once there may be memory.
            file = {};
            ModernPrograms::ReleaseTranslatorMemory();
            reason = error.what();
            again = ++entry.shortages < MOST_SHORTAGES;
        } catch (const std::exception& error) {
            file = {};
            reason = error.what();
        }

        if (again) {
            entry.spirv = {};
            lock.lock();
            this->lastReason = reason;
            this->queue.push_back(&entry);

            // The others first, which may need less: the thread waits once a round, not once a program.
            if (this->queue.front()->shortages >= entry.shortages) {
                this->work.wait_for(lock, AFTER_SHORTAGE, [this] { return this->stop; });
            }

            continue;
        }

        if (!good) {
            entry.spirv = {};
            made.refused++;
        }

        made.milliseconds += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        lock.lock();
        this->counts.files += made.files;
        this->counts.fromPack += made.fromPack;
        this->counts.translated += made.translated;
        this->counts.fromCache += made.fromCache;
        this->counts.written += made.written;
        this->counts.refused += made.refused;
        this->counts.milliseconds += made.milliseconds;
        this->lastReason = reason.empty() ? this->lastReason : reason;
        entry.done = true;
    }
}

bool TranslatedPrograms::Worker::Make(OpenFile& file, Entry& entry, Counts& made, std::string& reason) {
    const std::string name = FileName(entry.container, entry.stage);

    if (file.name != name) {
        file = {};
        file.name = name;
        file.there = this->read && this->read(name, MOST_FILE_BYTES, file.bytes);
        made.files += file.there;
        file.reason = file.there ? "" : "there is no such file";
        file.there = file.there && file.container.Open(file.bytes, &file.reason);
    }

    if (!file.there) {
        reason = file.reason;
        return false;
    }

    const LowPriority low;
    std::vector<std::byte> program;
    TranslationKey key;

    if (!file.container.Program(entry.entry, program, &reason)) {
        return false;
    }

    if (!ModernPrograms::KeyOf(program, entry.options, key)) {
        reason = "the entry holds no program";
        return false;
    }

    // The same program under another name, or of a file the pack knew otherwise.
    if (this->pack) {
        const ProgramPack::Found found = this->pack->Read(key, entry.stage, entry.spirv, &reason);

        if (found == ProgramPack::Found::Words || found == ProgramPack::Found::Refused) {
            made.fromPack++;
            return found == ProgramPack::Found::Words;
        }
    }

    if (ReadCacheFile(this->cacheFolder, key, entry.stage, entry.spirv)) {
        MarkUsed(this->cacheFolder + "\\" + CacheName(key));
        made.fromCache++;
        return true;
    }

    return this->MakeNew(program, key, entry, made, reason);
}

bool TranslatedPrograms::Worker::MakeNew(std::span<const std::byte> program, const TranslationKey& key, Entry& entry, Counts& made, std::string& reason) {
    {
        const std::lock_guard lock(this->mutex);

        if (this->stop) {
            reason = "the client ends";
            return false;
        }
    }

    ModernPrograms::Translation translation;

    {
        std::optional<TranslationMarker> marker;

        if (!this->cacheFolder.empty()) {
            MakeFolders(this->cacheFolder);
            marker.emplace(this->cacheFolder + "\\" + CacheName(key) + ".now", key.version);
        }

        if (marker && marker->WasLeft()) {
            reason = "a former start did not come to the end of it";
            return false;
        }

        struct Translating {
            explicit Translating(Worker& worker) : worker(worker) { worker.SetTranslating(true); }
            ~Translating() { this->worker.SetTranslating(false); }
            Worker& worker;
        } const translating(*this);

        if (!(this->translate ? this->translate(program, translation, &reason) : ModernPrograms::Translate(program, entry.options, translation, &reason))) {
            return false;
        }
    }

    if (translation.stage != entry.stage) {
        reason = "the program is for another stage";
        return false;
    }

    made.translated++;
    entry.spirv = std::move(translation.spirv);
    // Kept until the end: without the room the translator left to grow.
    entry.spirv.shrink_to_fit();
    made.written += this->WriteCache(key, entry.stage, entry.spirv);
    return true;
}

void TranslatedPrograms::Worker::SetTranslating(bool translating) {
    const std::lock_guard lock(this->mutex);
    this->translatingSince = translating ? std::optional(std::chrono::steady_clock::now()) : std::nullopt;
    this->changed.notify_all();
}

bool TranslatedPrograms::ReadCacheFile(const std::string& cacheFolder, const TranslationKey& key, Stage stage, std::vector<uint32_t>& spirv) {
    if (cacheFolder.empty()) {
        return false;
    }

    // Another client may put a new file in its place meanwhile: this one goes on with what it opened.
    const std::string name = cacheFolder + "\\" + CacheName(key);
    const HANDLE file = CreateFileA(name.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    CacheHeader header = {};
    LARGE_INTEGER size = {};
    DWORD read = 0;
    bool right = GetFileSizeEx(file, &size) && ::ReadFile(file, &header, sizeof(header), &read, nullptr) && read == sizeof(header) && header.words && header.words <= MOST_WORDS
        && size.QuadPart == static_cast<LONGLONG>(sizeof(header) + header.words * sizeof(uint32_t));

    if (right) {
        spirv.resize(header.words);
        const DWORD bytes = static_cast<DWORD>(spirv.size() * sizeof(uint32_t));
        right = ::ReadFile(file, spirv.data(), bytes, &read, nullptr) && read == bytes;
    }

    CloseHandle(file);

    if (right) {
        // The header these words must have, to the byte: it says the key, the stage, the versions and the hash.
        const CacheHeader expected = MakeHeader(key, stage, spirv);
        right = memcmp(&header, &expected, sizeof(header)) == 0 && spirv[0] == spv::MagicNumber;
    }

    if (!right) {
        spirv.clear();
    }

    return right;
}

bool TranslatedPrograms::Worker::WriteCache(const TranslationKey& key, Stage stage, std::span<const uint32_t> spirv) {
    if (this->cacheFolder.empty() || spirv.empty() || spirv.size() > MOST_WORDS) {
        return false;
    }

    if (!this->cleaned) {
        this->cleaned = true;
        DeleteUnused(this->cacheFolder);
    }

    const CacheHeader header = MakeHeader(key, stage, spirv);
    std::vector<std::byte> bytes(sizeof(header) + spirv.size_bytes());
    memcpy(bytes.data(), &header, sizeof(header));
    memcpy(bytes.data() + sizeof(header), spirv.data(), spirv.size_bytes());
    return WriteWholeFile(this->cacheFolder + "\\" + CacheName(key), bytes.data(), bytes.size());
}

} // namespace GxVk
