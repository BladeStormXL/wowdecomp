#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/shader-translator/Translator.h"

namespace GxVk {

/**
 * The translated programs of the game, kept in one file so that each is translated once.
 *
 * They come from the player's own archives: the file is made on the player's machine (ShaderSetup.h) and never shipped. A
 * program is known by the hash and the size of its bytecode and by its options (TranslateOptions). A refused
 * program is kept too, with its reason, so that it is not tried again at each start.
 *
 * The file is mapped: opening it reads its index only, and a module comes from the disk when it is asked for, with a hash of
 * its own. A damaged module is translated again.
 *
 * Its functions may be called from any thread, but for those that say otherwise. Open, StartAgain and Save wait for the
 * translations that are running, and those that come wait for them.
 */
class ShaderPack {
    public:
    enum class State {
        Ready,
        Missing,
        /// Made by another version of the translator or of this format.
        OtherVersion,
        /// Cut short, or its index changed.
        Damaged,
    };

    ShaderPack() = default;
    ShaderPack(const ShaderPack&) = delete;
    ShaderPack& operator=(const ShaderPack&) = delete;
    ~ShaderPack();

    /**
     * Opens the pack of a file, and keeps the file's name for Save. Without a call to it, nothing is kept.
     */
    State Open(const char* file);

    /**
     * What GxVk::Translate gives for the same arguments, from the pack when it has it, else translated now and kept for the
     * next Save.
     */
    bool Translate(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error);

    /**
     * Translates a program and keeps it for the next Save, without looking for it in the file.
     *
     * @return null for a program that cannot be translated, with the reason in @p error; the translation stays until Save
     */
    const Translation* Add(const uint8_t* code, size_t size, const TranslateOptions& options, std::string* error);

    /**
     * A copy of the module whose words have this hash (Pipelines::Hash), of the file or added since; empty when there is none, or
     * when it is damaged.
     */
    std::vector<uint32_t> Module(uint64_t wordsHash);

    /**
     * Translate, for a program that StartAgain must not forget.
     */
    bool Want(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error);

    /**
     * Forgets the programs of the file, but for the wanted ones; the file stays as it is until Save.
     */
    void StartAgain();

    /**
     * Writes the file again when programs were added since it was opened.
     *
     * @return false when the file cannot be written: the programs stay in memory
     */
    bool Save();

    /**
     * Leaves the file and forgets all programs. Open may follow.
     */
    void Close();

    struct Contents {
        /// The programs of the game, whatever the number of their modules.
        uint32_t programs = 0;
        /// The refused ones included.
        uint32_t modules = 0;
        uint32_t refused = 0;
        /// The modules the file does not hold yet.
        uint32_t added = 0;
        /// The size of the file.
        size_t bytes = 0;
    };

    /// What the pack holds, in the file and in memory.
    Contents Describe();

    /// The modules in the file. On the thread that opens and saves the pack.
    uint32_t Count() const { return this->m_count; }

    /// The size of the file. On the thread that opens and saves the pack.
    size_t Bytes() const { return this->m_bytes; }

    private:
    struct Header;
    struct Record;

    struct Key {
        uint64_t hash;
        uint32_t size;
        /// TranslateOptions::Key.
        uint32_t options;

        auto operator<=>(const Key&) const = default;
    };

    struct KeyHash {
        using is_avalanching = void;
        uint64_t operator()(const Key& key) const noexcept { return key.hash ^ key.options * 0x9E3779B97F4A7C15ull; }
    };

    struct Added {
        Translation translation;
        std::string error;
        /// Of its module, as Record::wordsHash.
        uint64_t wordsHash = 0;
    };

    static Key MakeKey(const uint8_t* code, size_t size, const TranslateOptions& options);
    static Key KeyOf(const Record& record);
    static Record MakeRecord(const Key& key, const Added& added);

    const Added& Keep(const Key& key, const uint8_t* code, size_t size, const TranslateOptions& options);
    bool Find(const Key& key, Translation& translation, std::string* error, bool& translated) const;
    const uint8_t* WordsOf(const Record& record) const;
    State Map();
    void Unmap();

    /// Held by whoever changes the file or its name, shared by whoever reads it.
    std::shared_mutex m_fileLock;
    std::string m_fileName;
    /// The file: the header, the records sorted by key, then the words they point to.
    const uint8_t* m_file = nullptr;
    size_t m_bytes = 0;
    const Record* m_records = nullptr;
    uint32_t m_count = 0;
    std::mutex m_addedLock;
    ankerl::unordered_dense::map<Key, std::unique_ptr<const Added>, KeyHash> m_added;
    /// The wanted programs that were found in the file.
    ankerl::unordered_dense::set<Key, KeyHash> m_wanted;
};

/// The pack of the client.
ShaderPack& GetShaderPack();

} // namespace GxVk
