#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "engine/models/Types.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"

class CAsyncObject;
class CM2Cache;
class CM2Model;
struct CM2SequencePlayBack;
class CM2Shared;
class ModelFileLoad;
struct ModelLevelLoad;
class ModelKeysLoad;
struct ModelFileBytes;
class ModelGeometryStore;
class ModelMaterials;
struct ModelFileSurfaces;
class SFileImpl;
struct ModelData;
struct ModelDraws;
struct ModelSequenceKeys;
struct ModelSkeletonFile;
struct ModelSkin;

struct CM2SequenceLoad : public TSLinkedNode<CM2SequenceLoad> {
    public:
    CAsyncObject* m_asyncObject;
    CM2Shared* m_shared;
    uint16_t m_sequenceIndex;
    /// The argument of the read: a read that is cancelled too late keeps it.
    std::unique_ptr<ModelKeysLoad> m_keys;
    TSList<CM2SequencePlayBack> m_playbacks;

    CM2SequenceLoad();
    ~CM2SequenceLoad();
};

/** How far a file of models is. */
enum class ModelLoadState : uint8_t {
    /// Asked for; its file or its skin is not read yet.
    Loading,
    /// Read whole: everything a model needs to be drawn is there.
    Ready,
    /**
     * The file or its skin is missing, damaged or of a version no reader knows. The file and its models stay alive and
     * nothing of them is drawn. The reason is in the log, once.
     */
    Refused,
};

/** Where the keys of a sequence are. */
enum class ModelKeysState : uint8_t {
    /// In a file of their own that nothing has asked for: LoadLowPrioritySequence.
    Apart,
    /// On their way.
    Loading,
    /// There: in the tracks themselves, or in GetSequenceKeys and GetSkeletonKeys.
    Here,
    /// They will never come: their file is damaged, which the log says once, or a newer model names none for the sequence.
    Refused,
};

/** A lower level of detail of a file of models: CM2Shared::AskLevel. */
struct ModelLevel {
    enum class State : uint8_t {
        /// Nothing has asked for it yet.
        NotAsked,
        Loading,
        Ready,
        /// Its file is missing or damaged, or its sections are not those of the whole model.
        Refused,
    };

    State state = State::NotAsked;
    /// While it is Loading.
    CAsyncObject* object = nullptr;
    std::unique_ptr<ModelLevelLoad> load;
    /// Once it is Ready.
    std::unique_ptr<CM2Shared> file;
};

class CM2Shared {
    public:
    enum SHARED_FLAGS : uint32_t {
        FLAG_NONE = 0,
        FLAG_MODEL_LOADED = 1,
        FLAG_SKIN_LOADED = 2,
        FLAG_DIRECT_ACCESS = 4,
        FLAG_SEQUENCE_CALLBACK = 0x10,
        FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL = 0x40,
        FLAG_INITIALIZATION_MASK = 0x7Fu,
    };

    uint32_t m_refCount;
    CM2Cache* m_cache;
    uint32_t m_flags;
    CAsyncObject* m_asyncObject;
    CM2Model* m_callbackList;
    CM2Model** m_callbackListTail;
    TSList<CM2SequenceLoad> m_sequenceLoads;
    CM2Shared** m_freePrev;
    CM2Shared* m_freeNext;
    uint32_t m_freeTime;
    char m_fileName [260];
    const char* m_fileNameWithoutPath;
    CM2Shared** m_previous;
    CM2Shared* m_next;
    /// Of the whole path: the key of the file in CM2Cache.
    uint32_t m_pathHash;
    /// Of the name without its folder, for GetSortKey.
    uint32_t m_fileNameHash;
    CAaBox m_boundingBox;
    HTEXTURE* m_textures;
    uint32_t m_textureCount;
    uint16_t m_billboardBoneCount;
    uint32_t m_lastUsedTime;
    TSLink<CM2Shared> m_updateLink;
    /// In the order the files were asked for. It tells apart two that share a name: GetSortKey.
    uint32_t m_number;
    /// Null until a model of the file asks for them: GetMaterials.
    std::unique_ptr<ModelMaterials> m_materials;
    /// Null before MakeDraws.
    std::unique_ptr<const ModelDraws> m_draws;
    /// What its batches ask of the programs of the player's files, null until ModelFilePrograms asks.
    std::shared_ptr<ModelFileSurfaces> m_fileSurfaces;
    /// Its bones move although nothing in the file says so: FollowOtherBones.
    bool m_followsOtherBones = false;

