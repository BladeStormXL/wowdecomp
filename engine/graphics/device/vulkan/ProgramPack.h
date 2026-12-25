#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/modern-programs/Translate.h"

namespace GxVk {

/**
 * The translations of the programs of the newer client, from the files the player has, kept in one file on the player's disk
 * so that each is translated once. The file is made on the player's machine (ProgramSetup.h) and never shipped.
 *
 * The file: two copies of a short header, the modules one after the other, each deflated alone, and an index. Opening it reads
 * a header and the index, nothing else; a module is read and inflated when it is asked for, and checked against a hash of its
 * own. What is added goes after what is there, then a new index, then the header that names it: a writer that is ended at any
 * moment leaves the last index it finished, with all it names.
 *
 * A translation is known by its key (ModernPrograms::TranslationKey): the digest and the size of the program and the options.
 * A file made by another version of the translator is made again. A refused program is kept too, with its reason.
 *
 * Beside the translations the file keeps, for each file of the game it was made from and each set of options, what tells that
 * file from another (Stamp) and the translation of each of its entries: a program is then found by its place alone, without
 * the file of the game being read.
 *
 * Every function may be called from any thread. One client writes at a time: a second one reads what the first had finished.
 */
class ProgramPack {
    public:
    enum class State {
        Ready,
        Missing,
        /// Made by another version of the translator or of this format.
        OtherVersion,
        /// Cut short, or its headers or its index changed.
        Damaged,
    };

    enum class Found {
        /// The words are given.
        Words,
        /// The program cannot be translated, and was not tried again.
        Refused,
        Missing,
        /// The file names it, and what it holds of it is not what was written.
        Damaged,
    };

    /// What tells a file of the game from another one of the same name, read from its first bytes alone.
    struct Stamp {
        uint32_t fileBytes = 0;
        /// Of the tables of the file, which name each of its programs.
        uint64_t tablesHash = 0;

        bool operator==(const Stamp&) const = default;
    };

    /// No entry of a source has this for a translation.
    static constexpr uint32_t NO_RECORD = UINT32_MAX;
    /// The most bytes a refusal keeps of its reason.
    static constexpr size_t MOST_REASON_BYTES = 512;
    /// No module comes near it: an index that says more is damaged.
    static constexpr uint32_t MOST_WORDS = 4u << 20;

    /** What the pack knows of a file of the game with one set of options. */
    struct Source {
        /// The name of the file in the game, in lower case.
        std::string file;
        /// ModernPrograms::TranslateOptions::Key.
        uint32_t options = 0;
        ModernPrograms::Stage stage = ModernPrograms::Stage::Unknown;
        Stamp stamp;
        /// What the one who listed the file knew of it without opening it (ProgramFile::seen), 0 for nothing.
        uint64_t seen = 0;
        /// Every entry of the file that holds a program has a translation or a refusal.
        bool complete = false;
        /**
         * Some of the file could not be read as programs when it was last looked at: its tables, a block that does not
         * inflate, a program that does not match its digest. What is missing for that is asked for again only when the file
         * is seen otherwise (seen), and never kept as a refusal of the program.
         */
        bool damaged = false;
        /// For each entry of the file its record, or NO_RECORD.
        std::vector<uint32_t> entries;
    };

    struct Contents {
        uint32_t records = 0;
        uint32_t refused = 0;
        uint32_t sources = 0;
        /// The size of the file, and what the modules and the index in use take of it.
        uint64_t bytes = 0;
        uint64_t usedBytes = 0;
    };

    /**
     * @param deflateLevel  of zlib, 1 to 9: how small the modules are written. The lowest by default: of the time a start
     *     takes to make the pack on few threads, a higher level takes more than the translation itself, for a tenth of the file
     */
    explicit ProgramPack(int32_t deflateLevel = 1);
    ~ProgramPack();
    ProgramPack(const ProgramPack&) = delete;
    ProgramPack& operator=(const ProgramPack&) = delete;

    /** Opens a file and keeps its name for BeginWrite. Whatever the answer, the pack may be written afterwards. */
    State Open(const std::string& file);
    /** Leaves the file and forgets all. Open may follow. */
    void Close();
    /// True between an Open and a Close, whatever Open found.
    bool IsOpen() const;

    bool Has(const ModernPrograms::TranslationKey& key) const;
    /// True when the last index written to the file names this key: what a start that follows will find, whatever happens now.
    bool HasWritten(const ModernPrograms::TranslationKey& key) const;
    /// The record of a key, or NO_RECORD.
    uint32_t RecordOf(const ModernPrograms::TranslationKey& key) const;
    /**
     * The module of a key.
     *
     * @param stage  the one the program must be for: another one is as a damaged module
     * @param reason  for a refused program, why; may be null
     */
    Found Read(const ModernPrograms::TranslationKey& key, ModernPrograms::Stage stage, std::vector<uint32_t>& words, std::string* reason = nullptr) const;
    /// The module of an entry of a file of the game, when the pack knows that file as it is now (SetSource, or Open and KeepSource).
    Found ReadEntry(std::string_view file, uint32_t options, uint32_t entry, ModernPrograms::Stage stage, std::vector<uint32_t>& words) const;

    /// A copy of what the pack knows of a file with these options; false when it knows nothing.
    bool GetSource(std::string_view file, uint32_t options, Source& source) const;
    /**
     * Says that the file of the game is still the one a source was made from: without it ReadEntry gives nothing of a source
     * that was read from the pack's file.
     */
    void KeepSource(std::string_view file, uint32_t options);
    /// Writes down what was seen of a file the pack knows; nothing changes when it is the same. Between BeginWrite and EndWrite.
    void SetSeen(std::string_view file, uint32_t options, uint64_t seen);
    /// The files of the game the pack knows something of, each once for each set of options.
    std::vector<std::string> SourceFiles() const;

