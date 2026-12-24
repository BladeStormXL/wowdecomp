#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "engine/graphics/device/vulkan/Pipelines.h"

namespace GxVk {

/**
 * A program as a file names it: by the hash of its SPIR-V (Program::words), which has to be found elsewhere.
 */
struct ListedProgram {
    uint64_t words = 0;
    std::string entry;
    std::vector<uint32_t> constants;

    bool operator==(const ListedProgram&) const = default;
};

struct ListedPipeline {
    /// The numbers of its programs in PipelineList::programs.
    uint32_t vertex = 0;
    uint32_t pixel = 0;
    /// The sessions that ended since a draw used it.
    uint32_t unused = 0;
    /// Without its programs.
    PipelineDesc desc;
};

/**
 * The pipelines the draws of former sessions used, so that the next one makes them before it draws. There is no code in it and
 * nothing of the driver: it is as good after an update of the driver, which empties the driver's own cache.
 */
struct PipelineList {
    /// A file that would have more loses those that were unused for the longest time.
    static constexpr uint32_t MOST = 2048;
    /// Those no draw used in more sessions than this one are not written.
    static constexpr uint32_t MOST_UNUSED = 20;

    std::vector<ListedProgram> programs;
    std::vector<ListedPipeline> pipelines;
    /// The back buffer of the last session: a pipeline made for it is wanted for the one of the next.
    TargetFormats backBuffer;

    /**
     * @return false when there is no file, or when it is damaged or of another version: the list is then empty
     */
    bool Read(const std::string& file);
    /**
     * Sorts the pipelines, those used last first, leaves out what is too much or too old, with the programs only these had, and
     * writes the rest.
     *
     * @return false when the file cannot be written
     */
    bool Write(const std::string& file);

    /// What a pipeline is from one session to the next, never 0 nor UINT64_MAX: of the list, or of a description with its programs.
    uint64_t Identity(const ListedPipeline& pipeline) const;
    static uint64_t Identity(const PipelineDesc& desc);
};

/**
 * A file that is there while the threads make the pipelines of a list. When one crashes the driver, the next session finds it, and
 * in it those that were being made. A session that is ended by force meanwhile leaves it too: nothing tells the two apart.
 */
class ListMarker {
    public:
    /// How many pipelines are made at once, at most.
    static constexpr uint32_t SLOTS = 9;

    ListMarker() = default;
    ListMarker(const ListMarker&) = delete;
    ListMarker& operator=(const ListMarker&) = delete;
    /// As at the end of a session that crashed: the file stays.
    ~ListMarker();

    /**
     * Takes the file, or makes it. While another client has it, this one goes on without.
     *
     * @return the pipelines (PipelineList::Identity) in the file of a former session, nothing when it left none
     */
    std::optional<std::vector<uint64_t>> Open(const std::string& file);
    /// Says what is made from now on, 0 for nothing. From any thread, each with a slot of its own.
    void Set(uint32_t slot, uint64_t pipeline);
    /// All is made. A file that cannot be deleted says so too.
    void Remove();

    private:
    std::string m_fileName;
    /// A Windows handle, null when there is no file.
    void* m_file = nullptr;
};

} // namespace GxVk
