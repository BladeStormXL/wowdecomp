#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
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
    /// Reads a whole file of the game by its name, unless it is larger than `most` bytes. Called on the thread. False without the bytes.
    using ReadFile = std::function<bool(const std::string& name, size_t most, std::vector<std::byte>& bytes)>;
    /// ModernPrograms::Translate, or what a test has in its place.
    using Translate = std::function<bool(std::span<const std::byte> program, ModernPrograms::Translation& translation, std::string* reason)>;
    /// A larger file is refused unread.
    static constexpr size_t MOST_FILE_BYTES = 64u << 20;
    /// How long the end of the client waits for a translation.
    static constexpr std::chrono::milliseconds MOST_END{ 2000 };
    /// A translation that takes longer than this does not end: the programs still asked for are answered as if they were not there.
    static constexpr std::chrono::milliseconds MOST_TRANSLATION{ 5000 };

    /**
     * Nothing is read and no thread is started before the first Find.
     *
     * @param cacheFolder  where the translations are kept; empty for nowhere
     */
    TranslatedPrograms(ReadFile read, std::string cacheFolder, Translate translate = {});
    /**
     * Waits for the program the thread is at, and for none after it. A file is waited for as long as it is read, since `read` is the
     * caller's; a translation for MOST_END at most. After that the thread is left alone with what it has, and ends with the process.
     */
    ~TranslatedPrograms();
    TranslatedPrograms(const TranslatedPrograms&) = delete;
    TranslatedPrograms& operator=(const TranslatedPrograms&) = delete;

    /**
     * The SPIR-V of a program, which is asked for by the first call. On one thread, always the same. An answer comes in the end, whatever
     * becomes of the translator.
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
    struct Worker;

    /// Shared with the thread, which may be left behind.
    std::shared_ptr<Worker> m_worker;
    std::thread m_thread;
};

} // namespace GxVk
