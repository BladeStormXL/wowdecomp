#include "engine/models/ModelLevels.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/base/Profile.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/cmath.h"
#include "engine/models/DetailLevels.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2SceneThreads.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelFileLoad.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/WorldFileNames.h"

// See ModelLevels.h.

namespace {

/// More than any file has: 7 with the whole model.
constexpr uint32_t MOST_LOWER_LEVELS = 15;

/// Behind the models and the skins that are waited for, in the queue of the reads.
constexpr uint8_t LEVEL_PRIORITY = 127;

/// The frames until the programs of the player's files are asked again for a level they were not ready for.
constexpr int32_t TRY_EVERY = 16;
/// How many times they are asked before the level is shown all the same, with the programs of the game.
constexpr uint8_t MOST_TRIES = 60;

/// Roots of one block: a level takes some ten nanoseconds.
constexpr uint32_t CHOOSE_BLOCK = 64;

/// Frees the load of a read that was cancelled too late, once the thread that parses has let go of it.
void FreeCancelledLevel(CAsyncObject* object) {
    const std::unique_ptr<ModelLevelLoad> load(static_cast<ModelLevelLoad*>(object->userParseArg));
    AsyncFileReadDestroyObject(object);
}

void LevelUnloadedCallback(void* param) {
    const ModelLevelLoad& load = *static_cast<ModelLevelLoad*>(param);
    ModelLevel& level = load.shared->m_levels[load.level - 1];
    AsyncFileReadDestroyObject(level.object);
    level.object = nullptr;
    level.state = ModelLevel::State::Refused;
    level.load.reset();
}

/// What is measured for the models of a frame.
struct Chooser {
    const DetailLevels::Values& values;
    const DetailLevels::View& view;

    /// @return whether one of the models wants another level than the one it shows
    bool ChooseTree(CM2Model& root) const {
        return this->Choose(root, root.DistanceTo(this->view.eye), root.m_detailKind);
    }

    /// What hangs on a model is as far as it is.
    bool Choose(CM2Model& model, float distance, DetailLevels::Kind kind) const {
        const CM2Shared& shared = *model.m_shared;
        const uint32_t count = shared.LevelCount();
        bool changes = false;

        if (count > 1 && model.m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
            model.m_wantedLevel = static_cast<uint8_t>(model.LevelIn(this->values, this->view, kind, distance, shared.m_level));
            changes = model.m_wantedLevel != shared.m_level;
        }

        for (CM2Model* child = model.m_attachList; child; child = child->m_attachNext) {
            changes |= this->Choose(*child, distance, kind);
        }

        return changes;
    }
};

} // namespace

uint32_t LowerLevelCount(const ModelData& model) {
    size_t count = 0;

    if (model.skinFiles.size() > model.skinCount) {
        count = model.skinFiles.size() - model.skinCount;
    } else if (model.skinFiles.empty() && model.extras && model.extras->level && model.extras->level->count) {
        count = model.extras->level->count - 1;
    }

    return static_cast<uint32_t>(std::min<size_t>(count, MOST_LOWER_LEVELS));
}

std::string CM2Shared::LevelFileName(uint32_t level) const {
    const ModelData& model = this->Model();
    char name[260];

    if (!model.skinFiles.empty()) {
        const uint32_t number = model.skinFiles[model.skinCount + level - 1];

        if (!number) {
            return {};
        }

        WorldFileNames::Find(number, "skin", name, sizeof(name));
        return name;
    }

    const std::string_view fileName = this->m_fileName;
    snprintf(name, sizeof(name), "_lod%02u.skin", level);
    return std::string(fileName.substr(0, fileName.rfind('.'))) + name;
}

CM2Shared* CM2Shared::AskLevel(uint32_t wanted) {
    JOBS_ASSERT_SERIAL();
    CM2Shared& whole = *this->m_whole;
    STORM_ASSERT(whole.m_loadState == ModelLoadState::Ready);

    for (uint32_t number = std::min<uint32_t>(wanted, static_cast<uint32_t>(whole.m_levels.size())); number; number--) {
        ModelLevel& level = whole.m_levels[number - 1];

        if (level.state == ModelLevel::State::NotAsked) {
            whole.LoadLevel(number);
        }

        if (level.state == ModelLevel::State::Ready) {
            return level.file.get();
        }

        if (level.state == ModelLevel::State::Loading) {
            return nullptr;
        }
    }

    return &whole;
}

