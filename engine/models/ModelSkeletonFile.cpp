#include "engine/models/ModelSkeletonFile.h"
#include <mutex>
#include <unordered_map>
#include "engine/models/ModelFileLoad.h"
#include "engine/models/data/ModelRead.h"
#include "engine/services/WorldFileNames.h"

// See ModelSkeletonFile.h.

namespace {

/// A skeleton, and whether a thread has read it.
struct Entry : ModelSkeletonFile {
    using ModelSkeletonFile::ModelSkeletonFile;

    std::once_flag wasRead;
};

std::mutex s_lock;
/// Those a model has, under s_lock. The table does not keep them alive.
std::unordered_map<uint32_t, std::weak_ptr<Entry>> s_skeletons;

void Read(ModelSkeletonFile& skeleton) {
    char name[260];
    WorldFileNames::Find(skeleton.file, "skel", name, sizeof(name));
    ModelFileBytes bytes;

    if (!bytes.Read(name)) {
        skeleton.refusal = std::string(name) + ": the file is not there, or could not be read";
        return;
    }

    Formats::ReadReport report;
    report.file = name;
    skeleton.data = ReadSkeleton(bytes.All(), report);

    if (skeleton.data) {
        skeleton.keys.resize(skeleton.data->sequences.size());
    } else {
        skeleton.refusal = report.Text();
    }
}

} // namespace

ModelSkeletonFile::ModelSkeletonFile(uint32_t file)
    : file(file) {
}

ModelSkeletonFile::~ModelSkeletonFile() = default;

std::shared_ptr<ModelSkeletonFile> GetModelSkeletonFile(uint32_t file) {
    std::shared_ptr<Entry> skeleton;

    {
        const std::lock_guard lock(s_lock);
        skeleton = s_skeletons[file].lock();

        if (!skeleton) {
            std::erase_if(s_skeletons, [](const auto& entry) { return entry.second.expired(); });
            skeleton = std::make_shared<Entry>(file);
            s_skeletons[file] = skeleton;
        }
    }

    std::call_once(skeleton->wasRead, [&] { Read(*skeleton); });
    return skeleton;
}
