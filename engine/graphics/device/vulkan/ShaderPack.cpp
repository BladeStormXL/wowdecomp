#include <algorithm>
#include <cstring>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
#include <windows.h>
#include "engine/graphics/device/vulkan/ShaderPack.h"
#include "engine/graphics/device/vulkan/WholeFile.h"

namespace GxVk {

using BytesHash = ankerl::unordered_dense::hash<std::string_view>;

static const char s_magic[8] = { 'G', 'X', 'V', 'K', 'P', 'A', 'C', 'K' };

/// Raise it when the layout of the file changes.
static const uint32_t s_formatVersion = 2;

struct ShaderPack::Header {
    char magic[8];
    uint32_t format;
    uint32_t translator;
    /// The version of the hash function: another one finds none of the programs.
    uint64_t hashFormat;
    /// The size of the file, this header included.
    uint64_t bytes;
    uint32_t count;
    uint32_t reserved;
    uint64_t recordsHash;
};

struct ShaderPack::Record {
    enum Flags : uint32_t {
        FLAG_PIXEL = 1,
        FLAG_KILLS = 2,
        /// The words are the reason, as text.
        FLAG_REFUSED = 4,
    };

    uint64_t hash;
    uint32_t size;
    uint32_t flags;
    uint32_t inputs;
    uint32_t samplers;
    uint32_t cubeSamplers;
    uint32_t volumeSamplers;
    uint32_t floatRows;
    /// The place of the words after the records, in words of 4 bytes, and their size in bytes.
    uint32_t offset;
    uint32_t bytes;
    /// TranslateOptions::Key.
    uint32_t options;
    uint64_t floatReads[4];
    uint64_t wordsHash;
};

static uint64_t HashBytes(const void* data, size_t bytes) {
    return BytesHash()(std::string_view(static_cast<const char*>(data), bytes));
}

static size_t PaddedBytes(size_t bytes) {
    return (bytes + 3) & ~static_cast<size_t>(3);
}

ShaderPack& GetShaderPack() {
    static ShaderPack s_pack;
    return s_pack;
}

ShaderPack::~ShaderPack() {
    this->Unmap();
}

ShaderPack::Key ShaderPack::MakeKey(const uint8_t* code, size_t size, const TranslateOptions& options) {
    // The first word of a vertex program is 0xFFFE and its version. An option of the other stage changes nothing: it must not
    // make a second copy.
    const bool vertex = size >= 4 && code[2] == 0xFE && code[3] == 0xFF;
    TranslateOptions used = options;

    if (vertex) {
        used.alphaTest = false;
    } else {
        used.clipPlanes = 0;
    }

    return { HashBytes(code, size), static_cast<uint32_t>(size), used.Key() };
}

ShaderPack::Key ShaderPack::KeyOf(const Record& record) {
    return { record.hash, record.size, record.options };
}

ShaderPack::Record ShaderPack::MakeRecord(const Key& key, const Added& added) {
    const Translation& translation = added.translation;
    const bool refused = translation.spirv.empty();
    const void* words = refused ? static_cast<const void*>(added.error.data()) : translation.spirv.data();

    Record record = {};
    record.hash = key.hash;
    record.size = key.size;
    record.flags = (translation.pixel ? Record::FLAG_PIXEL : 0) | (translation.kills ? Record::FLAG_KILLS : 0) | (refused ? Record::FLAG_REFUSED : 0);
    record.inputs = translation.inputs;
    record.samplers = translation.samplers;
    record.cubeSamplers = translation.cubeSamplers;
    record.volumeSamplers = translation.volumeSamplers;
    record.floatRows = translation.floatRows;
    record.options = key.options;
    std::copy(translation.floatReads.begin(), translation.floatReads.end(), record.floatReads);
    record.bytes = static_cast<uint32_t>(refused ? added.error.size() : translation.spirv.size() * sizeof(uint32_t));
    record.wordsHash = HashBytes(words, record.bytes);
    return record;
}

const uint8_t* ShaderPack::WordsOf(const Record& record) const {
    return reinterpret_cast<const uint8_t*>(this->m_records + this->m_count) + static_cast<size_t>(record.offset) * sizeof(uint32_t);
}

ShaderPack::State ShaderPack::Open(const char* file) {
    std::unique_lock<std::shared_mutex> fileLock(this->m_fileLock);
    this->Unmap();
    this->m_fileName = file;
    const State state = this->Map();

    if (state != State::Ready) {
        this->Unmap();
    }

    return state;
}

ShaderPack::State ShaderPack::Map() {
    const HANDLE file = CreateFileA(this->m_fileName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return State::Missing;
    }

    LARGE_INTEGER size = {};

    if (GetFileSizeEx(file, &size) && size.QuadPart >= static_cast<LONGLONG>(sizeof(Header))) {
        // The view keeps the file open once both handles are closed.
        if (const HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr)) {
            this->m_file = static_cast<const uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
            CloseHandle(mapping);
        }
    }

