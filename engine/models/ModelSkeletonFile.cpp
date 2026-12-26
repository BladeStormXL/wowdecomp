#include "engine/models/ModelSkeletonFile.h"
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include "engine/models/ModelFileLoad.h"
#include "engine/models/data/ModelRead.h"
#include "engine/services/WorldFileNames.h"

// See ModelSkeletonFile.h.

namespace {

/// A skeleton, whether a thread has read it, and whether one has given it the sequences of its parent.
struct Entry : ModelSkeletonFile {
    using ModelSkeletonFile::ModelSkeletonFile;

    std::once_flag wasRead;
    std::once_flag wasJoined;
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
    skeleton.own = ReadSkeleton(bytes.All(), report);

    if (!skeleton.own) {
        skeleton.refusal = report.Text();
    }
}

/// The entry of a skeleton, with what its file holds. Its parent is not looked for.
std::shared_ptr<Entry> ReadEntry(uint32_t file) {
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

/// Gives a skeleton the sequences of its parent. One without a parent that can be read keeps its own.
void Join(ModelSkeletonFile& skeleton) {
    if (!skeleton.own) {
        return;
    }

    skeleton.data = skeleton.own.get();

    if (const uint32_t file = skeleton.own->parentFile; file && file != skeleton.file) {
        std::shared_ptr<const ModelSkeletonFile> parent = ReadEntry(file);

        if (!parent->own) {
            skeleton.refusal = parent->refusal;
        } else if (parent->own->parentFile) {
            // It would let two files keep each other alive: no file of the game does.
            skeleton.refusal = std::to_string(file) + ": skeleton: a parent that has one itself";
        } else {
            Formats::ReadReport report;
            report.file = std::to_string(skeleton.file);
            skeleton.joined = JoinSkeletons(*skeleton.own, *parent->own, report);

            if (skeleton.joined) {
                skeleton.data = skeleton.joined.get();
            } else {
                skeleton.refusal = report.Text();

                // Its own sequences may still have their keys in the files that only the parent names.
                if (skeleton.own->keysFiles.empty()) {
                    skeleton.own->keysFiles = parent->own->keysFiles;
                }
            }

            skeleton.parent = std::move(parent);
        }
    }

    skeleton.keys.resize(skeleton.data->sequences.size());
}

} // namespace

ModelSkeletonFile::ModelSkeletonFile(uint32_t file)
    : file(file) {
}

ModelSkeletonFile::~ModelSkeletonFile() = default;

std::shared_ptr<ModelSkeletonFile> GetModelSkeletonFile(uint32_t file) {
    const std::shared_ptr<Entry> skeleton = ReadEntry(file);
    std::call_once(skeleton->wasJoined, [&] { Join(*skeleton); });
    return skeleton;
}