    /** An entry of a file of the game whose program the translator refused. */
    struct Refusal {
        std::string file;
        uint32_t options = 0;
        uint32_t entry = 0;
        /// The same for every entry that names the same program.
        uint32_t record = 0;
        std::string reason;
    };

    /// Every refused entry of every file the pack knows, read from the file of the pack.
    std::vector<Refusal> Refusals() const;

    /// Reads the index again, as another client may have written it since. Nothing for the client that writes.
    void Refresh();
    /// True when the last BeginWrite failed because another client holds the file for writing. That client ended, or ended
    /// its writing, as soon as a BeginWrite succeeds: the system lets the file go with the process.
    bool IsWriterElsewhere() const;

    /**
     * Takes the file for writing, and makes it when there is none that can be used.
     *
     * @return false when another client writes it, or when the disk refuses
     */
    bool BeginWrite();
    /**
     * Adds a translation after what the file holds, unless it has this key already. Only between BeginWrite and EndWrite.
     *
     * @param words  the module; empty for a refused program. A module of more than MOST_WORDS is kept as a refusal
     * @param reason  of a refusal
     * @param noMemory  may be null; set when NO_RECORD is for the lack of memory and not for the file
     * @return the record, or NO_RECORD when the file cannot be written, or without memory to deflate
     */
    uint32_t Add(const ModernPrograms::TranslationKey& key, ModernPrograms::Stage stage, std::span<const uint32_t> words, std::string_view reason, bool* noMemory = nullptr);
    /// Sets what the pack knows of a file with these options. It reaches the file at the next Checkpoint.
    void SetSource(Source source);
    /// Forgets every source that is not among these. It reaches the file at the next Checkpoint.
    void KeepOnlySources(std::span<const std::pair<std::string, uint32_t>> kept);
    /**
     * Writes the index of all that was added, then the header that names it.
     *
     * @return false when the disk refuses: the file still has its former index
     */
    bool Checkpoint();
    /// A Checkpoint when something changed since the last, then lets the file go for other writers.
    bool EndWrite();
    /**
     * Reads every module and takes away the records whose module is not what was written, and with them the entries of the
     * sources that named them. Only between BeginWrite and EndWrite.
     *
     * @param stop  asked between modules; may be empty
     * @return how many were taken away
     */
    uint32_t DropDamaged(uint32_t threads, const std::function<bool()>& stop);
    /**
     * Writes the file again without what no index names any more, when that is more than a quarter of it. Only between
     * BeginWrite and EndWrite, after a Checkpoint.
     *
     * @return true when the file was written again
     */
    bool Compact();

    /// Some bytes of the caller, kept in the index as they are. Set: they reach the file at the next Checkpoint.
    std::vector<std::byte> GetNote() const;
    void SetNote(std::vector<std::byte> note);

    /**
     * True when a client found a module damaged since the last ForgetDamage: a small file beside the pack says so, written
     * by the read that found it, for the next start to look at every module (DropDamaged).
     */
    bool DamageNoted() const;
    void ForgetDamage();

    /// For the tests: a write that would pass this many bytes of the file fails, as on a full disk.
    void LimitWrites(uint64_t bytes);

    Contents Describe() const;
    /// Seconds spent deflating since Open, by all threads together.
    double DeflateSeconds() const;
    /// Seconds the threads spent writing modules since Open, their wait for one another and for the index included.
    double WriteSeconds() const;

    /// The name of a file of the game as the sources have it.
    static std::string SourceName(std::string_view file);

    private:
    struct Header;
    struct Record;

    struct KeyHash {
        using is_avalanching = void;
        uint64_t operator()(const ModernPrograms::TranslationKey& key) const noexcept;
    };

    struct Held {
        Source source;
        /// The file of the game was seen with this stamp since the pack was opened.
        bool kept = false;
    };

    State Load();
    bool ReadAt(uint64_t offset, void* data, size_t bytes) const;
    bool WriteAt(uint64_t offset, const void* data, size_t bytes);
    Found ReadRecord(const Record& record, ModernPrograms::Stage stage, std::vector<uint32_t>& words, std::string* reason) const;
    const Held* FindHeld(std::string_view file, uint32_t options) const;
    std::vector<std::byte> MakeIndex() const;
    void Forget();
    void NoteDamage() const;

    const int32_t m_deflateLevel;
    /// Held by whoever changes the index, shared by whoever reads it.
    mutable std::shared_mutex m_lock;
    std::string m_fileName;
    bool m_open = false;
    /// Windows handles; null without a file.
    void* m_file = nullptr;
    void* m_writeFile = nullptr;
    std::vector<Record> m_records;
    ankerl::unordered_dense::map<ModernPrograms::TranslationKey, uint32_t, KeyHash> m_byKey;
    std::vector<Held> m_sources;
    std::vector<std::byte> m_note;
    mutable std::atomic<bool> m_damageNoted = false;
    /// Where the next bytes go, and the size of the index in use.
    uint64_t m_tail = 0;
    uint64_t m_indexBytes = 0;
    /// The records the last index of the file names: those before this number.
    uint32_t m_writtenRecords = 0;
    uint64_t m_sequence = 0;
    uint64_t m_writeLimit = UINT64_MAX;
    /// Something was added or set since the last index.
    bool m_changed = false;
    /// A write failed: nothing more is written until EndWrite.
    bool m_failed = false;
    mutable std::mutex m_timeLock;
    bool m_writerElsewhere = false;
    double m_deflateSeconds = 0.0;
    double m_writeSeconds = 0.0;
};

} // namespace GxVk