    CloseHandle(file);

    if (!this->m_file) {
        return State::Damaged;
    }

    this->m_bytes = static_cast<size_t>(size.QuadPart);
    const Header& header = *reinterpret_cast<const Header*>(this->m_file);

    if (memcmp(header.magic, s_magic, sizeof(s_magic)) != 0) {
        return State::Damaged;
    }

    if (header.format != s_formatVersion || header.translator != TRANSLATOR_VERSION || header.hashFormat != BytesHash::format_id) {
        return State::OtherVersion;
    }

    const size_t bytes = this->m_bytes - sizeof(Header);
    const Record* records = reinterpret_cast<const Record*>(this->m_file + sizeof(Header));

    if (header.bytes != this->m_bytes || header.count > bytes / sizeof(Record) || HashBytes(records, header.count * sizeof(Record)) != header.recordsHash) {
        return State::Damaged;
    }

    const size_t wordBytes = bytes - header.count * sizeof(Record);

    for (const Record& record : std::span<const Record>(records, header.count)) {
        const size_t start = static_cast<size_t>(record.offset) * sizeof(uint32_t);

        if (start > wordBytes || record.bytes > wordBytes - start) {
            return State::Damaged;
        }
    }

    this->m_records = records;
    this->m_count = header.count;
    return State::Ready;
}

void ShaderPack::Unmap() {
    if (this->m_file) {
        UnmapViewOfFile(this->m_file);
    }

    this->m_file = nullptr;
    this->m_bytes = 0;
    this->m_records = nullptr;
    this->m_count = 0;
}

bool ShaderPack::Find(const Key& key, Translation& translation, std::string* error, bool& translated) const {
    const Record* end = this->m_records + this->m_count;
    const Record* record = std::lower_bound(this->m_records, end, key, [](const Record& a, const Key& b) { return KeyOf(a) < b; });

    if (record == end || KeyOf(*record) != key) {
        return false;
    }

    const uint8_t* words = this->WordsOf(*record);

    if (HashBytes(words, record->bytes) != record->wordsHash) {
        return false;
    }

    translated = !(record->flags & Record::FLAG_REFUSED);
    translation = Translation();

    if (error) {
        error->assign(reinterpret_cast<const char*>(words), translated ? 0 : record->bytes);
    }

    if (translated) {
        const uint32_t* spirv = reinterpret_cast<const uint32_t*>(words);
        translation.spirv.assign(spirv, spirv + record->bytes / sizeof(uint32_t));
        translation.pixel = (record->flags & Record::FLAG_PIXEL) != 0;
        translation.inputs = record->inputs;
        translation.samplers = record->samplers;
        translation.cubeSamplers = record->cubeSamplers;
        translation.volumeSamplers = record->volumeSamplers;
        translation.floatRows = record->floatRows;
        std::copy(std::begin(record->floatReads), std::end(record->floatReads), translation.floatReads.begin());
        translation.kills = (record->flags & Record::FLAG_KILLS) != 0;
    }

    return true;
}

