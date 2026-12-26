#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <typeinfo>
#include <utility>
#include "engine/models/M2Shared.h"
#include "engine/base/Handle.h"
#include "engine/base/Jobs.h"
#include "engine/base/SIMD.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/ModelBatchSurfaces.h"
#include "engine/models/ModelFileLoad.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelKeysLoad.h"
#include "engine/models/ModelLevels.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/ModelSkeletonFile.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/WorldFileNames.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/CImVector.h"

/// Frees the load of a read that was cancelled too late, once the thread that parses has let go of it.
static void FreeCancelledLoad(CAsyncObject* object) {
    const std::unique_ptr<ModelFileLoad> load(static_cast<ModelFileLoad*>(object->userParseArg));
    AsyncFileReadDestroyObject(object);
}

static void FreeCancelledKeys(CAsyncObject* object) {
    const std::unique_ptr<ModelKeysLoad> keys(static_cast<ModelKeysLoad*>(object->userParseArg));
    AsyncFileReadDestroyObject(object);
}

uint32_t CM2Shared::AddRef() {
    if (this->m_whole != this) {
        this->m_whole->AddRef();
        return ++this->m_refCount;
    }

    if (!this->m_refCount && this->m_cache) {
        if (this->m_freePrev) {
            *this->m_freePrev = this->m_freeNext;
        }

        if (this->m_freeNext) {
            this->m_freeNext->m_freePrev = this->m_freePrev;
        } else {
            this->m_cache->m_freeTail = this->m_freePrev;
        }

        this->m_freePrev = nullptr;
        this->m_freeNext = nullptr;
        this->m_freeTime = 0;
    }

    return ++this->m_refCount;
}

int32_t CM2Shared::CallbackWhenLoaded(CM2Model* model) {
    STORM_ASSERT(model);
    STORM_ASSERT(!model->m_callbackPrev);
    STORM_ASSERT(!model->m_callbackNext);
    STORM_ASSERT(m_callbackList != model);

    if (!(model->m_creationFlags & CM2Model::INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND)) {
        if ((this->m_flags & SHARED_FLAGS::FLAG_MODEL_LOADED) && (this->m_flags & SHARED_FLAGS::FLAG_SKIN_LOADED)) {
            model->InitializeLoaded();
            return 1;
        }

        model->LinkToCallbackListTail();
    }

    return 1;
}

void CM2Shared::LoadFailedCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    AsyncFileReadDestroyObject(shared->m_asyncObject);
    shared->m_asyncObject = nullptr;
}

bool CM2Shared::SetBuffers() {
    if (!this->m_geometry || !this->m_geometry->FillBuffers()) {
        return false;
    }

    g_theGxDevicePtr->PrimIndexPtr(this->m_geometry->IndexBuffer());
    GxPrimVertexPtr(this->m_geometry->VertexBuffer(), GxVBF_PBNT2);
    return true;
}

ModelMaterials& CM2Shared::GetMaterials() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_flags & SHARED_FLAGS::FLAG_SKIN_LOADED);

    if (this->m_materials) {
        return *this->m_materials;
    }

    const ModelSkinGeometry geometry = { this->m_geometry->Vertices(), this->m_geometry->Indices(), this->m_skin->sections };
    this->m_materials = std::make_unique<ModelMaterials>(FindBatchSurfaces(*this->m_model, *this->m_skin, this->GetDraws().drawn, geometry));
    return *this->m_materials;
}

void CM2Shared::MakeDraws() {
    if (!this->m_draws) {
        // The log has it once for a file: its levels are drawn alike.
        this->m_draws = MakeModelDraws(*this->m_model, *this->m_skin, this->m_whole == this ? this->m_fileName : nullptr);
    }
}

void CM2Shared::DestroyBuffers() {
    if (this->m_geometry) {
        this->m_geometry->ReleaseBuffers();
    }
}

bool CM2Shared::DrawsInGroups() const {
    const ModelSkin& skin = *this->m_skin;
    return skin.indexCount * 2 <= 0x10000 && std::ranges::none_of(skin.sections, [&](const ModelSection& section) { return section.boneCount * 2u > skin.boneCountMax; });
}

