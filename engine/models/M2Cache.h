#ifndef ENGINE_SOURCE_MODEL2_M2CACHE_H
#define ENGINE_SOURCE_MODEL2_M2CACHE_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/models/M2Shared.h"
#include "engine/storm/stpl.h"

class CM2Scene;

class CM2ModelHeap {
    public:
    /* 0000 */ uint32_t m_heapId;
    /// The models made so far: CM2Model::m_number.
    uint32_t m_created = 0;

    void Delete(CM2Model* model);
    CM2Model* New();
};

class CM2Cache {
    public:
    enum CACHE_FLAGS : uint32_t {
        CACHE_NONE = 0,
        CACHE_Z_FILL = 1,
        CACHE_CLIP_PLANES = 2,
        CACHE_ANIMATION_THREADS = 4,
        CACHE_GPU_SHADERS = 8,
        CACHE_BATCH_DOODADS = 0x20,
        CACHE_SINGLE_BONE_SHARED_VERTICES = 0x40,
        CACHE_BATCH_PARTICLES = 0x80,
        CACHE_FORCE_ADDITIVE_PARTICLE_SORT = 0x100,
        CACHE_RUNTIME_OPTIONS = 0x1A0,
        CACHE_OPT_TIER1 = 0x2000,
        CACHE_OPT_SHADER_SORT = 0x4000,
        CACHE_OPT_TIER2 = 0x6000,
        CACHE_OPT_TIER3_MASK = 0xE000,
    };

    static uint32_t s_processorFeatures;

    /* 0000 */ BOOL m_initialized;
    /* 0004 */ uint32_t m_flags;
    /* 0008 */ CM2Shared* m_freeList;
    /* 000C */ CM2Shared** m_freeTail;
    /* 0010 */ CM2Shared* m_shared [1021];
    // 1004 to 101B: the thread that animated every other model in the original. Jobs takes its place.
    /* 101C */ char unused_101C [64];
    /* 105C */ char unused_105C [64];
    /* 109C */ uint32_t m_updateTime;
    /* 10A0 */ TSExplicitList<CM2Shared, offsetof(CM2Shared, m_updateLink)> m_sharedUpdateList;
    /// The files opened so far: CM2Shared::m_number.
    uint32_t m_sharedCreated = 0;

    CM2Cache();
    ~CM2Cache();
    void ClearSharedHash();
    CM2Shared* CreateShared(const char* name, uint32_t flags);
    void Destroy();
    void GarbageCollect(BOOL force);
    int32_t Initialize(uint32_t flags);
    void LinkToSharedUpdateList(CM2Shared* shared);
    void UpdateShared();
};

extern CM2ModelHeap* g_modelPool;

CM2Scene* M2CreateScene();
void M2Destroy();
uint32_t M2GetCacheFlags();
void M2Initialize(uint32_t flags, uint32_t modelCount);
void M2SetCacheFlags(uint32_t flags);
void M2SetGlobalOptFlags(uint32_t flags);

#endif
