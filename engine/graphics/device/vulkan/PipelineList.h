#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "engine/graphics/device/vulkan/WorldPipelines.h"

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
    static constexpr size_t MOST = 2048;

    std::vector<ListedProgram> programs;
    std::vector<ListedPipeline> pipelines;
    /// The back buffer of the last session: a pipeline made for it is wanted for the one of the next.
    TargetFormats backBuffer;

    /**
     * @return false when there is no file, or when it is damaged or of another version: the list is then empty
     */
    bool Read(const std::string& file);
    /**
     * Sorts the pipelines, those used last first, and writes them.
     *
     * @return false when the file cannot be written
     */
    bool Write(const std::string& file);
};

} // namespace GxVk