int32_t CM2Shared::FinishLoadingSkinProfile() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);

    if (this->m_load->Refused()) {
        return this->Refuse(this->m_load->refusal);
    }

    this->m_load->geometry->Finish();
    this->m_skeletonFile = std::move(this->m_load->skeletonFile);
    this->m_model = std::move(this->m_load->model);
    this->m_skin = std::move(this->m_load->skin);
    this->m_geometry = std::move(this->m_load->geometry);
    this->m_load.reset();

    const std::span<const ModelSequence> sequences = this->m_model->skeleton->sequences;
    this->m_sequenceKeys.resize(sequences.size());

    if (this->m_skeletonFile) {
        if (!this->m_skeletonFile->refusal.empty()) {
            CGxDevice::Log("Parent of a skeleton refused: %s", std::exchange(this->m_skeletonFile->refusal, {}).c_str());
        }

        this->m_skeletonKeys = &this->m_skeletonFile->keys;
    } else {
        this->m_ownSkeletonKeys.resize(sequences.size());
    }

    for (uint32_t i = 0; i < sequences.size(); i++) {
        ModelKeysState state = sequences[i].flags & ModelSequence::F_KEYS_HELD ? ModelKeysState::Here : ModelKeysState::Apart;

        // Many newer files list sequences they have no key for, here or elsewhere. Those of a skeleton several files use may come
        // with another model, whose own list names their file.
        if (std::string fileName; state == ModelKeysState::Apart && !(this->m_skeletonFile && this->HasLateSkeletonKeys(i)) && !this->FindKeysFile(i, fileName)) {
            state = ModelKeysState::Refused;
        }

        this->m_keysStates.push_back(state);
    }

    this->m_billboardBoneCount = this->m_model->skeleton->drivenBones;
    this->m_levels.resize(LowerLevelCount(*this->m_model));
    this->m_loadState = ModelLoadState::Ready;

    this->m_flags |= SHARED_FLAGS::FLAG_SKIN_LOADED;

    while (this->m_callbackList) {
        CM2Model* model = this->m_callbackList;
        STORM_ASSERT(model->m_callbackPrev);
        STORM_ASSERT(*model->m_callbackPrev == m_callbackList);
        model->UnlinkFromCallbackList();
        model->InitializeLoaded();
    }

    return 1;
}

CM2Shared::CM2Shared(CM2Cache* cache) {
    this->m_flags &= ~SHARED_FLAGS::FLAG_INITIALIZATION_MASK;
    this->m_cache = cache;
    this->m_callbackList = nullptr;
    this->m_refCount = 1;
    this->m_asyncObject = nullptr;
    this->m_callbackListTail = &this->m_callbackList;
    this->m_freePrev = nullptr;
    this->m_freeNext = nullptr;
    this->m_freeTime = 0;
    this->m_fileNameWithoutPath = nullptr;
    this->m_previous = nullptr;
    this->m_next = nullptr;
    this->m_pathHash = 0;
    this->m_fileNameHash = 0;
    this->m_textures = nullptr;
    this->m_textureCount = 0;
    this->m_billboardBoneCount = 0;
    this->m_lastUsedTime = 0;
    this->m_fileName[0] = '\0';
}

bool CM2Shared::FinishLoadingLowPrioritySequence(CM2SequenceLoad& load) {
    JOBS_ASSERT_SERIAL();
    ModelKeysLoad& keys = *load.m_keys;

    if (load.m_asyncObject->readFailed) {
        keys.refusal = keys.fileName + ": the file could not be read";
    }

    if (!keys.refusal.empty()) {
        CGxDevice::Log("Model keys refused: %s", keys.refusal.c_str());
    }

    for (ModelKeysLoad::Part& part : keys.parts) {
        STORM_ASSERT(this->m_keysStates[part.sequence] == ModelKeysState::Loading);

        if (!keys.refusal.empty()) {
            this->m_keysStates[part.sequence] = ModelKeysState::Refused;
            continue;
        }

        this->m_keysStates[part.sequence] = ModelKeysState::Here;
        this->m_sequenceKeys[part.sequence] = std::move(part.model);

        // Another model may have brought those of a skeleton they share meanwhile: they stay where they are.
        if (std::unique_ptr<const ModelSequenceKeys>& place = (*this->m_skeletonKeys)[part.sequence]; !place) {
            place = std::move(part.skeleton);
        }
    }

    return keys.refusal.empty();
}

