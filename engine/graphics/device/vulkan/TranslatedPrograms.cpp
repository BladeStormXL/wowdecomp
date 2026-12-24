#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <windows.h>
#include <ankerl/unordered_dense.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/vulkan/WholeFile.h"

namespace GxVk {

using ModernPrograms::Stage;
using ModernPrograms::TranslationKey;

namespace {

/// The one form our draws of many records ask for.
constexpr ModernPrograms::TranslateOptions OPTIONS = { ModernPrograms::RecordForm::NumberedByDraw };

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
/// The largest known module has a tenth of it: a file that says more is damaged.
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

/// Makes a folder and those it is in.
void MakeFolders(const std::string& folder) {
    for (size_t at = folder.find_first_of("\\/"); at != std::string::npos; at = folder.find_first_of("\\/", at + 1)) {
        CreateDirectoryA(folder.substr(0, at).c_str(), nullptr);
    }

    CreateDirectoryA(folder.c_str(), nullptr);
}

} // namespace

/** The file the thread read last: a map asks for several programs of the same one. */
struct TranslatedPrograms::OpenFile {
    std::string name;
    bool there = false;
    std::vector<std::byte> bytes;
    ModernPrograms::Container container;
    std::string reason;
};

TranslatedPrograms::TranslatedPrograms(ReadFile read, std::string cacheFolder) : m_read(std::move(read)), m_cacheFolder(std::move(cacheFolder)) {}

TranslatedPrograms::~TranslatedPrograms() {
    {
        const std::lock_guard lock(this->m_mutex);
        this->m_stop = true;
    }

    this->m_work.notify_one();

    if (this->m_thread.joinable()) {
        this->m_thread.join();
    }
}

std::string TranslatedPrograms::FileName(std::string_view container, Stage stage) {
    return std::string(stage == Stage::Vertex ? "Shaders\\Vertex\\dx_6_0\\" : "Shaders\\Pixel\\dx_6_0\\").append(container).append(".bls");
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

std::optional<std::span<const uint32_t>> TranslatedPrograms::Find(const ModernPrograms::GroundProgram& program) {
    {
        const std::lock_guard lock(this->m_mutex);
        const auto found = std::find_if(this->m_entries.begin(), this->m_entries.end(),
            [&program](const Entry& entry) { return entry.entry == program.entry && entry.stage == program.stage && entry.container == program.container; });

        if (found != this->m_entries.end()) {
            return found->done ? std::optional(std::span<const uint32_t>(found->spirv)) : std::nullopt;
        }

        Entry& entry = this->m_entries.emplace_back();
        entry.container = program.container;
        entry.entry = program.entry;
        entry.stage = program.stage;
        this->m_queue.push_back(&entry);
    }

    if (!this->m_thread.joinable()) {
        this->m_thread = std::thread([this] { this->Run(); });
    }

    this->m_work.notify_one();
    return std::nullopt;
}

TranslatedPrograms::Counts TranslatedPrograms::GetCounts() const {
    const std::lock_guard lock(this->m_mutex);
    return this->m_counts;
}

std::string TranslatedPrograms::LastReason() const {
    const std::lock_guard lock(this->m_mutex);
    return this->m_lastReason;
}

void TranslatedPrograms::Run() {
    // No draw ever waits for it.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    OpenFile file;
    std::unique_lock lock(this->m_mutex);

    while (true) {
        if (this->m_queue.empty()) {
            file = {};
        }

        this->m_work.wait(lock, [this] { return this->m_stop || !this->m_queue.empty(); });

        if (this->m_stop) {
            return;
        }

        Entry& entry = *this->m_queue.front();
        this->m_queue.pop_front();
        Counts counts = this->m_counts;
        std::string reason;
        lock.unlock();
        const auto start = std::chrono::steady_clock::now();

        if (!this->Make(file, entry, counts, reason)) {
            entry.spirv.clear();
            counts.refused++;
        }

        counts.milliseconds += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        lock.lock();
        this->m_counts = counts;
        this->m_lastReason = reason.empty() ? this->m_lastReason : reason;
        entry.done = true;
    }
}

bool TranslatedPrograms::Make(OpenFile& file, Entry& entry, Counts& counts, std::string& reason) const {
    const std::string name = FileName(entry.container, entry.stage);

    if (file.name != name) {
        file = {};
        file.name = name;
        file.there = this->m_read && this->m_read(name, file.bytes);
        counts.files += file.there;
        file.reason = file.there ? "" : "there is no such file";
        file.there = file.there && file.container.Open(file.bytes, &file.reason);
    }

    if (!file.there) {
        reason = file.reason;
        return false;
    }

    std::vector<std::byte> program;
    TranslationKey key;

    if (!file.container.Program(entry.entry, program, &reason)) {
        return false;
    }

    if (!ModernPrograms::KeyOf(program, OPTIONS, key)) {
        reason = "the entry holds no program";
        return false;
    }

    if (this->ReadCache(key, entry.stage, entry.spirv)) {
        counts.fromCache++;
        return true;
    }

    ModernPrograms::Translation translation;

    if (!ModernPrograms::Translate(program, OPTIONS, translation, &reason)) {
        return false;
    }

    if (translation.stage != entry.stage) {
        reason = "the program is for another stage";
        return false;
    }

    counts.translated++;
    entry.spirv = std::move(translation.spirv);
    // Kept until the end: without the room the translator left to grow.
    entry.spirv.shrink_to_fit();
    counts.written += this->WriteCache(key, entry.stage, entry.spirv);
    return true;
}

bool TranslatedPrograms::ReadCache(const TranslationKey& key, Stage stage, std::vector<uint32_t>& spirv) const {
    if (this->m_cacheFolder.empty()) {
        return false;
    }

    // Another client may put a new file in its place meanwhile: this one goes on with what it opened.
    const HANDLE file = CreateFileA((this->m_cacheFolder + "\\" + CacheName(key)).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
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

bool TranslatedPrograms::WriteCache(const TranslationKey& key, Stage stage, std::span<const uint32_t> spirv) const {
    if (this->m_cacheFolder.empty() || spirv.empty() || spirv.size() > MOST_WORDS) {
        return false;
    }

    MakeFolders(this->m_cacheFolder);
    const CacheHeader header = MakeHeader(key, stage, spirv);
    std::vector<std::byte> bytes(sizeof(header) + spirv.size_bytes());
    memcpy(bytes.data(), &header, sizeof(header));
    memcpy(bytes.data() + sizeof(header), spirv.data(), spirv.size_bytes());
    return WriteWholeFile(this->m_cacheFolder + "\\" + CacheName(key), bytes.data(), bytes.size());
}

} // namespace GxVk
