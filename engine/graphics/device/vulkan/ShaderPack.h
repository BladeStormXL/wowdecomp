#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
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
     * next Save. Thread-safe.
     */
    bool Translate(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error);

    /**
     * Translates a program and keeps it for the next Save, without looking for it in the file. Thread-safe.
     *
     * @return null for a program that cannot be translated, with the reason in @p error
     */
    const Translation* Add(const uint8_t* code, size_t size, const TranslateOptions& options, std::string* error);

    /**
     * The module of the file whose words have this hash (Pipelines::Hash); empty when there is none, or when it is damaged. It
     * stays until Open or Save. Thread-safe.
     */
    std::span<const uint32_t> Module(uint64_t wordsHash) const;

    /**
     * Writes the file again when programs were added since it was opened. Not while another thread uses the pack.
     *
     * @return false when the file cannot be written: the programs stay in memory
     */
    bool Save();

    /// The programs in the file.
    uint32_t Count() const { return this->m_count; }

    /// The size of the file.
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
    };

    static Key MakeKey(const uint8_t* code, size_t size, const TranslateOptions& options);
    static Key KeyOf(const Record& record);
    static Record MakeRecord(const Key& key, const Added& added);

    const Added& Keep(const Key& key, const uint8_t* code, size_t size, const TranslateOptions& options);
    bool Find(const Key& key, Translation& translation, std::string* error, bool& translated) const;
    const uint8_t* WordsOf(const Record& record) const;
    State Map();
    void Unmap();

    std::string m_fileName;
    /// The file: the header, the records sorted by key, then the words they point to.
    const uint8_t* m_file = nullptr;
    size_t m_bytes = 0;
    const Record* m_records = nullptr;
    uint32_t m_count = 0;
    std::mutex m_addedLock;
    ankerl::unordered_dense::map<Key, std::unique_ptr<const Added>, KeyHash> m_added;
};

/// The pack of the client.
ShaderPack& GetShaderPack();

} // namespace GxVk
