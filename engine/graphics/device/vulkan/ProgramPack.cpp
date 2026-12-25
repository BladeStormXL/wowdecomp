#include "engine/graphics/device/vulkan/ProgramPack.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <type_traits>
#include <windows.h>
#include <spirv/unified1/spirv.hpp11>
#include <zlib.h>

namespace GxVk {

using ModernPrograms::Stage;
using ModernPrograms::TranslationKey;

namespace {

constexpr std::array<char, 8> PACK_MAGIC = { 'G', 'X', 'V', 'K', 'P', 'R', 'G', 'S' };
/// Raise it when the layout of the file changes.
constexpr uint32_t PACK_FORMAT = 2;
/// The header is written twice, in turn: the one that was not being written when a writer ended is whole.
constexpr uint64_t HEADER_PLACES[2] = { 0, 128 };
/// Where the first module is.
constexpr uint64_t FIRST_BYTE = 256;
/// The words of a record are the reason of a refusal, as text, not deflated.
constexpr uint8_t FLAG_REFUSED = 1;
/// In the word of a source that says how it stands.
constexpr uint32_t SOURCE_COMPLETE = 1;
constexpr uint32_t SOURCE_DAMAGED = 2;
/// What a source takes in the index beside its name and its entries: the count of the bytes of its name, the options, the
/// stage, how it stands, the size of the file and the count of its entries, then the hash of the tables and what was seen.
constexpr size_t SOURCE_FIXED_BYTES = 6 * sizeof(uint32_t) + 2 * sizeof(uint64_t);

uint64_t HashBytes(const void* data, size_t bytes) {
    return ankerl::unordered_dense::detail::hash_bytes(data, bytes);
}

/// zlib reads and writes bytes as unsigned char.
const unsigned char* ZlibBytes(const void* bytes) {
    return static_cast<const unsigned char*>(bytes);
}

unsigned char* ZlibBytes(void* bytes) {
    return static_cast<unsigned char*>(bytes);
}

size_t Padded(size_t bytes) {
    return (bytes + 3) & ~static_cast<size_t>(3);
}

double SecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/** Reads the parts of an index one after the other, and says so when they end too early. */
class IndexReader {
    public:
    explicit IndexReader(std::span<const std::byte> bytes) : m_bytes(bytes) {}

    bool Take(void* data, size_t bytes) {
        if (bytes > this->m_bytes.size()) {
            return false;
        }

        memcpy(data, this->m_bytes.data(), bytes);
        this->m_bytes = this->m_bytes.subspan(bytes);
        return true;
    }

    bool Word(uint32_t& word) { return this->Take(&word, sizeof(word)); }
    size_t Left() const { return this->m_bytes.size(); }

    private:
    std::span<const std::byte> m_bytes;
};

void Put(std::vector<std::byte>& index, const void* data, size_t bytes) {
    const size_t at = index.size();
    index.resize(at + bytes);
    memcpy(index.data() + at, data, bytes);
}

void PutWord(std::vector<std::byte>& index, uint32_t word) {
    Put(index, &word, sizeof(word));
}

} // namespace

struct ProgramPack::Header {
    std::array<char, 8> magic;
    uint32_t format;
    uint32_t translator;
    /// The version of the hash function: another one finds every part damaged.
    uint64_t hashFormat;
    /// Of the two headers, the one that counts has the larger.
    uint64_t sequence;
    uint64_t indexOffset;
    uint64_t indexBytes;
    uint32_t records;
    uint32_t sources;
    uint64_t indexHash;
    /// Of all that stands before it.
    uint64_t hash;
};

struct ProgramPack::Record {
    ModernPrograms::ProgramDigest digest;
    uint32_t programBytes;
    uint32_t options;
    /// Where the module is in the file, and how many bytes it takes there.
    uint64_t offset;
    uint32_t packedBytes;
    /// What it inflates to.
    uint32_t bytes;
    /// Of the inflated bytes.
    uint64_t wordsHash;
    uint8_t stage;
    uint8_t flags;
    uint16_t unused;
    uint32_t unused2;
};

static_assert(std::is_trivially_copyable_v<ProgramPack::Stamp>);

uint64_t ProgramPack::KeyHash::operator()(const TranslationKey& key) const noexcept {
    uint64_t parts[3] = {};
    memcpy(parts, key.digest.data(), sizeof(key.digest));
    parts[2] = static_cast<uint64_t>(key.programBytes) << 32 | key.options;
    return HashBytes(parts, sizeof(parts));
}

ProgramPack::ProgramPack(int32_t deflateLevel) : m_deflateLevel(std::clamp(deflateLevel, 1, 9)) {
    static_assert(sizeof(Header) == 72 && sizeof(Record) == 56 && std::is_trivially_copyable_v<Header> && std::is_trivially_copyable_v<Record>);
}

ProgramPack::~ProgramPack() {
    this->Close();
}

std::string ProgramPack::SourceName(std::string_view file) {
    std::string name(file);
    std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c == '/' ? '\\' : c; });
    return name;
}