void CM2Shared::LoadLevel(uint32_t number) {
    ModelLevel& level = this->m_levels[number - 1];
    level.state = ModelLevel::State::Refused;
    auto load = std::make_unique<ModelLevelLoad>();
    load->shared = this;
    load->level = number;
    load->fileName = this->m_fileName;
    load->skinFileName = this->LevelFileName(number);
    load->model = this->m_model;
    load->skeletonFile = this->m_skeletonFile;
    SFileImpl* file;

    if (load->skinFileName.empty() || !SFile::OpenEx(nullptr, load->skinFileName.c_str(), (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) >> 2, &file)) {
        DebugLog("Model2: %s has no file for its level of detail %u\n", this->m_fileName, number);
        return;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    CAsyncObject* const object = size && load->skinFile.Make(size) ? AsyncFileReadAllocObject() : nullptr;

    if (!object) {
        SFileCloseFile(file);
        return;
    }

    object->file = file;
    object->buffer = load->skinFile.bytes.get();
    object->size = size;
    object->userArg = load.get();
    object->userPostloadCallback = &CM2Shared::LevelLoadedCallback;
    object->userPostUnloadCallback = &LevelUnloadedCallback;
    object->userParseCallback = &ModelLevelLoad::Read;
    object->userParseArg = load.get();
    object->priority = LEVEL_PRIORITY;
    level.state = ModelLevel::State::Loading;
    level.object = object;
    level.load = std::move(load);
    AsyncFileReadObject(object, 0);
}

void CM2Shared::LevelLoadedCallback(void* param) {
    const ModelLevelLoad& load = *static_cast<ModelLevelLoad*>(param);
    load.shared->FinishLoadingLevel(load.level);
}

void CM2Shared::FinishLoadingLevel(uint32_t number) {
    JOBS_ASSERT_SERIAL();
    ModelLevel& level = this->m_levels[number - 1];
    STORM_ASSERT(level.state == ModelLevel::State::Loading);
    const std::unique_ptr<ModelLevelLoad> load = std::move(level.load);
    const bool failed = level.object->readFailed;
    AsyncFileReadDestroyObject(level.object);
    level.object = nullptr;
    level.state = ModelLevel::State::Refused;

    if (failed || !load->refusal.empty()) {
        CGxDevice::Log("Model level refused: %s", failed ? (load->skinFileName + ": the file could not be read").c_str() : load->refusal.c_str());
        return;
    }

    // What the models show of the file is said section by section. A few trees have fewer of them far away.
    if (!std::ranges::equal(load->skin->sections, this->m_skin->sections, {}, &ModelSection::id, &ModelSection::id)) {
        CGxDevice::Log("Model level refused: %s: its sections are not those of the whole model", load->skinFileName.c_str());
        return;
    }

    auto file = std::make_unique<CM2Shared>(this->m_cache);
    file->m_whole = this;
    file->m_level = number;
    file->m_refCount = 0;
    file->m_flags = (this->m_flags & (SHARED_FLAGS::FLAG_DIRECT_ACCESS | SHARED_FLAGS::FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL)) | SHARED_FLAGS::FLAG_MODEL_LOADED | SHARED_FLAGS::FLAG_SKIN_LOADED;
    strcpy(file->m_fileName, this->m_fileName);
    file->m_fileNameWithoutPath = file->m_fileName + (this->m_fileNameWithoutPath - this->m_fileName);
    file->m_pathHash = this->m_pathHash;
    // Beside the file, in an order of its own: GetSortKey.
    file->m_fileNameHash = this->m_fileNameHash + number;
    file->m_number = this->m_number;
    file->m_boundingBox = this->m_boundingBox;
    file->m_textures = this->m_textures;
    file->m_textureCount = this->m_textureCount;
    file->m_billboardBoneCount = this->m_billboardBoneCount;
    file->m_followsOtherBones = this->m_followsOtherBones;
    file->m_model = this->m_model;
    file->m_skeletonFile = this->m_skeletonFile;
    file->m_skeletonKeys = this->m_skeletonKeys;
    file->m_skin = std::move(load->skin);
    file->m_geometry = std::move(load->geometry);
    file->m_geometry->Finish();
    file->m_loadState = ModelLoadState::Ready;
    file->MakeDraws();
    level.file = std::move(file);
    level.state = ModelLevel::State::Ready;
}

void CM2Shared::CancelLevels() {
    for (ModelLevel& level : this->m_levels) {
        STORM_ASSERT(!level.file || !level.file->m_refCount);

        if (level.object && !AsyncFile::Cancel(level.object, FreeCancelledLevel)) {
            // A thread still parses the file: the load goes at the end of that read.
            level.load.release();
        }

        level.object = nullptr;
    }

    this->m_levels.clear();
}

float CM2Model::DistanceTo(const C3Vector& eye) const {
    const C44Matrix& matrix = this->m_worldTransform;
    const float dx = matrix.d0 - eye.x;
    const float dy = matrix.d1 - eye.y;
    const float dz = matrix.d2 - eye.z;
    const float scale = CMath::sqrt_(matrix.a0 * matrix.a0 + matrix.a1 * matrix.a1 + matrix.a2 * matrix.a2);
    return std::max(CMath::sqrt_(dx * dx + dy * dy + dz * dz) - this->m_shared->Model().radius * scale, 0.0f);
}

uint32_t CM2Model::LevelIn(const DetailLevels::Values& values, const DetailLevels::View& view, DetailLevels::Kind kind, float distance, uint32_t shown) const {
    const ModelExtras* const extras = this->m_shared->Model().extras;
    const float density = extras && extras->level ? extras->level->density : 0.0f;
    return DetailLevels::ModelLevel(values, view, kind, density, distance, this->m_shared->LevelCount(), shown);
}

void CM2Model::PointAtLevel(CM2Shared& file) {
    STORM_ASSERT(&file.Whole() == &this->m_shared->Whole());
    this->ReleaseMaterials();
    file.AddRef();
    this->m_shared->Release();
    this->m_shared = &file;

    // Joined again: the parts it had are those of the other level.
    if (this->m_joinsVisible) {
        this->OptimizeVisibleGeometry();
    }
}

void CM2Model::ShowLevel(uint32_t wanted) {
    JOBS_ASSERT_SERIAL();
    CM2Shared* const file = this->m_shared->AskLevel(wanted);

    if (!file || file == this->m_shared) {
        return;
    }

    if (this->m_lastFilePrograms != FilePrograms::Yes) {
        this->PointAtLevel(*file);
        return;
    }

    // The other programs would draw it for some frames, and it would be seen: it waits as it is.
    CM2Shared* const shown = this->m_shared;
    const int32_t frame = g_theGxDevicePtr->m_frameCount;

    if (frame < this->m_nextLevelTry) {
        return;
    }

    this->PointAtLevel(*file);

    if (ModelFilePrograms::Decide(*this->m_scene, *this)) {
        this->m_levelTries = 0;
        return;
    }

    if (this->m_levelTries++ < MOST_TRIES) {
        this->m_nextLevelTry = frame + TRY_EVERY;
        this->PointAtLevel(*shown);
        this->m_lastFilePrograms = FilePrograms::Yes;
        return;
    }

    this->m_levelTries = 0;
}

bool CM2Model::IsMuted(const ModelEmitter& emitter) const {
    const uint32_t level = this->m_shared->m_level;
    const ModelData& data = this->m_shared->Model();

    if (!level || emitter.bone >= data.skeleton->bones.Count()) {
        return false;
    }

    const bool says = data.extras && data.extras->level;
    const uint32_t muted = DetailLevels::MutedBoneFlag(says ? std::span<const uint8_t>(data.extras->level->particleBoneLevel) : std::span<const uint8_t>(), level);
    return (data.skeleton->bones.flags[emitter.bone] & muted) != 0;
}

void CM2Scene::ChooseLevels(const DetailLevels::View& view) {
    PROFILE_ZONE_N("M2 levels of detail");
    static std::vector<uint8_t> s_changes;
    const TSGrowableArray<CM2Model*>& roots = this->m_animateRoots;
    const Chooser chooser = { DetailLevels::Read(), view };
    s_changes.assign(roots.m_count, 0);

    this->ForModels(roots.m_count, CHOOSE_BLOCK, [&roots, &chooser](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            s_changes[i] = chooser.ChooseTree(*roots.m_data[i]);
        }
    });

    const auto show = [](const auto& self, CM2Model& model) -> void {
        if (model.m_shared->LevelCount() > 1 && model.m_runtimeFlags & M2_FLAGS::M2_INITIALIZED && model.m_wantedLevel != model.m_shared->m_level) {
            model.ShowLevel(model.m_wantedLevel);
        }

        for (CM2Model* child = model.m_attachList; child; child = child->m_attachNext) {
            self(self, *child);
        }
    };

    for (uint32_t i = 0; i < roots.m_count; i++) {
        if (s_changes[i]) {
            show(show, *roots.m_data[i]);
        }
    }
}