/** Lets go of the read of a file, which may have failed: the load then says so, whatever was made of the bytes. */
static void EndRead(CAsyncObject*& object, ModelFileLoad& load, const std::string& fileName) {
    if (object->readFailed) {
        load.refusal = fileName + ": the file could not be read";
    }

    AsyncFileReadDestroyObject(object);
    object = nullptr;
}

void CM2Shared::SkinProfileLoadedCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    EndRead(shared->m_asyncObject, *shared->m_load, shared->m_load->skinFileName);

    // The models it initializes may let go of the file.
    shared->AddRef();
    shared->FinishLoadingSkinProfile();
    shared->Release();
}

bool CM2Shared::Read(SFileImpl* file, ModelFileBytes& bytes, void (*parse)(void*), void (*loaded)(void*), uint8_t priority, bool urgent) {
    STORM_ASSERT(!this->m_asyncObject);

    if (!bytes.Make(SFileGetFileSize(file, nullptr))) {
        return false;
    }

    CAsyncObject* const object = AsyncFileReadAllocObject();

    if (!object) {
        return false;
    }

    object->file = file;
    object->buffer = bytes.bytes.get();
    object->size = bytes.size;
    object->userArg = this;
    object->userPostloadCallback = loaded;
    object->userPostUnloadCallback = &CM2Shared::LoadFailedCallback;
    object->userParseCallback = parse;
    object->userParseArg = this->m_load.get();
    object->priority = priority;
    this->m_asyncObject = object;
    AsyncFileReadObject(object, urgent);

    return true;
}

int32_t CM2Shared::Refuse(const std::string& reason) {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);
    CGxDevice::Log("Model refused: %s", reason.c_str());
    // The models stay, and ask on: they find nothing.
    this->m_flags &= ~SHARED_FLAGS::FLAG_MODEL_LOADED;
    this->m_load.reset();
    this->m_loadState = ModelLoadState::Refused;

    return 0;
}

int32_t CM2Shared::LoadSkinProfile() {
    const std::string& fileName = this->m_load->skinFileName;
    SFileImpl* file;

    if (!SFile::OpenEx(nullptr, fileName.c_str(), (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) >> 2, &file)) {
        return this->Refuse(this->m_fileName + std::string(": its skin is not there: ") + fileName);
    }

    if (!SFileGetFileSize(file, nullptr) || !this->Read(file, this->m_load->skinFile, &ModelFileLoad::ReadSkinFile, &CM2Shared::SkinProfileLoadedCallback, 125, true)) {
        SFileCloseFile(file);
        return this->Refuse(fileName + ": the file is empty, or there is no memory for it");
    }

    return 1;
}

/// How many bones a draw of the programs of the original may name.
static uint32_t GetNamedBones(const CM2Cache& cache) {
    uint32_t maxBones = 256;

    if (cache.m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS) {
        uint32_t constants = g_theGxDevicePtr->Caps().m_shaderConstants[0];
        uint32_t bones = (constants > 0xC0 ? constants - 64 : constants - 32) / 3;

        if (bones < maxBones) {
            maxBones = bones;
        }
    }

    return maxBones;
}

const char* CM2Shared::TextureName(const ModelData& model, uint32_t texture, char (&buffer)[260]) {
    const ModelFile& file = model.textures[texture].file;
    const char* const name = model.Name(file);

    if (*name || !file.id) {
        return name;
    }

    WorldFileNames::Find(file.id, "blp", buffer, sizeof(buffer));
    return buffer;
}