bool ProgramPack::ReadAt(uint64_t offset, void* data, size_t bytes) const {
    OVERLAPPED place = {};
    place.Offset = static_cast<DWORD>(offset);
    place.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD read = 0;
    return this->m_file && bytes <= UINT32_MAX && ReadFile(this->m_file, data, static_cast<DWORD>(bytes), &read, &place) && read == bytes;
}

bool ProgramPack::WriteAt(uint64_t offset, const void* data, size_t bytes) {
    OVERLAPPED place = {};
    place.Offset = static_cast<DWORD>(offset);
    place.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD written = 0;
    return this->m_writeFile && bytes <= UINT32_MAX && offset + bytes <= this->m_writeLimit && WriteFile(this->m_writeFile, data, static_cast<DWORD>(bytes), &written, &place) && written == bytes;
}

void ProgramPack::Forget() {
    this->m_records.clear();
    this->m_byKey.clear();
    this->m_sources.clear();
    this->m_note.clear();
    this->m_tail = FIRST_BYTE;
    this->m_indexBytes = 0;
    this->m_sequence = 0;
    this->m_writtenRecords = 0;
}

ProgramPack::State ProgramPack::Open(const std::string& file) {
    const std::unique_lock lock(this->m_lock);

    if (this->m_writeFile) {
        CloseHandle(this->m_writeFile);
        this->m_writeFile = nullptr;
    }

    this->m_fileName = file;
    this->m_open = true;
    this->m_changed = false;
    this->m_failed = false;
    this->m_sources.clear();
    return this->Load();
}

ProgramPack::State ProgramPack::Load() {
    // What was known of the files of the game stays known of those the file still describes the same.
    const std::vector<Held> before = std::move(this->m_sources);
    this->Forget();

    if (this->m_file) {
        CloseHandle(this->m_file);
        this->m_file = nullptr;
    }

    // A writer, of this client or of another, goes on while this one reads.
    const HANDLE file = CreateFileA(this->m_fileName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return State::Missing;
    }

    this->m_file = file;
    LARGE_INTEGER size = {};

    if (!GetFileSizeEx(file, &size)) {
        return State::Damaged;
    }

    const uint64_t fileBytes = static_cast<uint64_t>(size.QuadPart);
    Header headers[2] = {};
    bool whole[2] = {};
    bool otherVersion = false;

    for (uint32_t place = 0; place < 2; place++) {
        Header& header = headers[place];
        whole[place] = this->ReadAt(HEADER_PLACES[place], &header, sizeof(header)) && header.magic == PACK_MAGIC && header.hash == HashBytes(&header, offsetof(Header, hash));

        if (whole[place] && (header.format != PACK_FORMAT || header.translator != ModernPrograms::VERSION || header.hashFormat != ankerl::unordered_dense::hash<std::string_view>::format_id)) {
            whole[place] = false;
            otherVersion = true;
        }

        whole[place] = whole[place] && header.indexOffset >= FIRST_BYTE && header.indexOffset <= fileBytes && header.indexBytes <= fileBytes - header.indexOffset && header.indexBytes <= UINT32_MAX
            && header.records <= header.indexBytes / sizeof(Record);
    }

    // The later one first; the other one when the index of the later one is not what its header says.
    uint32_t order[2] = { 0, 1 };

    if (whole[1] && (!whole[0] || headers[1].sequence > headers[0].sequence)) {
        std::swap(order[0], order[1]);
    }

    for (const uint32_t place : order) {
        if (!whole[place]) {
            continue;
        }

        const Header& header = headers[place];
        std::vector<std::byte> index(static_cast<size_t>(header.indexBytes));

        if (!this->ReadAt(header.indexOffset, index.data(), index.size()) || HashBytes(index.data(), index.size()) != header.indexHash) {
            continue;
        }

        IndexReader reader(index);
        std::vector<Record> records(header.records);
        bool right = reader.Take(records.data(), records.size() * sizeof(Record));

        for (const Record& record : records) {
            right = right && record.offset >= FIRST_BYTE && record.offset <= header.indexOffset && record.packedBytes <= header.indexOffset - record.offset && record.bytes <= MOST_WORDS * sizeof(uint32_t);
        }

        // A source takes its fixed words at least.
        right = right && header.sources <= reader.Left() / SOURCE_FIXED_BYTES;
        std::vector<Held> sources(right ? header.sources : 0);

        for (Held& held : sources) {
            Source& source = held.source;
            uint32_t nameBytes = 0;
            uint32_t stage = 0;
            uint32_t complete = 0;
            uint32_t entries = 0;
            right = right && reader.Word(nameBytes) && nameBytes <= reader.Left();

            if (!right) {
                break;
            }

            source.file.resize(nameBytes);
            std::array<char, 4> padding;
            right = reader.Take(source.file.data(), nameBytes) && reader.Take(padding.data(), Padded(nameBytes) - nameBytes) && reader.Word(source.options) && reader.Word(stage) && reader.Word(complete)
                && reader.Word(source.stamp.fileBytes) && reader.Take(&source.stamp.tablesHash, sizeof(source.stamp.tablesHash)) && reader.Take(&source.seen, sizeof(source.seen)) && reader.Word(entries) && entries <= reader.Left() / sizeof(uint32_t);

            if (!right) {
                break;
            }

            source.stage = static_cast<Stage>(stage);
            source.complete = (complete & SOURCE_COMPLETE) != 0;
            source.damaged = (complete & SOURCE_DAMAGED) != 0;
            source.entries.resize(entries);
            reader.Take(source.entries.data(), entries * sizeof(uint32_t));
            right = std::all_of(source.entries.begin(), source.entries.end(), [&](uint32_t record) { return record == NO_RECORD || record < records.size(); });
        }

        uint32_t noteBytes = 0;
        right = right && reader.Word(noteBytes) && noteBytes == reader.Left();
        std::vector<std::byte> note(right ? noteBytes : 0);
        reader.Take(note.data(), note.size());

        if (!right) {
            continue;
        }

        this->m_records = std::move(records);
        this->m_note = std::move(note);
        this->m_sources = std::move(sources);
        this->m_byKey.reserve(this->m_records.size());

        for (uint32_t at = 0; at < this->m_records.size(); at++) {
            const Record& record = this->m_records[at];
            this->m_byKey[{ record.digest, record.programBytes, record.options, ModernPrograms::VERSION }] = at;
        }

        for (Held& held : this->m_sources) {
            const auto same = std::find_if(before.begin(), before.end(), [&](const Held& old) { return old.source.file == held.source.file && old.source.options == held.source.options; });
            held.kept = same != before.end() && same->kept && same->source.stamp == held.source.stamp;
        }

        this->m_tail = header.indexOffset + header.indexBytes;
        this->m_indexBytes = header.indexBytes;
        this->m_sequence = header.sequence;
        this->m_writtenRecords = static_cast<uint32_t>(this->m_records.size());
        return State::Ready;
    }

    return otherVersion ? State::OtherVersion : State::Damaged;
}

