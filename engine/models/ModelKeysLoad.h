#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "engine/models/ModelFileLoad.h"

struct ModelSequenceKeys;
struct ModelSkeletonFile;

/**
 * What it takes to load the file of the keys of a sequence (.anim).
 *
 * It is the argument of the read, and it keeps the model and the skeleton: the file of the model may be let go before
 * the thread that parses has ended. Read runs on that thread and touches nothing but the load; before and after,
 * it belongs to the main thread, which hands the keys to CM2Shared.
 */
class ModelKeysLoad {
    public:
    /// A sequence that has its keys in the file: the one that was asked for, then those that share the file with it.
    struct Part {
        uint16_t sequence = 0;
        /// Whether to read the keys of the tracks of the model, and those of the skeleton: false when there are none to
        /// read, or when another model has brought those of a skeleton they share.
        bool wantsModel = false;
        bool wantsSkeleton = false;
        std::unique_ptr<const ModelSequenceKeys> model;
        std::unique_ptr<const ModelSequenceKeys> skeleton;
    };

    ModelKeysLoad(std::string fileName, std::shared_ptr<const ModelData> model, std::shared_ptr<const ModelSkeletonFile> skeletonFile);
    ~ModelKeysLoad();
    ModelKeysLoad(const ModelKeysLoad&) = delete;
    ModelKeysLoad& operator=(const ModelKeysLoad&) = delete;

    void Read();
    /// The same, as a read calls it.
    static void Read(void* load);

    const std::string fileName;
    std::vector<Part> parts;
    /// Why the file cannot be used; empty while nothing is wrong with it.
    std::string refusal;

    ModelFileBytes file;

    private:
    const std::shared_ptr<const ModelData> m_model;
    /// Null for a model that owns its skeleton.
    const std::shared_ptr<const ModelSkeletonFile> m_skeletonFile;
};