    /**
     * A lower level of detail is a CM2Shared too, for the models to point at while they show it: a skin, its vertices and what is made of
     * them are its own. The model, the textures, and the keys with all that loads them are those of the file, whose lower levels
     * belong to it: who has a reference to one has one to the file.
     */
    CM2Shared* m_whole = this;
    /// 0 for the file itself.
    uint32_t m_level = 0;
    /// Of the file: from level 1 on. Empty for a stock one.
    std::vector<ModelLevel> m_levels;
    /// CM2Model::ShowLevel: the programs of the player's files were not ready for it so many times in a row, and are not asked again before
    /// this frame of the device.
    int32_t m_nextTry = 0;
    uint32_t m_tries = 0;

    static void LevelLoadedCallback(void* param);
    static void LoadFailedCallback(void* param);
    static void LoadSucceededCallback(void* param);
    static void LowPrioritySequenceFailedCallback(void* param);
    static void LowPrioritySequenceLoadedCallback(void* param);
    static void SkinProfileLoadedCallback(void* param);

    CM2Shared(CM2Cache* cache);
    ~CM2Shared();
    uint32_t AddRef();
    /// The file of a level, or itself.
    CM2Shared& Whole() const {
        return *this->m_whole;
    }
    /// How many levels of detail the file has, the whole model too. It never changes once it is Ready.
    uint32_t LevelCount() const {
        return 1 + static_cast<uint32_t>(this->m_whole->m_levels.size());
    }
    /**
     * A level of detail of a file that is Ready, or the nearest finer one when it was refused. It is read when it is first asked for. On
     * the main thread.
     *
     * @return    null while it is on its way: what is shown stays
     */
    CM2Shared* AskLevel(uint32_t level);
    /// The name of the file of the skin of a level from 1 on; empty when there is none.
    std::string LevelFileName(uint32_t level) const;
    int32_t CallbackWhenLoaded(CM2Model* model);
    /**
     * Says that the bones of a model of the file take their matrices from those of another model: then none of them stands still, and
     * the vertices are drawn by the bones they name. For all the models of the file from now on.
     */
    void FollowOtherBones();
    void CancelAllDeferredSequences();
    /// Gives back the memory of the card. The next draw takes it again.
    void DestroyBuffers();
    /**
     * The place of the file among the others in the sorts of a frame. It comes from its name first: two runs may ask for
     * files in another order, which follows the reads of the disk.
     */
    uint64_t GetSortKey() const {
        return static_cast<uint64_t>(this->m_fileNameHash) << 32 | this->m_number;
    }
    int32_t FinishLoading();
    /// Puts the keys of a file that was read at their place. False when it is refused.
    bool FinishLoadingLowPrioritySequence(CM2SequenceLoad& load);
    /// The file of the keys of a sequence that is not in the file of the model. False when none is named for it.
    bool FindKeysFile(uint32_t sequence, std::string& fileName) const;
    /// Whether tracks of the model itself have keys in the file of a sequence.
    bool HasLateKeys(uint32_t sequence) const;
    /// The same for those of its skeleton.
    bool HasLateSkeletonKeys(uint32_t sequence) const;
    int32_t FinishLoadingSkinProfile();
    /**
     * Whether models of this file can be drawn as a group. The groups are drawn after the single models, so this decides the
     * order of surfaces at the same depth: it is the original's rule, two models in one draw of 16 bit indices and in the
     * registers for bones, though neither limits a draw of instances.
     */
    bool DrawsInGroups() const;
    /// Finds what the models are drawn with, once the file is Ready and before the first of them is initialized. On the main thread.
    void MakeDraws();
    /// Of a file that has a model that is initialized: ask CM2Model::EnsureInitialized first, a file that was refused has nothing here.
    const ModelDraws& GetDraws() const {
        STORM_ASSERT(m_draws);
        return *this->m_draws;
    }
    /**
     * What our own programs need to draw the batches of the skin, made the first time. On the main thread, once the skin is loaded.
     */
    ModelMaterials& GetMaterials();
    void CreateTextures();
    /// The name of the file of one of ModelData::textures, empty for one the game replaces. `buffer` holds one made from a number.
    static const char* TextureName(const ModelData& model, uint32_t texture, char (&buffer)[260]);
    int32_t Load(SFileImpl* file, int32_t flags, CAaBox* boundingBox);
    /**
     * Has the file of the keys of a sequence read: ModelKeysState::Apart. All the sequences that share the file come with it.
     *
     * @return    where to say what plays once it is there; null when there is no such file, and the sequence stays Apart
     */
    CM2SequenceLoad* LoadLowPrioritySequence(uint16_t sequenceIndex);
    int32_t LoadSkinProfile();
    /// Has a file read into `bytes`, then parsed on a thread of the loads, which has m_load meanwhile. False when it cannot start.
    bool Read(SFileImpl* file, ModelFileBytes& bytes, void (*parse)(void*), void (*loaded)(void*), uint8_t priority, bool urgent);
    /// The file is not one the client can use: nothing of it is drawn. @return    0, for those that say whether they succeeded
    int32_t Refuse(const std::string& reason);
    void Release();
    /// Has the next draws read the vertices and the indices of the file. False when nothing of it can be drawn: ModelGeometryStore::FillBuffers.
    bool SetBuffers();