void ProgramPack::Close() {
    const std::unique_lock lock(this->m_lock);

    for (void** file : { &this->m_file, &this->m_writeFile }) {
        if (*file) {
            CloseHandle(*file);
            *file = nullptr;
        }
    }

    this->Forget();
    this->m_open = false;
    this->m_changed = false;
    this->m_failed = false;
    this->m_fileName.clear();
}

bool ProgramPack::IsOpen() const {
    const std::shared_lock lock(this->m_lock);
    return this->m_open;
}

uint32_t ProgramPack::RecordOf(const TranslationKey& key) const {
    const std::shared_lock lock(this->m_lock);
    const auto found = key.version == ModernPrograms::VERSION ? this->m_byKey.find(key) : this->m_byKey.end();
    return found == this->m_byKey.end() ? NO_RECORD : found->second;
}

bool ProgramPack::Has(const TranslationKey& key) const {
    return this->RecordOf(key) != NO_RECORD;
}

bool ProgramPack::HasWritten(const TranslationKey& key) const {
    const std::shared_lock lock(this->m_lock);
    const auto found = key.version == ModernPrograms::VERSION ? this->m_byKey.find(key) : this->m_byKey.end();
    return found != this->m_byKey.end() && found->second < this->m_writtenRecords;
}

ProgramPack::Found ProgramPack::ReadRecord(const Record& record, Stage stage, std::vector<uint32_t>& words, std::string* reason) const {
    words.clear();
    std::vector<unsigned char> packed(record.packedBytes);

    if (!this->ReadAt(record.offset, packed.data(), packed.size())) {
        return Found::Damaged;
    }

    if (record.flags & FLAG_REFUSED) {
        if (record.bytes != record.packedBytes || HashBytes(packed.data(), packed.size()) != record.wordsHash) {
            return Found::Damaged;
        }

        if (reason) {
            reason->assign(packed.begin(), packed.end());
        }

        return Found::Refused;
    }

    if (!record.bytes || record.bytes % sizeof(uint32_t) || static_cast<Stage>(record.stage) != stage) {
        return Found::Damaged;
    }

    words.resize(record.bytes / sizeof(uint32_t));
    uLongf inflated = record.bytes;
    const int32_t result = uncompress(ZlibBytes(words.data()), &inflated, packed.data(), static_cast<uLong>(packed.size()));

    // Without memory the module is not known to be damaged: it is as if it were not there, this time.
    if (result == Z_MEM_ERROR) {
        words.clear();
        return Found::Missing;
    }

    if (result != Z_OK || inflated != record.bytes || HashBytes(words.data(), record.bytes) != record.wordsHash || words[0] != spv::MagicNumber) {
        words.clear();
        return Found::Damaged;
    }

    return Found::Words;
}

