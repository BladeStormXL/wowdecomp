#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include "engine/models/M2Data.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"

class CAsyncObject;
struct CGxBuf;
struct CGxPool;
class CM2Cache;
class CM2Model;
struct CM2SequencePlayBack;
class CM2Shared;
class CShaderEffect;
class ModelMaterials;
class SFileImpl;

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
    uint16_t m_sequenceBufferIndex;
    TSList<CM2SequencePlayBack> m_playbacks;

    CM2SequenceLoad();
    ~CM2SequenceLoad();
};

class CM2Shared {
    public:
    enum SHARED_FLAGS : uint32_t {
        FLAG_NONE = 0,
        FLAG_MODEL_LOADED = 1,
        FLAG_SKIN_LOADED = 2,
        FLAG_DIRECT_ACCESS = 4,
        FLAG_OWNS_REORDERED_VERTICES = 8,
        FLAG_SEQUENCE_CALLBACK = 0x10,
        FLAG_SEQUENCE_CLEAR_PENDING = 0x20,
        FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL = 0x40,
        FLAG_SEQUENCE_CALLBACK_MASK = 0x30u,
        FLAG_INITIALIZATION_MASK = 0x7Fu,
    };

    uint32_t m_refCount;
    CM2Cache* m_cache;
    uint32_t m_flags;
    CAsyncObject* m_asyncObject;
    CM2Model* m_callbackList;
    CM2Model** m_callbackListTail;
    TSList<CM2SequenceLoad> m_sequenceLoads;
    uint32_t m_lowPrioritySequenceCapacity;
    uint8_t** m_lowPrioritySequenceBuffers;
    uint32_t m_lowPrioritySequenceCount;
    CM2Shared** m_freePrev;
    CM2Shared* m_freeNext;
    uint32_t m_freeTime;
    char m_fileName [260];
    char* m_fileNameWithoutPath;
    CM2Shared** m_previous;
    CM2Shared* m_next;
    uint32_t m_fileNameHash;
    M2Data* m_data;
    CAaBox m_boundingBox;
    uint32_t m_fileSize;
    M2SkinProfile* m_skinData;
    HTEXTURE* m_textures;
    CGxPool* m_indexPool;
    CGxBuf* m_indexBuf;
    CGxPool* m_vertexPool;
    CGxBuf* m_vertexBuf;
    CShaderEffect** m_effects;
    M2SkinSection* m_skinSections;
    uint16_t m_billboardBoneCount;
    uint32_t m_lastUsedTime;
    TSLink<CM2Shared> m_updateLink;
    /// In the order the files were asked for. It tells apart two that share a name: GetSortKey.
    uint32_t m_number;
    /// Null until a model of the file asks for them: GetMaterials.
    std::unique_ptr<ModelMaterials> m_materials;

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
    void DestroyBuffers();
    /**
     * The place of the file among the others in the sorts of a frame. It comes from its name first: two runs may ask for
     * files in another order, which follows the reads of the disk.
     */
    uint64_t GetSortKey() const {
        return static_cast<uint64_t>(this->m_fileNameHash) << 32 | this->m_number;
    }
    int32_t FinishLoading();
    int32_t FinishLoadingLowPrioritySequence(uint32_t sequenceIndex, uint8_t* buffer, uint32_t size);
    int32_t FinishLoadingLowPrioritySequence(uint32_t sequenceIndex, CAsyncObject* object);
    int32_t FinishLoadingSkinProfile(uint32_t size);
    uint32_t GetSkinProfileIndex(uint32_t maxBones);
    /**
     * Whether models of this file can be drawn as a group. The groups are drawn after the single models, so this decides the
     * order of surfaces at the same depth: it is the original's rule, two models in one draw of 16 bit indices and in the
     * registers for bones, though neither limits a draw of instances.
     */
    bool DrawsInGroups() const;
    CShaderEffect* GetEffect(M2Batch* batch);
    CShaderEffect* GetEffect(uint32_t textureCount, uint16_t shader, uint16_t textureCoordComboIndex);
    /**
     * What our own programs need to draw the batches of the skin, made the first time. On the main thread, once the skin is loaded.
     */
    ModelMaterials& GetMaterials();
    int32_t Initialize();
    int32_t InitializeSkinProfile();
    int32_t Load(SFileImpl* file, int32_t flags, CAaBox* boundingBox);
    CM2SequenceLoad* LoadLowPrioritySequence(uint16_t sequenceIndex);
    int32_t LoadSkinProfile(uint32_t profile);
    void Release();
    int32_t SetIndices();
    int32_t SetVertices(uint32_t texCoordIndex);
    void SubstituteSimpleShaders();
    void SubstituteSpecializedShaders();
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