void CM2Shared::CreateTextures() {
    const ModelData& model = *this->m_load->model;
    this->m_textureCount = static_cast<uint32_t>(model.textures.size());
    this->m_textures = static_cast<HTEXTURE*>(SMemAlloc(sizeof(HTEXTURE) * this->m_textureCount, __FILE__, __LINE__, 8));

    for (uint32_t i = 0; i < this->m_textureCount; i++) {
        char buffer[260];
        const char* const name = TextureName(model, i, buffer);

        if (*name) {
            CGxTexFlags texFlags;
            texFlags.m_filter = GxTex_LinearMipLinear;
            texFlags.m_wrapU = 1;
            texFlags.m_wrapV = 1;

            uint32_t flags = (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) ? 2 : 0;

            if (this->m_flags & SHARED_FLAGS::FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL) {
                flags |= 0x30;
            }

            this->m_textures[i] = TextureCreate(name, texFlags, &GetGlobalStatusObj(), flags);
        } else {
            static const uint32_t white = 0xFFFFFFFF;
            this->m_textures[i] = TextureCreateSolid(*reinterpret_cast<const CImVector*>(&white));
        }
    }
}

int32_t CM2Shared::FinishLoading() {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_loadState == ModelLoadState::Loading);

    if (this->m_load->Refused()) {
        return this->Refuse(this->m_load->refusal);
    }

    if (!this->LoadSkinProfile()) {
        return 0;
    }

    this->CreateTextures();

    this->m_flags |= SHARED_FLAGS::FLAG_MODEL_LOADED;

    return 1;
}

void CM2Shared::LoadSucceededCallback(void* param) {
    CM2Shared* shared = static_cast<CM2Shared*>(param);
    EndRead(shared->m_asyncObject, *shared->m_load, shared->m_fileName);
    shared->FinishLoading();
}

CM2SequenceLoad::CM2SequenceLoad() {
    this->m_asyncObject = nullptr;
    this->m_shared = nullptr;
    this->m_sequenceIndex = 0;
}

CM2SequenceLoad::~CM2SequenceLoad() {
    this->m_playbacks.Clear();

    if (this->m_asyncObject) {
        AsyncFileReadDestroyObject(this->m_asyncObject);
    }
}

int32_t CM2Shared::Load(SFileImpl* file, int32_t flags, CAaBox* boundingBox) {
    this->m_flags = (this->m_flags & ~SHARED_FLAGS::FLAG_DIRECT_ACCESS) | (flags ? SHARED_FLAGS::FLAG_DIRECT_ACCESS : SHARED_FLAGS::FLAG_NONE);

    if (boundingBox) {
        this->m_boundingBox = *boundingBox;
    }

    this->m_load = std::make_unique<ModelFileLoad>(this->m_fileName, GetNamedBones(*this->m_cache));

    if (!SFileGetFileSize(file, nullptr)) {
        SFileCloseFile(file);
        this->Refuse(this->m_fileName + std::string(": the file is empty"));
        return 1;
    }

    return this->Read(file, this->m_load->modelFile, &ModelFileLoad::ReadModelFile, &CM2Shared::LoadSucceededCallback, 126, false);
}

void CM2Shared::FollowOtherBones() {
    if (this->m_whole != this) {
        this->m_whole->FollowOtherBones();
        return;
    }

    if (!this->m_followsOtherBones) {
        this->m_followsOtherBones = true;
        this->m_fileSurfaces.reset();

        for (const ModelLevel& level : this->m_levels) {
            if (level.file) {
                level.file->m_followsOtherBones = true;
                level.file->m_fileSurfaces.reset();
            }
        }
    }
}

void CM2Shared::CancelAllDeferredSequences() {
    for (CM2SequenceLoad* load = this->m_sequenceLoads.Head(); !this->m_sequenceLoads.IsEnd(load); load = this->m_sequenceLoads.RawNext(load)) {
        if (load->m_asyncObject && !AsyncFile::Cancel(load->m_asyncObject, FreeCancelledKeys)) {
            // A thread still parses the file: what it works on goes at the end of that read.
            load->m_keys.release();
        }

        load->m_asyncObject = nullptr;
    }

    this->m_sequenceLoads.Clear();
}