ProgramPack::Found ProgramPack::Read(const TranslationKey& key, Stage stage, std::vector<uint32_t>& words, std::string* reason) const {
    const std::shared_lock lock(this->m_lock);
    const auto found = key.version == ModernPrograms::VERSION ? this->m_byKey.find(key) : this->m_byKey.end();

    if (found == this->m_byKey.end()) {
        words.clear();
        return Found::Missing;
    }

    const Found result = this->ReadRecord(this->m_records[found->second], stage, words, reason);

    if (result == Found::Damaged) {
        this->NoteDamage();
    }

    return result;
}

const ProgramPack::Held* ProgramPack::FindHeld(std::string_view file, uint32_t options) const {
    const std::string name = SourceName(file);
    const auto found = std::find_if(this->m_sources.begin(), this->m_sources.end(), [&](const Held& held) { return held.source.options == options && held.source.file == name; });
    return found == this->m_sources.end() ? nullptr : &*found;
}

ProgramPack::Found ProgramPack::ReadEntry(std::string_view file, uint32_t options, uint32_t entry, Stage stage, std::vector<uint32_t>& words) const {
    const std::shared_lock lock(this->m_lock);
    const Held* const held = this->FindHeld(file, options);
    words.clear();

    if (!held || !held->kept || entry >= held->source.entries.size() || held->source.entries[entry] == NO_RECORD) {
        return Found::Missing;
    }

    const Found result = this->ReadRecord(this->m_records[held->source.entries[entry]], stage, words, nullptr);

    if (result == Found::Damaged) {
        this->NoteDamage();
    }

    return result;
}

std::vector<ProgramPack::Refusal> ProgramPack::Refusals() const {
    const std::shared_lock lock(this->m_lock);
    std::vector<Refusal> refusals;
    std::vector<uint32_t> words;

    for (const Held& held : this->m_sources) {
        for (uint32_t entry = 0; entry < held.source.entries.size(); entry++) {
            const uint32_t record = held.source.entries[entry];

            if (record == NO_RECORD || !(this->m_records[record].flags & FLAG_REFUSED)) {
                continue;
            }

            Refusal refusal = { held.source.file, held.source.options, entry, record, {} };
            const auto same = std::find_if(refusals.begin(), refusals.end(), [&](const Refusal& other) { return other.record == record; });

            if (same != refusals.end()) {
                refusal.reason = same->reason;
            } else {
                this->ReadRecord(this->m_records[record], held.source.stage, words, &refusal.reason);
            }

            refusals.push_back(std::move(refusal));
        }
    }

    return refusals;
}

bool ProgramPack::GetSource(std::string_view file, uint32_t options, Source& source) const {
    const std::shared_lock lock(this->m_lock);
    const Held* const held = this->FindHeld(file, options);

    if (held) {
        source = held->source;
    }

    return held != nullptr;
}

void ProgramPack::KeepSource(std::string_view file, uint32_t options) {
    const std::unique_lock lock(this->m_lock);
    const std::string name = SourceName(file);

    for (Held& held : this->m_sources) {
        held.kept |= held.source.options == options && held.source.file == name;
    }
}

bool ProgramPack::IsWriterElsewhere() const {
    const std::shared_lock lock(this->m_lock);
    return this->m_writerElsewhere;
}

void ProgramPack::Refresh() {
    const std::unique_lock lock(this->m_lock);

    if (this->m_open && !this->m_writeFile) {
        // A note set since the index was read is still to be written.
        const bool changed = this->m_changed;
        std::vector<std::byte> note = this->m_note;
        this->Load();

        if (changed) {
            this->m_note = std::move(note);
            this->m_changed = true;
        }
    }
}

void ProgramPack::SetSeen(std::string_view file, uint32_t options, uint64_t seen) {
    const std::unique_lock lock(this->m_lock);
    const std::string name = SourceName(file);

    for (Held& held : this->m_sources) {
        if (held.source.options == options && held.source.file == name && held.source.seen != seen) {
            held.source.seen = seen;
            this->m_changed = true;
        }
    }
}