std::vector<uint32_t> ShaderPack::Module(uint64_t wordsHash) {
    const std::shared_lock<std::shared_mutex> fileLock(this->m_fileLock);

    for (const Record& record : std::span<const Record>(this->m_records, this->m_count)) {
        const void* words = this->WordsOf(record);

        if (record.wordsHash == wordsHash && !(record.flags & Record::FLAG_REFUSED) && HashBytes(words, record.bytes) == wordsHash) {
            std::vector<uint32_t> module(record.bytes / sizeof(uint32_t));
            memcpy(module.data(), words, record.bytes);
            return module;
        }
    }

    const std::lock_guard<std::mutex> lock(this->m_addedLock);
    const auto added = std::ranges::find_if(this->m_added, [wordsHash](const auto& one) { return one.second->wordsHash == wordsHash; });
    return added == this->m_added.end() ? std::vector<uint32_t>() : added->second->translation.spirv;
}

const ShaderPack::Added& ShaderPack::Keep(const Key& key, const uint8_t* code, size_t size, const TranslateOptions& options) {
    {
        std::lock_guard<std::mutex> lock(this->m_addedLock);
        const auto found = this->m_added.find(key);

        if (found != this->m_added.end()) {
            return *found->second;
        }
    }

    auto added = std::make_unique<Added>();

    if (!GxVk::Translate(code, size, options, added->translation, &added->error)) {
        added->translation = Translation();
    }

    // Kept until the end: without the room the emitter left to grow.
    added->translation.spirv.shrink_to_fit();
    added->wordsHash = HashBytes(added->translation.spirv.data(), added->translation.spirv.size() * sizeof(uint32_t));

    std::lock_guard<std::mutex> lock(this->m_addedLock);
    return *this->m_added.try_emplace(key, std::move(added)).first->second;
}

bool ShaderPack::Translate(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error) {
    std::shared_lock<std::shared_mutex> fileLock(this->m_fileLock);

    if (this->m_fileName.empty()) {
        return GxVk::Translate(code, size, options, translation, error);
    }

    const Key key = MakeKey(code, size, options);
    bool translated;

    if (this->Find(key, translation, error, translated)) {
        return translated;
    }

    const Added& added = this->Keep(key, code, size, options);
    translation = added.translation;

    if (error) {
        *error = added.error;
    }

    return !translation.spirv.empty();
}

bool ShaderPack::Want(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error) {
    {
        std::shared_lock<std::shared_mutex> fileLock(this->m_fileLock);
        const Key key = MakeKey(code, size, options);
        bool translated;

        if (this->Find(key, translation, error, translated)) {
            std::lock_guard<std::mutex> lock(this->m_addedLock);
            this->m_wanted.insert(key);
            return translated;
        }
    }

    return this->Translate(code, size, options, translation, error);
}

void ShaderPack::StartAgain() {
    std::unique_lock<std::shared_mutex> fileLock(this->m_fileLock);

    for (const Key& key : this->m_wanted) {
        auto added = std::make_unique<Added>();
        bool translated;

        if (this->Find(key, added->translation, &added->error, translated)) {
            added->wordsHash = HashBytes(added->translation.spirv.data(), added->translation.spirv.size() * sizeof(uint32_t));
            this->m_added.try_emplace(key, std::move(added));
        }
    }

    this->m_wanted.clear();
    this->Unmap();
}

void ShaderPack::Close() {
    std::unique_lock<std::shared_mutex> fileLock(this->m_fileLock);
    this->m_added.clear();
    this->m_wanted.clear();
    this->m_fileName.clear();
    this->Unmap();
}