CM2Shared::~CM2Shared() {
    STORM_ASSERT(!m_freePrev);
    STORM_ASSERT(!m_freeNext);

    this->CancelAllDeferredSequences();
    this->CancelLevels();

    if (this->m_asyncObject && !AsyncFile::Cancel(this->m_asyncObject, FreeCancelledLoad)) {
        // A thread still parses the file: the load goes at the end of that read.
        this->m_load.release();
    }

    if (this->m_cache) {
        if (this->m_previous) {
            *this->m_previous = this->m_next;
        }

        if (this->m_next) {
            this->m_next->m_previous = this->m_previous;
        }

        this->m_previous = nullptr;
        this->m_next = nullptr;
        this->m_updateLink.Unlink();
    }

    if (this->m_textures && this->m_whole == this) {
        for (uint32_t i = 0; i < this->m_textureCount; i++) {
            if (this->m_textures[i]) {
                HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[i]));
            }
        }

        SMemFree(this->m_textures, __FILE__, __LINE__, 0);
    }

    this->DestroyBuffers();
}

void CM2Shared::LowPrioritySequenceLoadedCallback(void* param) {
    CM2SequenceLoad* load = static_cast<CM2SequenceLoad*>(param);
    CM2Shared* shared = load->m_shared;

    STORM_ASSERT(shared);

    // The models it moves may let go of the file.
    shared->AddRef();
    shared->m_flags |= SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK;

    if (!shared->FinishLoadingLowPrioritySequence(*load)) {
        // What plays goes on.
        load->m_playbacks.Clear();
    }

    const SkeletonData& skeleton = *shared->m_model->skeleton;
    CM2SequencePlayBack* playback = load->m_playbacks.Head();

    while (!load->m_playbacks.IsEnd(playback)) {
        CM2SequencePlayBack* next = load->m_playbacks.RawNext(playback);

        if (playback->m_flags & CM2SequencePlayBack::FLAGS::CANCELED) {
            load->m_playbacks.DeleteNode(playback);
            playback = next;
            continue;
        }

        CM2Model* model = playback->m_model;
        // A model without bones plays on the one place it moves with.
        const uint32_t boneId = playback->m_boneIndex < skeleton.bones.Count() ? static_cast<uint32_t>(skeleton.bones.keyBone[playback->m_boneIndex]) : M2_KEY_BONE_NONE;

        if (model->OnSequenceInterrupted(boneId, playback->m_boneIndex)) {
            uint16_t boneIndex = playback->m_boneIndex;
            M2ModelBone* bone = &model->m_bones[boneIndex];

            if (playback->m_flags & CM2SequencePlayBack::FLAGS::PRIMARY) {
                const ModelSequence& sequence = skeleton.sequences[load->m_sequenceIndex];
                bone->sequenceId = sequence.id;
                bone->variationIndex = sequence.variation;
                model->SetPrimaryBoneSequence(load->m_sequenceIndex, playback->m_boneIndex, playback->m_fallback, playback->m_time, playback->m_speed, playback->m_flags & CM2SequencePlayBack::FLAGS::BLEND);
                bone->sequence.m_pickRandomVariation = playback->m_flags & CM2SequencePlayBack::FLAGS::PICK_RANDOM_VARIATION;
            } else {
                model->SetSecondaryBoneSequence(load->m_sequenceIndex, boneIndex, playback->m_fallback, playback->m_time, playback->m_speed);
                bone->secondarySequence.m_pickRandomVariation = playback->m_flags & CM2SequencePlayBack::FLAGS::PICK_RANDOM_VARIATION;
            }

            playback->m_model = nullptr;
        }

        playback = next;
    }

    load->~CM2SequenceLoad();
    SMemFree(load, typeid(CM2SequenceLoad).name(), SLOG_OBJECT, 0);
    shared->m_flags &= ~SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK;
    shared->Release();
}

