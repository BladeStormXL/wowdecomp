#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ModelSequenceKeys;
struct SkeletonData;

/**
 * A skeleton of its own file (.skel), which several files of models may name: it is read once, and lives as long as one
 * of them does.
 *
 * What the file holds is read on the thread that asked for it and never changes. The keys that come later, on the
 * main thread, are those of every model that uses the skeleton.
 *
 * A skeleton that names a parent has its sequences too: `data` is then the two as one.
 */
struct ModelSkeletonFile {
    ModelSkeletonFile(uint32_t file);
    ~ModelSkeletonFile();
    ModelSkeletonFile(const ModelSkeletonFile&) = delete;
    ModelSkeletonFile& operator=(const ModelSkeletonFile&) = delete;

    const uint32_t file;
    /// What the file itself holds, and the skeleton it names; null for a file that is missing or refused, and without a
    /// parent that can be read. `data` points into them.
    std::unique_ptr<SkeletonData> own;
    std::shared_ptr<const ModelSkeletonFile> parent;
    std::unique_ptr<const SkeletonData> joined;
    /// What the models use: `joined`, or `own` for a file without a parent. Null when `own` is.
    const SkeletonData* data = nullptr;
    /// Why `data` is null, or why it goes without the parent the file names. CM2Shared logs the second once, and empties it.
    std::string refusal;
    /// By the number of the sequence: those of CM2Shared::GetSkeletonKeys.
    std::vector<std::unique_ptr<const ModelSequenceKeys>> keys;
};

/**
 * The skeleton of a file, read now unless a model has it already. Any thread but the main one may ask: it waits for the
 * disk, or for the thread that is reading the same file.
 *
 * @return    never null
 */
std::shared_ptr<ModelSkeletonFile> GetModelSkeletonFile(uint32_t file);
