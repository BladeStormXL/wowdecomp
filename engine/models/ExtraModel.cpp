#include "engine/models/ExtraModel.h"
#include <algorithm>
#include <map>
#include <span>
#include <utility>
#include "engine/base/Jobs.h"
#include "engine/models/data/ModelData.h"

// See ExtraModel.h.

namespace {

/// Those in use. A model that has one keeps both skeletons: a pair that is found again is the same two.
std::map<std::pair<const SkeletonData*, const SkeletonData*>, std::weak_ptr<const ExtraModelBones>> s_bones;

} // namespace

std::shared_ptr<const ExtraModelBones> ExtraModelBones::Of(const SkeletonData& model, const SkeletonData& body) {
    JOBS_ASSERT_SERIAL();
    const std::pair key(&model, &body);

    if (const auto found = s_bones.find(key); found != s_bones.end()) {
        if (std::shared_ptr<const ExtraModelBones> bones = found->second.lock()) {
            return bones;
        }
    }

    const std::shared_ptr<ExtraModelBones> bones = std::make_shared<ExtraModelBones>();
    const std::span<const uint32_t> names = body.bones.nameHash;
    bones->ofBody.assign(model.bones.Count(), BODY);
    bones->isSameOrder = !bones->ofBody.empty();

    for (size_t i = 0; i < bones->ofBody.size(); i++) {
        const uint32_t name = model.bones.nameHash[i];
        const uint16_t parent = model.bones.parent[i];

        // A name of 0 is that of a file without names.
        if (const auto place = std::ranges::find(names, name); name && place != names.end()) {
            bones->ofBody[i] = static_cast<uint16_t>(place - names.begin());
        } else if (parent != ModelBones::NO_PARENT) {
            bones->ofBody[i] = bones->ofBody[parent];
        }

        bones->isSameOrder &= bones->ofBody[i] == i;
    }

    std::erase_if(s_bones, [](const auto& entry) { return entry.second.expired(); });
    s_bones[key] = bones;
    return bones;
}
