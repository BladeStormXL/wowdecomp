#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Translate.h"

namespace GxVk {

/**
 * The programs of the newer client, from the files the player has: read, translated and kept on the player's disk by a thread, so that
 * whoever asks never waits. They are never part of the client, and one that is not there or cannot be translated is an ordinary answer:
 * nothing is said of it, here or in the log.
 *
 * It knows no device: what it has stays good when one is lost.
 */
class TranslatedPrograms {
    public:
    /// Reads a whole file of the game by its name. Called on the thread. False when there is none.
    using ReadFile = std::function<bool(const std::string& name, std::vector<std::byte>& bytes)>;

    /**
     * Nothing is read and no thread is started before the first Find.
     *
     * @param cacheFolder  where the translations are kept; empty for nowhere
     */
    TranslatedPrograms(ReadFile read, std::string cacheFolder);
    /// Waits for the program the thread is at, and for none after it.
    ~TranslatedPrograms();
    TranslatedPrograms(const TranslatedPrograms&) = delete;
    TranslatedPrograms& operator=(const TranslatedPrograms&) = delete;

    /**
     * The SPIR-V of a program, which is asked for by the first call. On one thread, always the same.
     *
     * @return nothing while it is on its way; no words when there is no such program for this client. Words stay where they are as long
     *     as this object lives
     */
    std::optional<std::span<const uint32_t>> Find(const ModernPrograms::GroundProgram& program);

    /** For the tests. */
    struct Counts {
        uint32_t files = 0;
        uint32_t translated = 0;
        uint32_t fromCache = 0;
        uint32_t written = 0;
        uint32_t refused = 0;
        /// Of the thread, for all of it.
        double milliseconds = 0.0;
    };

    Counts GetCounts() const;
    /// Why the last refused program was: for the tests alone.
    std::string LastReason() const;

    /// The name of the file of a program in the game.
    static std::string FileName(std::string_view container, ModernPrograms::Stage stage);
    /// The name of the file of a translation in the cache's folder. The version is not in it: a newer translation takes the place of the old.
    static std::string CacheName(const ModernPrograms::TranslationKey& key);

    private:
    struct Entry {
        std::string container;
        uint32_t entry = 0;
        ModernPrograms::Stage stage = ModernPrograms::Stage::Unknown;
        /// With m_mutex held; the words are not touched any more once it is set.
        bool done = false;
        std::vector<uint32_t> spirv;
    };

    struct OpenFile;

    void Run();
    /// @return false with the reason
    bool Make(OpenFile& file, Entry& entry, Counts& counts, std::string& reason) const;
    bool ReadCache(const ModernPrograms::TranslationKey& key, ModernPrograms::Stage stage, std::vector<uint32_t>& spirv) const;
    bool WriteCache(const ModernPrograms::TranslationKey& key, ModernPrograms::Stage stage, std::span<const uint32_t> spirv) const;

    ReadFile m_read;
    std::string m_cacheFolder;

    mutable std::mutex m_mutex;
    std::condition_variable m_work;
    /// It only grows, at its end: an entry stays where it is.
    std::deque<Entry> m_entries;
    std::deque<Entry*> m_queue;
    Counts m_counts;
    std::string m_lastReason;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace GxVk