void CM2Shared::LowPrioritySequenceFailedCallback(void* param) {
    CM2SequenceLoad* load = static_cast<CM2SequenceLoad*>(param);
    load->~CM2SequenceLoad();
    SMemFree(load, typeid(CM2SequenceLoad).name(), SLOG_OBJECT, 0);
}

ModelKeysState CM2Shared::GetKeysState(uint32_t sequence) const {
    if (this->m_whole != this) {
        return this->m_whole->GetKeysState(sequence);
    }

    if (sequence >= this->m_keysStates.size()) {
        return ModelKeysState::Refused;
    }

    if (this->m_keysStates[sequence] == ModelKeysState::Apart && this->GetSkeletonKeys(sequence) && !this->HasLateKeys(sequence)) {
        // Another model has brought those of the skeleton they share, and this one has none of its own.
        return ModelKeysState::Here;
    }

    return this->m_keysStates[sequence];
}

bool CM2Shared::HasLateKeys(uint32_t sequence) const {
    return sequence < this->m_model->lateKeys.size() && !this->m_model->lateKeys[sequence].empty();
}

bool CM2Shared::HasLateSkeletonKeys(uint32_t sequence) const {
    const SkeletonData& skeleton = *this->m_model->skeleton;
    return sequence < skeleton.lateKeys.size() && !skeleton.lateKeys[sequence].empty();
}

bool CM2Shared::FindKeysFile(uint32_t index, std::string& fileName) const {
    const SkeletonData& skeleton = *this->m_model->skeleton;

    while (skeleton.sequences[index].flags & ModelSequence::F_ALIAS) {
        index = skeleton.sequences[index].aliasNext;
    }

    const ModelSequence& sequence = skeleton.sequences[index];
    const bool ofParent = skeleton.ParentSequence(index) != SkeletonData::NONE;
    const std::span<const SkeletonData::KeysFile> files = this->m_model->keysFiles.empty() || ofParent ? skeleton.keysFiles : this->m_model->keysFiles;
    char name[260];

    if (files.empty() && !this->m_model->filesByNumber) {
        const std::string_view model = this->m_fileName;
        snprintf(name, sizeof(name), "%04d-%02d.anim", sequence.id, sequence.variation);
        fileName = std::string(model.substr(0, model.rfind('.'))) + name;
        return true;
    }

    for (const SkeletonData::KeysFile& file : files) {
        if (file.id == sequence.id && file.variation == sequence.variation && file.file) {
            WorldFileNames::Find(file.file, "anim", name, sizeof(name));
            fileName = name;
            return true;
        }
    }

    return false;
}