bool ProgramPack::BeginWrite() {
    const std::unique_lock lock(this->m_lock);

    if (this->m_writeFile) {
        return true;
    }

    if (!this->m_open) {
        return false;
    }

    // Others may read; a second writer is refused here.
    HANDLE file = CreateFileA(this->m_fileName.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    this->m_writerElsewhere = false;

    if (file == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) {
        this->m_writerElsewhere = GetLastError() == ERROR_SHARING_VIOLATION;
        return false;
    }

    // Another client may have written since this one read the index. A note set since is still to be written.
    const bool changed = this->m_changed;
    std::vector<std::byte> note = this->m_note;
    const bool loaded = file != INVALID_HANDLE_VALUE && this->Load() == State::Ready;

    if (changed) {
        this->m_note = std::move(note);
    }

    if (file != INVALID_HANDLE_VALUE && !loaded) {
        CloseHandle(file);
        file = INVALID_HANDLE_VALUE;

        if (this->m_file) {
            CloseHandle(this->m_file);
            this->m_file = nullptr;
        }
    }

    if (file == INVALID_HANDLE_VALUE) {
        note = this->m_note;
        this->Forget();
        this->m_note = std::move(note);
        file = CreateFileA(this->m_fileName.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE) {
            this->m_writerElsewhere = GetLastError() == ERROR_SHARING_VIOLATION;
            return false;
        }

        const HANDLE reading = CreateFileA(this->m_fileName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (reading == INVALID_HANDLE_VALUE) {
            CloseHandle(file);
            return false;
        }

        this->m_file = reading;
        this->m_changed = true;
    }

    this->m_writeFile = file;
    this->m_failed = false;
    return true;
}

uint32_t ProgramPack::Add(const TranslationKey& key, Stage stage, std::span<const uint32_t> words, std::string_view reason, bool* noMemory) {
    if (const uint32_t record = this->RecordOf(key); record != NO_RECORD) {
        return record;
    }

    if (noMemory) {
        *noMemory = false;
    }

    if (key.version != ModernPrograms::VERSION) {
        return NO_RECORD;
    }

    // A module the pack cannot keep is the trouble of its program alone: the program is kept as refused.
    if (words.size() > MOST_WORDS) {
        words = {};
        reason = "its module is larger than the pack keeps";
    }

    const auto start = std::chrono::steady_clock::now();
    Record record = {};
    record.digest = key.digest;
    record.programBytes = key.programBytes;
    record.options = key.options;
    record.stage = static_cast<uint8_t>(stage);
    std::vector<unsigned char> packed;

    if (words.empty()) {
        reason = reason.substr(0, MOST_REASON_BYTES);
        packed.assign(reason.begin(), reason.end());
        record.flags = FLAG_REFUSED;
        record.bytes = static_cast<uint32_t>(packed.size());
        record.wordsHash = HashBytes(packed.data(), packed.size());
    } else {
        uLongf bytes = compressBound(static_cast<uLong>(words.size_bytes()));
        packed.resize(bytes);

        // The room is that of the worst case: only the lack of memory makes it fail.
        if (compress2(packed.data(), &bytes, ZlibBytes(words.data()), static_cast<uLong>(words.size_bytes()), this->m_deflateLevel) != Z_OK) {
            if (noMemory) {
                *noMemory = true;
            }

            return NO_RECORD;
        }

        packed.resize(bytes);
        record.bytes = static_cast<uint32_t>(words.size_bytes());
        record.wordsHash = HashBytes(words.data(), words.size_bytes());
    }

    record.packedBytes = static_cast<uint32_t>(packed.size());
    uint32_t at = NO_RECORD;
    const auto deflated = std::chrono::steady_clock::now();

    {
        const std::unique_lock lock(this->m_lock);

        if (const auto found = this->m_byKey.find(key); found != this->m_byKey.end()) {
            return found->second;
        }

        if (this->m_failed || !this->m_writeFile) {
            return NO_RECORD;
        }

        if (!this->WriteAt(this->m_tail, packed.data(), packed.size())) {
            this->m_failed = true;
            return NO_RECORD;
        }

        record.offset = this->m_tail;
        this->m_tail += packed.size();
        at = static_cast<uint32_t>(this->m_records.size());
        this->m_records.push_back(record);
        this->m_byKey[key] = at;
        this->m_changed = true;
    }

    const std::lock_guard lock(this->m_timeLock);
    this->m_deflateSeconds += std::chrono::duration<double>(deflated - start).count();
    this->m_writeSeconds += SecondsSince(deflated);
    return at;
}

void ProgramPack::SetSource(Source source) {
    const std::unique_lock lock(this->m_lock);
    source.file = SourceName(source.file);

    for (uint32_t& record : source.entries) {
        if (record != NO_RECORD && record >= this->m_records.size()) {
            record = NO_RECORD;
            source.complete = false;
        }
    }

    const auto found = std::find_if(this->m_sources.begin(), this->m_sources.end(), [&](const Held& held) { return held.source.options == source.options && held.source.file == source.file; });
    this->m_changed = true;

    if (found == this->m_sources.end()) {
        this->m_sources.push_back({ std::move(source), true });
    } else {
        *found = { std::move(source), true };
    }
}

void ProgramPack::KeepOnlySources(std::span<const std::pair<std::string, uint32_t>> kept) {
    const std::unique_lock lock(this->m_lock);
    const size_t before = this->m_sources.size();
    std::erase_if(this->m_sources, [&](const Held& held) {
        return std::none_of(kept.begin(), kept.end(), [&](const std::pair<std::string, uint32_t>& one) { return one.second == held.source.options && SourceName(one.first) == held.source.file; });
    });
    this->m_changed |= this->m_sources.size() != before;
}

std::vector<std::byte> ProgramPack::MakeIndex() const {
    std::vector<std::byte> index;
    Put(index, this->m_records.data(), this->m_records.size() * sizeof(Record));

    for (const Held& held : this->m_sources) {
        const Source& source = held.source;
        const uint32_t zero = 0;
        PutWord(index, static_cast<uint32_t>(source.file.size()));
        Put(index, source.file.data(), source.file.size());
        Put(index, &zero, Padded(source.file.size()) - source.file.size());
        PutWord(index, source.options);
        PutWord(index, static_cast<uint32_t>(source.stage));
        PutWord(index, (source.complete ? SOURCE_COMPLETE : 0) | (source.damaged ? SOURCE_DAMAGED : 0));
        PutWord(index, source.stamp.fileBytes);
        Put(index, &source.stamp.tablesHash, sizeof(source.stamp.tablesHash));
        Put(index, &source.seen, sizeof(source.seen));
        PutWord(index, static_cast<uint32_t>(source.entries.size()));
        Put(index, source.entries.data(), source.entries.size() * sizeof(uint32_t));
    }

    PutWord(index, static_cast<uint32_t>(this->m_note.size()));
    Put(index, this->m_note.data(), this->m_note.size());

    return index;
}

bool ProgramPack::Checkpoint() {
    const std::unique_lock lock(this->m_lock);

    if (this->m_failed || !this->m_writeFile) {
        return false;
    }

    const std::vector<std::byte> index = this->MakeIndex();
    Header header = {};
    header.magic = PACK_MAGIC;
    header.format = PACK_FORMAT;
    header.translator = ModernPrograms::VERSION;
    header.hashFormat = ankerl::unordered_dense::hash<std::string_view>::format_id;
    header.sequence = this->m_sequence + 1;
    header.indexOffset = this->m_tail;
    header.indexBytes = index.size();
    header.records = static_cast<uint32_t>(this->m_records.size());
    header.sources = static_cast<uint32_t>(this->m_sources.size());
    header.indexHash = HashBytes(index.data(), index.size());
    header.hash = HashBytes(&header, offsetof(Header, hash));

    // The index first: a header never names what is not written.
    if (index.size() > UINT32_MAX || !this->WriteAt(this->m_tail, index.data(), index.size()) || !this->WriteAt(HEADER_PLACES[header.sequence & 1], &header, sizeof(header))) {
        this->m_failed = true;
        return false;
    }

    this->m_tail += index.size();
    this->m_indexBytes = index.size();
    this->m_sequence = header.sequence;
    this->m_writtenRecords = static_cast<uint32_t>(this->m_records.size());
    this->m_changed = false;
    return true;
}

bool ProgramPack::EndWrite() {
    bool changed = false;

    {
        const std::shared_lock lock(this->m_lock);

        if (!this->m_writeFile) {
            return false;
        }

        changed = this->m_changed;
    }

    const bool written = !changed || this->Checkpoint();
    const std::unique_lock lock(this->m_lock);
    CloseHandle(this->m_writeFile);
    this->m_writeFile = nullptr;
    this->m_failed = false;
    return written;
}

uint32_t ProgramPack::DropDamaged(uint32_t threads, const std::function<bool()>& stop) {
    std::vector<uint8_t> gone;

    {
        const std::shared_lock lock(this->m_lock);
        gone.assign(this->m_records.size(), 0);
        std::atomic<size_t> next = 0;

        const auto work = [&] {
            try {
                std::vector<uint32_t> words;

                for (size_t at = next++; at < this->m_records.size() && !(stop && stop()); at = next++) {
                    const Record& record = this->m_records[at];
                    gone[at] = this->ReadRecord(record, static_cast<Stage>(record.stage), words, nullptr) == Found::Damaged;
                }
            } catch (const std::exception&) {
                // Without memory: the modules this thread did not read stay, and one that is damaged is found when it is used.
            }
        };

        std::vector<std::thread> others;

        for (uint32_t number = 1; number < std::max(threads, 1u); number++) {
            try {
                others.emplace_back(work);
            } catch (const std::system_error&) {
                // The system has no more threads: those that started do the work with this one.
                break;
            }
        }

        work();

        for (std::thread& thread : others) {
            thread.join();
        }
    }

    const std::unique_lock lock(this->m_lock);
    std::vector<uint32_t> moved(this->m_records.size(), NO_RECORD);
    std::vector<Record> left;

    if (gone.size() != this->m_records.size() || std::find(gone.begin(), gone.end(), 1) == gone.end()) {
        return 0;
    }

    for (size_t at = 0; at < this->m_records.size(); at++) {
        if (!gone[at]) {
            moved[at] = static_cast<uint32_t>(left.size());
            left.push_back(this->m_records[at]);
        }
    }

    const uint32_t dropped = static_cast<uint32_t>(this->m_records.size() - left.size());
    this->m_records = std::move(left);
    this->m_byKey.clear();

    for (uint32_t at = 0; at < this->m_records.size(); at++) {
        const Record& record = this->m_records[at];
        this->m_byKey[{ record.digest, record.programBytes, record.options, ModernPrograms::VERSION }] = at;
    }

    for (Held& held : this->m_sources) {
        for (uint32_t& record : held.source.entries) {
            if (record != NO_RECORD && (record = moved[record]) == NO_RECORD) {
                held.source.complete = false;
            }
        }
    }

    // The records that stay were all in the last index or come after it: none of the written ones counts as written under
    // its new number until the next index.
    this->m_writtenRecords = 0;
    this->m_changed = true;
    return dropped;
}

std::vector<std::string> ProgramPack::SourceFiles() const {
    const std::shared_lock lock(this->m_lock);
    std::vector<std::string> files;

    for (const Held& held : this->m_sources) {
        files.push_back(held.source.file);
    }

    return files;
}

std::vector<std::byte> ProgramPack::GetNote() const {
    const std::shared_lock lock(this->m_lock);
    return this->m_note;
}

void ProgramPack::SetNote(std::vector<std::byte> note) {
    const std::unique_lock lock(this->m_lock);
    this->m_changed |= note != this->m_note;
    this->m_note = std::move(note);
}

void ProgramPack::NoteDamage() const {
    if (!this->m_damageNoted.exchange(true)) {
        const HANDLE file = CreateFileA((this->m_fileName + ".check").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
        }
    }
}

bool ProgramPack::DamageNoted() const {
    const std::shared_lock lock(this->m_lock);
    return GetFileAttributesA((this->m_fileName + ".check").c_str()) != INVALID_FILE_ATTRIBUTES;
}

void ProgramPack::ForgetDamage() {
    const std::shared_lock lock(this->m_lock);
    DeleteFileA((this->m_fileName + ".check").c_str());
    this->m_damageNoted = false;
}

void ProgramPack::LimitWrites(uint64_t bytes) {
    const std::unique_lock lock(this->m_lock);
    this->m_writeLimit = bytes;
}

ProgramPack::Contents ProgramPack::Describe() const {
    const std::shared_lock lock(this->m_lock);
    Contents contents;
    contents.records = static_cast<uint32_t>(this->m_records.size());
    contents.sources = static_cast<uint32_t>(this->m_sources.size());
    contents.usedBytes = FIRST_BYTE + this->m_indexBytes;

    for (const Record& record : this->m_records) {
        contents.refused += (record.flags & FLAG_REFUSED) != 0;
        contents.usedBytes += record.packedBytes;
    }

    LARGE_INTEGER size = {};
    contents.bytes = this->m_file && GetFileSizeEx(this->m_file, &size) ? static_cast<uint64_t>(size.QuadPart) : 0;
    return contents;
}

double ProgramPack::DeflateSeconds() const {
    const std::lock_guard lock(this->m_timeLock);
    return this->m_deflateSeconds;
}

double ProgramPack::WriteSeconds() const {
    const std::lock_guard lock(this->m_timeLock);
    return this->m_writeSeconds;
}

bool ProgramPack::Compact() {
    const std::unique_lock lock(this->m_lock);

    if (!this->m_writeFile || this->m_failed || this->m_changed) {
        return false;
    }

    // Records that no source names went with the file of the game they came from.
    std::vector<uint8_t> named(this->m_records.size(), 0);

    for (const Held& held : this->m_sources) {
        for (const uint32_t record : held.source.entries) {
            if (record != NO_RECORD) {
                named[record] = 1;
            }
        }
    }

    uint64_t used = FIRST_BYTE + this->m_indexBytes;

    for (size_t at = 0; at < this->m_records.size(); at++) {
        used += named[at] ? this->m_records[at].packedBytes : 0;
    }

    if (this->m_tail <= used || (this->m_tail - used) * 4 <= this->m_tail) {
        return false;
    }

    // Beside its place, then put there: a run cut short leaves the old one whole.
    const std::string temporary = this->m_fileName + ".tmp";
    const HANDLE target = CreateFileA(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (target == INVALID_HANDLE_VALUE) {
        return false;
    }

    std::vector<uint32_t> order;

    for (uint32_t at = 0; at < this->m_records.size(); at++) {
        if (named[at]) {
            order.push_back(at);
        }
    }

    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return this->m_records[a].offset < this->m_records[b].offset; });
    std::vector<Record> records;
    std::vector<uint32_t> moved(this->m_records.size(), NO_RECORD);
    std::vector<unsigned char> packed;
    uint64_t tail = FIRST_BYTE;
    bool right = SetFilePointer(target, static_cast<LONG>(FIRST_BYTE), nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER;

    for (const uint32_t at : order) {
        Record record = this->m_records[at];
        packed.resize(record.packedBytes);
        DWORD written = 0;
        right = right && this->ReadAt(record.offset, packed.data(), packed.size()) && WriteFile(target, packed.data(), record.packedBytes, &written, nullptr) && written == record.packedBytes;
        record.offset = tail;
        tail += record.packedBytes;
        moved[at] = static_cast<uint32_t>(records.size());
        records.push_back(record);
    }

    if (!right) {
        CloseHandle(target);
        DeleteFileA(temporary.c_str());
        return false;
    }

    // The same pack with the records at their new places, written by the functions that write any other.
    const std::vector<Record> oldRecords = std::move(this->m_records);
    const std::vector<Held> oldSources = this->m_sources;
    const uint64_t oldTail = this->m_tail;
    const HANDLE oldWrite = this->m_writeFile;
    this->m_records = std::move(records);

    for (Held& held : this->m_sources) {
        for (uint32_t& record : held.source.entries) {
            record = record == NO_RECORD ? NO_RECORD : moved[record];
        }
    }

    const std::vector<std::byte> index = this->MakeIndex();
    Header header = {};
    header.magic = PACK_MAGIC;
    header.format = PACK_FORMAT;
    header.translator = ModernPrograms::VERSION;
    header.hashFormat = ankerl::unordered_dense::hash<std::string_view>::format_id;
    header.sequence = 1;
    header.indexOffset = tail;
    header.indexBytes = index.size();
    header.records = static_cast<uint32_t>(this->m_records.size());
    header.sources = static_cast<uint32_t>(this->m_sources.size());
    header.indexHash = HashBytes(index.data(), index.size());
    header.hash = HashBytes(&header, offsetof(Header, hash));
    this->m_writeFile = target;
    right = this->WriteAt(tail, index.data(), index.size()) && this->WriteAt(HEADER_PLACES[1], &header, sizeof(header));
    CloseHandle(target);
    this->m_writeFile = nullptr;

    // Nobody may have the old file open while the new one takes its place; another client that reads it keeps it there.
    if (right) {
        CloseHandle(oldWrite);
        CloseHandle(this->m_file);
        this->m_file = nullptr;
        right = MoveFileExA(temporary.c_str(), this->m_fileName.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        const HANDLE writing = CreateFileA(this->m_fileName.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        const HANDLE reading = CreateFileA(this->m_fileName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        this->m_writeFile = writing == INVALID_HANDLE_VALUE ? nullptr : writing;
        this->m_file = reading == INVALID_HANDLE_VALUE ? nullptr : reading;
    } else {
        this->m_writeFile = oldWrite;
    }

    if (!right) {
        DeleteFileA(temporary.c_str());
        this->m_records = oldRecords;
        this->m_sources = oldSources;
        this->m_tail = oldTail;
        return false;
    }

    this->m_byKey.clear();

    for (uint32_t at = 0; at < this->m_records.size(); at++) {
        const Record& record = this->m_records[at];
        this->m_byKey[{ record.digest, record.programBytes, record.options, ModernPrograms::VERSION }] = at;
    }

    this->m_tail = tail + index.size();
    this->m_indexBytes = index.size();
    this->m_sequence = 1;
    this->m_writtenRecords = static_cast<uint32_t>(this->m_records.size());
    return true;
}

} // namespace GxVk