    /*
     * What the file holds once it is loaded, in the client's own structures.
     *
     * The models of a newer file are not initialized yet, even when it is Ready: they are neither moved nor drawn.
     *
     * The state leaves Loading once, on the main thread, for Ready or for Refused, and never changes again. All that
     * follows is null or empty until it is Ready, then stays the same as long as the file lives, but for the keys that
     * come later. It is read without a lock, from the main thread and from the loops of Jobs: the main thread runs
     * those loops with the others and changes nothing here before they end, so a loop sees one state from its start to
     * its end. JOBS_ASSERT_SERIAL guards what makes the changes.
     */

    ModelLoadState GetLoadState() const {
        return this->m_loadState;
    }

    /// The model, with its skeleton in ModelData::skeleton, its own or one that other files use too.
    const ModelData* GetModelData() const {
        return this->m_model.get();
    }

    /// The same, from the moment the file of the model is read, a little before the state leaves Loading. A model that
    /// holds nothing before, and for a file that is Refused.
    const ModelData& Model() const;

    /// The skin the models are drawn with. Never null for a file that is Ready: one without a skin it can use is Refused.
    const ModelSkin* GetSkin() const {
        return this->m_skin.get();
    }

    /// The vertices and the indices of GetSkin. ModelGeometryStore::Finish has been called.
    ModelGeometryStore* GetGeometry() const {
        return this->m_geometry.get();
    }

    /**
     * One for each of ModelData::textures, in their order; white for one the game replaces. The file holds them: who keeps one
     * longer than the file takes a handle of its own.
     */
    std::span<const HTEXTURE> GetTextures() const;

    /**
     * The keys of a sequence that were read from a file of their own, for the tracks of the model: ModelTrackTime::late.
     *
     * Null while that file is not read, when it is missing or refused, and when it has no key for these tracks. Null too for
     * a sequence whose keys the model holds itself (ModelSequence::F_KEYS_HELD): its tracks have them. An alias has keys of its own here, under its own
     * number. Once there, they stay as long as the file lives. They come on the main thread, between two loops.
     *
     * @param sequence    a number of SkeletonData::sequences; one past their end has no keys
     */
    const ModelSequenceKeys* GetSequenceKeys(uint32_t sequence) const {
        const auto& keys = this->SequenceKeys();
        return sequence < keys.size() ? keys[sequence].get() : nullptr;
    }

    /**
     * The same for the tracks of the skeleton: its bones and its attachments. The two are never exchanged: a track finds its keys
     * by its number among those of its own asset. A skeleton that several files use has one set of keys for all of them.
     */
    const ModelSequenceKeys* GetSkeletonKeys(uint32_t sequence) const {
        return sequence < this->m_skeletonKeys->size() ? (*this->m_skeletonKeys)[sequence].get() : nullptr;
    }

    ModelKeysState GetKeysState(uint32_t sequence) const;

    /// Those of all levels of the file: for the tracks of the model.
    const std::vector<std::unique_ptr<const ModelSequenceKeys>>& SequenceKeys() const {
        return this->m_whole->m_sequenceKeys;
    }

    // Read through the functions above. They are not private: the lists of files need the class to keep a standard layout.
    ModelLoadState m_loadState = ModelLoadState::Loading;
    /// While the state is Loading.
    std::unique_ptr<ModelFileLoad> m_load;
    /// The skeleton of m_model when it is of a file of its own: ModelFileLoad.
    std::shared_ptr<ModelSkeletonFile> m_skeletonFile;
    /// Shared with the threads that parse files of keys.
    std::shared_ptr<const ModelData> m_model;
    std::unique_ptr<const ModelSkin> m_skin;
    std::unique_ptr<ModelGeometryStore> m_geometry;
    /// By the number of the sequence.
    using KeysList = std::vector<std::unique_ptr<const ModelSequenceKeys>>;
    KeysList m_sequenceKeys;
    /// Those of m_skeletonFile when there is one.
    KeysList m_ownSkeletonKeys;
    KeysList* m_skeletonKeys = &m_ownSkeletonKeys;
    std::vector<ModelKeysState> m_keysStates;

    void LoadLevel(uint32_t level);
    void CancelLevels();
    void FinishLoadingLevel(uint32_t level);
};

void M2HeapSort(int32_t (*compare)(uint32_t, uint32_t, const void*), uint32_t* array, uint32_t count, const void* param);