CM2SequenceLoad* CM2Shared::LoadLowPrioritySequence(uint16_t sequenceIndex) {
    JOBS_ASSERT_SERIAL();

    if (this->m_whole != this) {
        return this->m_whole->LoadLowPrioritySequence(sequenceIndex);
    }

    STORM_ASSERT(this->m_loadState == ModelLoadState::Ready);
    STORM_ASSERT(this->GetKeysState(sequenceIndex) == ModelKeysState::Apart);

    std::string fileName;

    if (!this->FindKeysFile(sequenceIndex, fileName)) {
        DebugLog("Model2: %s names no file for the keys of its sequence %d\n", this->m_fileName, sequenceIndex);
        return nullptr;
    }

    SFileImpl* file;

    if (!SFile::OpenEx(nullptr, fileName.c_str(), (this->m_flags & SHARED_FLAGS::FLAG_DIRECT_ACCESS) >> 2, &file)) {
        DebugLog("Model2: File not found: %s\n", fileName.c_str());
        return nullptr;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);

    if (!size) {
        DebugLog("Model2: Empty file: %s\n", fileName.c_str());
        SFileCloseFile(file);
        return nullptr;
    }

    std::unique_ptr<ModelKeysLoad> keys = std::make_unique<ModelKeysLoad>(std::move(fileName), this->m_model, this->m_skeletonFile);
    CAsyncObject* const object = keys->file.Make(size) ? AsyncFileReadAllocObject() : nullptr;

    if (!object) {
        SFileCloseFile(file);
        return nullptr;
    }

    const SkeletonData& skeleton = *this->m_model->skeleton;
    uint16_t index = sequenceIndex;

    do {
        if (this->GetKeysState(index) == ModelKeysState::Apart) {
            ModelKeysLoad::Part& part = keys->parts.emplace_back();
            part.sequence = index;
            part.wantsModel = this->HasLateKeys(index);
            part.wantsSkeleton = !this->GetSkeletonKeys(index) && this->HasLateSkeletonKeys(index);
            this->m_keysStates[index] = ModelKeysState::Loading;

        }

        index = skeleton.sequences[index].aliasNext;
    } while (index != sequenceIndex);

    CM2SequenceLoad* const load = this->m_sequenceLoads.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    load->m_sequenceIndex = sequenceIndex;
    load->m_shared = this;
    load->m_asyncObject = object;
    load->m_keys = std::move(keys);

    object->file = file;
    object->buffer = load->m_keys->file.bytes.get();
    object->size = size;
    object->userArg = load;
    object->userPostloadCallback = &CM2Shared::LowPrioritySequenceLoadedCallback;
    object->userPostUnloadCallback = &CM2Shared::LowPrioritySequenceFailedCallback;
    object->userParseCallback = &ModelKeysLoad::Read;
    object->userParseArg = load->m_keys.get();
    object->isRead = 0;
    object->isProcessed = 0;
    object->priority = 125;
    AsyncFileReadObject(object, 0);

    return load;
}

/// What CM2Shared::Model gives while a file has no model.
static const SkeletonData s_noSkeleton;
static const ModelData s_noModel = { .skeleton = &s_noSkeleton };

const ModelData& CM2Shared::Model() const {
    if (this->m_model) {
        return *this->m_model;
    }

    // Between the file of the model and that of its skin.
    return this->m_load && (this->m_flags & SHARED_FLAGS::FLAG_MODEL_LOADED) ? *this->m_load->model : s_noModel;
}

std::span<const HTEXTURE> CM2Shared::GetTextures() const {
    return this->m_loadState == ModelLoadState::Ready ? std::span<const HTEXTURE>(this->m_textures, this->m_textureCount) : std::span<const HTEXTURE>();
}

void CM2Shared::Release() {
    STORM_ASSERT((int) m_refCount > 0);

    if (this->m_whole != this) {
        this->m_refCount--;
        // It may end the file, and the level with it.
        this->m_whole->Release();
        return;
    }

    if (this->m_refCount-- != 1) {
        return;
    }

    if (this->m_cache && this->m_previous) {
        this->m_freeTime = OsGetAsyncTimeMs();
        this->m_freePrev = this->m_cache->m_freeTail;
        this->m_freeNext = nullptr;
        *this->m_cache->m_freeTail = this;
        this->m_cache->m_freeTail = &this->m_freeNext;
    } else {
        delete this;
    }
}

void M2HeapSort(int32_t (*compare)(uint32_t, uint32_t, const void*), uint32_t* array, uint32_t count, const void* param) {
    if (count <= 1) {
        return;
    }

    // Puts a value in the heap of the first items, from a place that is free.
    auto sink = [=](uint32_t parent, uint32_t size, uint32_t value) {
        for (uint32_t child = 2 * parent + 1; child < size; child = 2 * child + 1) {
            if (child + 1 < size && compare(array[child + 1], array[child], param) > 0) {
                child++;
            }

            if (compare(array[child], value, param) <= 0) {
                break;
            }

            array[parent] = array[child];
            parent = child;
        }

        array[parent] = value;
    };

    for (uint32_t i = count >> 1; i;) {
        i--;
        sink(i, count, array[i]);
    }

    for (uint32_t i = count - 1; i; i--) {
        const uint32_t value = array[i];
        array[i] = array[0];
        sink(0, i, value);
    }
}
