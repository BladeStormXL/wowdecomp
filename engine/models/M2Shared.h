#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "engine/models/M2Data.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"

class CAsyncObject;
class CM2Cache;
class CM2Model;
struct CM2SequencePlayBack;
class CM2Shared;
class CShaderEffect;
class ModelFileLoad;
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
struct NearMemoryFree;

class TextureComboList {
    public:
    uint32_t m_count;
    uint16_t* m_data;
};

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
    /// Their file is damaged: they will never come. The reason is in the log, once.
    Refused,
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
    /// The files of keys m_data points into.
    std::vector<std::unique_ptr<std::byte[], NearMemoryFree>> m_stockKeysFiles;
    CM2Shared** m_freePrev;
    CM2Shared* m_freeNext;
    uint32_t m_freeTime;
    char m_fileName [260];
    char* m_fileNameWithoutPath;
    CM2Shared** m_previous;
    CM2Shared* m_next;
    uint32_t m_fileNameHash;
    /// The file in the original's layout, and its skin. Never null: they hold nothing before they are loaded, and for a
    /// newer file, which GetModelData and GetSkin give.
    M2Data* m_data;
    CAaBox m_boundingBox;
    uint32_t m_fileSize;
    M2SkinProfile* m_skinData;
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

    static void LoadFailedCallback(void* param);
    static void LoadSucceededCallback(void* param);
    static void LowPrioritySequenceFailedCallback(void* param);
    static void LowPrioritySequenceLoadedCallback(void* param);
    static void SkinProfileLoadedCallback(void* param);

    CM2Shared(CM2Cache* cache);
    ~CM2Shared();
    uint32_t AddRef();
    void AssignBatchTextureComboIndices();
    int32_t CallbackWhenLoaded(CM2Model* model);
    void CancelAllDeferredSequences();
    void ConvertTextureCombosToValues();
    void ConvertTextureValuesToCombos();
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
    /// Puts the keys of a file that was read at their place, in the original's structures too for a stock file. False when it is refused.
    bool FinishLoadingLowPrioritySequence(CM2SequenceLoad& load);
    /// The file of the keys of a sequence that is not in the file of the model. False when none is named for it.
    bool FindKeysFile(uint32_t sequence, std::string& fileName) const;
    /// Whether tracks of the model itself have keys in the file of a sequence.
    bool HasLateKeys(uint32_t sequence) const;
    int32_t FinishLoadingSkinProfile();
    /**
     * Whether models of this file can be drawn as a group. The groups are drawn after the single models, so this decides the
     * order of surfaces at the same depth: it is the original's rule, two models in one draw of 16 bit indices and in the
     * registers for bones, though neither limits a draw of instances.
     */
    bool DrawsInGroups() const;
    CShaderEffect* GetEffect(M2Batch* batch);
    /// Finds what the models are drawn with, once the file is Ready and before the first of them is initialized. On the main thread.
    void MakeDraws();
    /// Of a file that has a model that is initialized.
    const ModelDraws& GetDraws() const {
        return *this->m_draws;
    }
    /**
     * What our own programs need to draw the batches of the skin, made the first time. On the main thread, once the skin is loaded.
     */
    ModelMaterials& GetMaterials();
    void CreateTextures();
    /// Gives back m_data and m_skinData, which then hold nothing.
    void FreeStockData();
    /// The name of the file of one of ModelData::textures, empty for one the game replaces. `buffer` holds one made from a number.
    static const char* TextureName(const ModelData& model, uint32_t texture, char (&buffer)[260]);
    int32_t InitializeSkinProfile();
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
    void SubstituteSimpleShaders();
    void SubstituteSpecializedShaders();
    /// Makes the original's structures of the bytes of a file, and of its skin.
    bool UseStockModel(std::string& reason);
    bool UseStockKeys(uint32_t sequence, std::span<std::byte> file);
    bool UseStockSkin(std::string& reason);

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
        return sequence < this->m_sequenceKeys.size() ? this->m_sequenceKeys[sequence].get() : nullptr;
    }

    /**
     * The same for the tracks of the skeleton: its bones and its attachments. The two are never exchanged: a track finds its keys
     * by its number among those of its own asset. A skeleton that several files use has one set of keys for all of them.
     */
    const ModelSequenceKeys* GetSkeletonKeys(uint32_t sequence) const {
        return sequence < this->m_skeletonKeys->size() ? (*this->m_skeletonKeys)[sequence].get() : nullptr;
    }

    ModelKeysState GetKeysState(uint32_t sequence) const;

    // Read through the functions above. They are not private: the lists of files need the class to keep a standard layout.
    ModelLoadState m_loadState = ModelLoadState::Loading;
    /// While the state is Loading.
    std::unique_ptr<ModelFileLoad> m_load;
    /// The skeleton of m_model when it is of a file of its own, and the one that names the files of the keys: ModelFileLoad.
    std::shared_ptr<ModelSkeletonFile> m_skeletonFile;
    std::shared_ptr<const ModelSkeletonFile> m_keysSkeletonFile;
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
};

template <class T>
int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2Array<T>& array);

template <class T>
int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2Array<M2Array<T> >& array);

template <class T>
int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2Track<T>& track);

int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2TrackBase& track);
int32_t M2Init(uint8_t* base, uint32_t size, const M2Data& data, M2Particle& particle);
int32_t M2Init(uint8_t* base, uint32_t size, M2Data& data);
void M2HeapSort(int32_t (*compare)(uint32_t, uint32_t, const void*), uint32_t* array, uint32_t count, const void* param);
