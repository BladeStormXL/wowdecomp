#ifndef ENGINE_SOURCE_MODEL2_M2SHARED_H
#define ENGINE_SOURCE_MODEL2_M2SHARED_H

#include <cstddef>
#include <cstdint>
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
class SFileImpl;

class TextureComboList {
    public:
    /* 0000 */ uint32_t m_count;
    /* 0004 */ uint16_t* m_data;
};

struct CM2SequenceLoad : public TSLinkedNode<CM2SequenceLoad> {
    public:
    /* 0008 */ CAsyncObject* m_asyncObject;
    /* 000C */ CM2Shared* m_shared;
    /* 0010 */ uint16_t m_sequenceIndex;
    /* 0012 */ uint16_t m_sequenceBufferIndex;
    /* 0014 */ TSList<CM2SequencePlayBack> m_playbacks;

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

    /* 0000 */ uint32_t m_refCount;
    /* 0004 */ CM2Cache* m_cache;
    /* 0008 */ uint32_t m_flags;
    /* 000C */ CAsyncObject* m_asyncObject;
    /* 0010 */ CM2Model* m_callbackList;
    /* 0014 */ CM2Model** m_callbackListTail;
    /* 0018 */ TSList<CM2SequenceLoad> m_sequenceLoads;
    /* 0024 */ uint32_t m_lowPrioritySequenceCapacity;
    /* 0028 */ uint8_t** m_lowPrioritySequenceBuffers;
    /* 002C */ uint32_t m_lowPrioritySequenceCount;
    /* 0030 */ CM2Shared** m_freePrev;
    /* 0034 */ CM2Shared* m_freeNext;
    /* 0038 */ uint32_t m_freeTime;
    /* 003C */ char m_fileName [260];
    /* 0140 */ char* m_fileNameWithoutPath;
    /* 0144 */ CM2Shared** m_previous;
    /* 0148 */ CM2Shared* m_next;
    /* 014C */ uint32_t m_fileNameHash;
    /* 0150 */ M2Data* m_data;
    /* 0154 */ CAaBox m_boundingBox;
    /* 016C */ uint32_t m_fileSize;
    /* 0170 */ M2SkinProfile* m_skinData;
    /* 0174 */ HTEXTURE* m_textures;
    /* 0178 */ CGxPool* m_indexPool;
    /* 017C */ CGxBuf* m_indexBuf;
    /* 0180 */ CGxPool* m_vertexPool;
    /* 0184 */ CGxBuf* m_vertexBuf;
    /* 0188 */ CShaderEffect** m_effects;
    /* 018C */ M2SkinSection* m_skinSections;
    /* 0198 */ uint16_t m_billboardBoneCount;
    /* 019C */ uint32_t m_lastUsedTime;
    /* 01A0 */ TSLink<CM2Shared> m_updateLink;
    /// In the order the files were asked for. It tells apart two that share a name: GetSortKey.
    uint32_t m_number;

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

/**
 * Heap sort. Equal items end in the order the original's sort leaves them in, which can be seen where they are blended:
 * it only depends on what the comparisons answer, not on what they read.
 *
 * @param greater  whether its first item goes after its second
 */
template <class T, class Greater>
void M2HeapSortItems(T* array, uint32_t count, const Greater& greater) {
    if (count <= 1) {
        return;
    }

    // Puts a value in the heap of the first items, from a place that is free.
    auto sink = [array, &greater](uint32_t parent, uint32_t size, T value) {
        for (uint32_t child = 2 * parent + 1; child < size; child = 2 * child + 1) {
            if (child + 1 < size && greater(array[child + 1], array[child])) {
                child++;
            }

            if (!greater(array[child], value)) {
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
        T value = array[i];
        array[i] = array[0];
        sink(0, i, value);
    }
}

#endif
