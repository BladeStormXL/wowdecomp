#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/models/M2Shared.h"
#include "engine/storm/stpl.h"

class CM2Scene;
struct CVar;

class CM2ModelHeap {
    public:
    uint32_t m_heapId;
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
        CACHE_BATCH_PARTICLES = 0x80,
        CACHE_FORCE_ADDITIVE_PARTICLE_SORT = 0x100,
        /// A program makes the quads of the particles. Without CACHE_BATCH_PARTICLES it changes nothing.
        CACHE_GPU_PARTICLES = 0x200,
        /// Our own programs draw the opaque batches of the models of a file together: ModelGroups. Those of the first pass are in one
        /// list then, and CACHE_BATCH_DOODADS is for what has to stay with the programs of the game.
        CACHE_GROUP_MODELS = 0x400,
        CACHE_RUNTIME_OPTIONS = 0x7A0,
        CACHE_OPT_TIER1 = 0x2000,
        CACHE_OPT_SHADER_SORT = 0x4000,
        CACHE_OPT_TIER2 = 0x6000,
        CACHE_OPT_TIER3_MASK = 0xE000,
    };

    BOOL m_initialized;
    uint32_t m_flags;
    CM2Shared* m_freeList;
    CM2Shared** m_freeTail;
    CM2Shared* m_shared [1021];
    // 1004 to 101B: the thread that animated every other model in the original. Jobs takes its place.
    char unused_101C [64];
    char unused_105C [64];
    uint32_t m_updateTime;
    TSExplicitList<CM2Shared, offsetof(CM2Shared, m_updateLink)> m_sharedUpdateList;
    /// The files opened so far: CM2Shared::m_number.
    uint32_t m_sharedCreated = 0;

    CM2Cache();
    ~CM2Cache();
    void ClearSharedHash();
    CM2Shared* CreateShared(const char* name, uint32_t flags);
    void Destroy();
    /// The first file asked for, among those that are loaded, with a name without its folder. Null when there is none.
    CM2Shared* FindByName(const char* name) const;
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
/// Registers the setting that sets CACHE_GPU_PARTICLES, and follows it while the client runs.
CVar* M2RegisterGpuParticles();
/// The same for CACHE_GROUP_MODELS.
CVar* M2RegisterGroupModels();
void M2SetCacheFlags(uint32_t flags);
void M2SetGlobalOptFlags(uint32_t flags);