ShaderPack::Contents ShaderPack::Describe() {
    std::shared_lock<std::shared_mutex> fileLock(this->m_fileLock);
    std::lock_guard<std::mutex> lock(this->m_addedLock);
    Contents contents;
    ankerl::unordered_dense::set<std::pair<uint64_t, uint32_t>> programs;

    for (const Record& record : std::span<const Record>(this->m_records, this->m_count)) {
        if (!this->m_added.contains(KeyOf(record))) {
            programs.emplace(record.hash, record.size);
            contents.modules++;
            contents.refused += (record.flags & Record::FLAG_REFUSED) != 0;
        }
    }

    for (const auto& [key, added] : this->m_added) {
        programs.emplace(key.hash, key.size);
        contents.modules++;
        contents.refused += added->translation.spirv.empty();
        contents.added++;
    }

    contents.programs = static_cast<uint32_t>(programs.size());
    contents.bytes = this->m_bytes;
    return contents;
}

const Translation* ShaderPack::Add(const uint8_t* code, size_t size, const TranslateOptions& options, std::string* error) {
    std::shared_lock<std::shared_mutex> fileLock(this->m_fileLock);
    const Added& added = this->Keep(MakeKey(code, size, options), code, size, options);

    if (error) {
        *error = added.error;
    }

    return added.translation.spirv.empty() ? nullptr : &added.translation;
}

bool ShaderPack::Save() {
    std::unique_lock<std::shared_mutex> fileLock(this->m_fileLock);

    if (this->m_added.empty() || this->m_fileName.empty()) {
        return true;
    }

    struct Entry {
        Record record;
        const void* words;
    };

    std::vector<Entry> entries;
    entries.reserve(this->m_count + this->m_added.size());

    for (const Record& record : std::span<const Record>(this->m_records, this->m_count)) {
        // One that was found damaged was translated again.
        if (!this->m_added.contains(KeyOf(record))) {
            entries.push_back({ record, this->WordsOf(record) });
        }
    }

    for (const auto& [key, added] : this->m_added) {
        const Record record = MakeRecord(key, *added);
        entries.push_back({ record, record.flags & Record::FLAG_REFUSED ? static_cast<const void*>(added->error.data()) : added->translation.spirv.data() });
    }

    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return KeyOf(a.record) < KeyOf(b.record); });

    size_t wordBytes = 0;

    for (Entry& entry : entries) {
        entry.record.offset = static_cast<uint32_t>(wordBytes / sizeof(uint32_t));
        wordBytes += PaddedBytes(entry.record.bytes);
    }

    const size_t recordBytes = entries.size() * sizeof(Record);
    const size_t bytes = sizeof(Header) + recordBytes + wordBytes;
    const auto file = std::make_unique_for_overwrite<uint8_t[]>(bytes);
    Record* records = reinterpret_cast<Record*>(file.get() + sizeof(Header));
    uint8_t* words = file.get() + sizeof(Header) + recordBytes;

    for (size_t i = 0; i < entries.size(); i++) {
        const Record& record = entries[i].record;
        uint8_t* at = words + static_cast<size_t>(record.offset) * sizeof(uint32_t);
        records[i] = record;
        memcpy(at, entries[i].words, record.bytes);
        memset(at + record.bytes, 0, PaddedBytes(record.bytes) - record.bytes);
    }

    Header header = {};
    memcpy(header.magic, s_magic, sizeof(s_magic));
    header.format = s_formatVersion;
    header.translator = TRANSLATOR_VERSION;
    header.hashFormat = BytesHash::format_id;
    header.bytes = bytes;
    header.count = static_cast<uint32_t>(entries.size());
    header.recordsHash = HashBytes(records, recordBytes);
    memcpy(file.get(), &header, sizeof(header));

    // A mapped file cannot be replaced; when another client maps it, this one gives up.
    this->Unmap();
    const bool replaced = WriteWholeFile(this->m_fileName, file.get(), bytes);
    const bool ready = this->Map() == State::Ready;

    if (!ready) {
        this->Unmap();
    }

    if (replaced && ready) {
        this->m_added.clear();
    }

    return replaced;
}

} // namespace GxVk
