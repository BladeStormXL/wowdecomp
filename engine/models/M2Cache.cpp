#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include "engine/models/M2Cache.h"
#include "engine/base/Jobs.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2ParticleBatches.h"
#include "engine/models/M2Scene.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/particles/ParticleRecords.h"
#include "engine/models/ModelBlob.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/storm/storm.h"
#include "engine/math/crandom.h"
#include "engine/math/cmath.h"
CM2ModelHeap* g_modelPool;

static CM2Cache s_cache;

static float s_randomTable[128];

void CM2Cache::ClearSharedHash() {
    for (uint32_t i = 0; i < sizeof(this->m_shared) / sizeof(this->m_shared[0]); i++) {
        CM2Shared* shared = this->m_shared[i];

        while (shared) {
            CM2Shared* next = shared->m_next;
            shared->m_previous = nullptr;
            shared->m_next = nullptr;
            shared = next;
        }

        this->m_shared[i] = nullptr;
    }
}

void M2SetGlobalOptFlags(uint32_t flags) {
    s_cache.m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;
}

CM2Scene* M2CreateScene() {
    return new (SMemAlloc(sizeof(CM2Scene), __FILE__, __LINE__, 0)) CM2Scene(&s_cache);
}

uint32_t M2GetCacheFlags() {
    return s_cache.m_flags;
}

/** Has what the options draw with made before anything needs it. */
static void PreparePipelines(uint32_t flags) {
    WorldRenderer* renderer = g_theGxDevicePtr ? g_theGxDevicePtr->World() : nullptr;

    if (renderer && flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES) {
        ParticleRecords::PreparePipelines(*renderer);
    }
}

void M2SetCacheFlags(uint32_t flags) {
    PreparePipelines(flags & ~s_cache.m_flags);
    s_cache.m_flags = flags;
}

/** @return whether the value of a setting turns its option on, which this does */
static bool SetOption(CM2Cache::CACHE_FLAGS option, const char* value) {
    const bool enable = SStrToInt(value) != 0;
    M2SetCacheFlags((M2GetCacheFlags() & ~option) | (enable ? option : 0u));
    return enable;
}

static bool GpuParticlesCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    const bool enable = SetOption(CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES, value);
    ConsoleWrite(enable ? "Particles on the graphics card enabled." : "Particles on the graphics card disabled.", DEFAULT_COLOR);
    return true;
}

CVar* M2RegisterGpuParticles() {
    static constexpr char DEFAULT_VALUE[] = "1";
    return CVar::Register("M2GpuParticles", "make the quads of particles on the graphics card", CVAR_FLAGS::CVAR_NONE, DEFAULT_VALUE, GpuParticlesCallback, CATEGORY_GRAPHICS, false, nullptr, false);
}

static bool GroupModelsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    const bool enable = SetOption(CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS, value);
    ConsoleWrite(enable ? "Models drawn in groups." : "Models drawn one by one.", DEFAULT_COLOR);
    return true;
}

CVar* M2RegisterGroupModels() {
    static constexpr char DEFAULT_VALUE[] = "1";
    return CVar::Register("M2GroupModels", "draw the models that share a file together", CVAR_FLAGS::CVAR_NONE, DEFAULT_VALUE, GroupModelsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
}

int32_t CM2Cache::Initialize(uint32_t flags) {
    if (this->m_initialized) {
        DebugLog("Model2: M2Initialize called more than once\n");
        return 1;
    }

    if (OsGetNumberOfProcessors() > 1) {
        this->m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS;
    }

    if (this->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) {
        Jobs::Initialize();
    }

    if (flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS) {
        int32_t vertexTarget = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Vertex];
        int32_t pixelTarget = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel];

        if (vertexTarget > GxShVS_none && pixelTarget > GxShPS_none) {
            this->m_flags |= CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;
        }
    }

    if (g_theGxDevicePtr->Caps().m_colorWrite) {
        this->m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_Z_FILL;
    }

    if (g_theGxDevicePtr->Caps().m_maxClipPlanes) {
        uint32_t vertexTarget = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Vertex];

        if (vertexTarget - 6 > 1) {
            this->m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES;
        } else if (!(this->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS)) {
            this->m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES;
        }
    }

    this->m_flags |= flags & CM2Cache::CACHE_FLAGS::CACHE_RUNTIME_OPTIONS;
    PreparePipelines(this->m_flags);

    uint32_t high = rand() << 16;
    CRndSeed seed(high | static_cast<uint16_t>(rand()));

    for (uint32_t i = 0; i < sizeof(s_randomTable) / sizeof(s_randomTable[0]); i++) {
        uint32_t bits = (CRandom::uint32_(seed) & rmant) | rexp;
        s_randomTable[i] = *reinterpret_cast<float*>(&bits) - 1.0f;
    }

    CParticleEmitter2::Init();
    this->m_initialized = 1;

    return 1;
}

void CM2Cache::GarbageCollect(BOOL force) {
    uint32_t now = OsGetAsyncTimeMs();

    while (this->m_freeList) {
        CM2Shared* shared = this->m_freeList;

        if (!force && static_cast<int32_t>(now - shared->m_freeTime) < 10000) {
            break;
        }

        this->m_freeList = shared->m_freeNext;

        if (shared->m_freeNext) {
            shared->m_freeNext->m_freePrev = &this->m_freeList;
        } else {
            this->m_freeTail = &this->m_freeList;
        }

        shared->m_freePrev = nullptr;
        shared->m_freeNext = nullptr;
        delete shared;
    }
}

void CM2Cache::Destroy() {
    if (this->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) {
        Jobs::Shutdown();
    }

    while (this->m_freeList) {
        CM2Shared* shared = this->m_freeList;

        if (shared->m_freePrev) {
            *shared->m_freePrev = shared->m_freeNext;
        }

        if (shared->m_freeNext) {
            shared->m_freeNext->m_freePrev = shared->m_freePrev;
        } else {
            this->m_freeTail = shared->m_freePrev;
        }

        shared->m_freePrev = nullptr;
        shared->m_freeNext = nullptr;
        delete shared;
    }

    STORM_ASSERT(m_freeTail == &m_freeList);
    this->ClearSharedHash();
    CM2ParticleBatches::Destroy();
    CParticleEmitter2::Destroy();
    this->m_initialized = 0;
}

static uint32_t HashName(const char* name) {
    uint32_t hash = 0;

    for (const char* c = name; *c; c++) {
        hash = *c + 19 * hash;
    }

    return hash;
}

CM2Shared* CM2Cache::FindByName(const char* name) const {
    const uint32_t hash = HashName(name);
    CM2Shared* first = nullptr;

    for (CM2Shared* shared : this->m_shared) {
        for (; shared; shared = shared->m_next) {
            if (shared->m_fileNameHash == hash && !strcmp(shared->m_fileNameWithoutPath, name) && (!first || shared->m_number < first->m_number)) {
                first = shared;
            }
        }
    }

    return first;
}

static const char* WithoutFolder(const char* path) {
    const char* folderEnd = strrchr(path, '\\');
    return folderEnd ? folderEnd + 1 : path;
}

CM2Shared* CM2Cache::CreateShared(const char* name, uint32_t flags) {
    char path[260];
    SStrCopy(path, name, sizeof(path));
    SStrLower(path);
    std::replace(path, path + strlen(path), '/', '\\');

    char* ext = strrchr(path, '.');

    if (!(flags & M2_MODEL_CREATE_FLAG_ANY_EXTENSION)) {
        if (!ext) {
            DebugLog("Model2: Invalid file extension: %s\n", path);
            return nullptr;
        }

        if (!strcmp(ext, ".mdl") || !strcmp(ext, ".mdx")) {
            strcpy(ext, ".m2");
        } else if (strcmp(ext, ".m2")) {
            DebugLog("Model2: Invalid file extension: %s\n", path);
            return nullptr;
        }
    }

    if (ext) {
        *ext = '\0';
    }

    CAaBox boundingBox;
    boundingBox.b = C3Vector();
    boundingBox.t = C3Vector();
    ModelBlobQuery(path, boundingBox.b, boundingBox.t);

    if (ext) {
        *ext = '.';
    }

    // By its whole path: files of several folders have the same name.
    const uint32_t hash = HashName(path);

    CM2Shared** link = &this->m_shared[hash % (sizeof(this->m_shared) / sizeof(this->m_shared[0]))];
    int32_t cmp = 1;

    for (CM2Shared* shared = *link; shared; link = &shared->m_next, shared = shared->m_next) {
        if (shared->m_pathHash < hash) {
            continue;
        }

        if (shared->m_pathHash > hash) {
            break;
        }

        cmp = strcmp(shared->m_fileName, path);

        if (cmp >= 0) {
            break;
        }
    }

    if (*link && cmp == 0) {
        (*link)->AddRef();
        return *link;
    }

    SFileImpl* file;

    if (!SFile::OpenEx(nullptr, path, (flags & M2_MODEL_CREATE_FLAG_DIRECT_ACCESS) != 0, &file)) {
        // Some names of the game's files have a wrong folder.
        if (CM2Shared* const other = this->FindByName(WithoutFolder(path))) {
            other->AddRef();
            return other;
        }

        DebugLog("Model2: File not found: %s\n", path);
        return nullptr;
    }

    CM2Shared* shared = new (SMemAlloc(sizeof(CM2Shared), __FILE__, __LINE__, 0)) CM2Shared(this);

    if (!shared) {
        SFileCloseFile(file);
        return nullptr;
    }

    strcpy(shared->m_fileName, path);
    shared->m_fileNameWithoutPath = WithoutFolder(shared->m_fileName);
    shared->m_pathHash = hash;
    shared->m_fileNameHash = HashName(shared->m_fileNameWithoutPath);
    shared->m_number = ++this->m_sharedCreated;

    // The load has its name from the file.
    if (!shared->Load(file, flags & M2_MODEL_CREATE_FLAG_DIRECT_ACCESS, &boundingBox)) {
        SFileCloseFile(file);
        delete shared;
        return nullptr;
    }

    if (!(flags & M2_MODEL_CREATE_FLAG_UNCACHED)) {
        shared->m_previous = link;
        shared->m_next = *link;

        if (*link) {
            (*link)->m_previous = &shared->m_next;
        }

        *link = shared;
    }

    if (flags & M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL) {
        shared->m_flags |= CM2Shared::SHARED_FLAGS::FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL;
    }

    return shared;
}

void M2Initialize(uint32_t flags, uint32_t modelCount) {
    s_cache.Initialize(flags);

    if (!modelCount) {
        modelCount = 2048;
    }

    g_modelPool = new (SMemAlloc(sizeof(CM2ModelHeap), __FILE__, __LINE__, 0)) CM2ModelHeap;

    if (g_modelPool) {
        g_modelPool->m_heapId = ObjectAllocAddHeap(sizeof(CM2Model), modelCount, "CM2Model", true);
    }
}

void M2Destroy() {
    s_cache.Destroy();
    ParticleSystemManager::Destroy();
    RibbonManager::Destroy();
    delete g_modelPool;
    g_modelPool = nullptr;
}

void CM2Cache::UpdateShared() {
    this->m_updateTime = OsGetAsyncTimeMs();

    CM2Shared* shared = this->m_sharedUpdateList.Head();

    while (!this->m_sharedUpdateList.IsEnd(shared)) {
        CM2Shared* next = this->m_sharedUpdateList.RawNext(shared);

        if (this->m_updateTime - shared->m_lastUsedTime < 10000) {
            break;
        }

        shared->DestroyBuffers();
        shared->m_updateLink.Unlink();
        shared = next;
    }
}

void CM2Cache::LinkToSharedUpdateList(CM2Shared* shared) {
    shared->m_lastUsedTime = this->m_updateTime;
    this->m_sharedUpdateList.LinkToTail(shared);
}

CM2Cache::~CM2Cache() {
    if (this->m_initialized) {
        DebugLog("Model2: M2Destroy never called\n");
    }
}

CM2Cache::CM2Cache() {
    this->m_freeList = nullptr;
    this->m_freeTail = &this->m_freeList;
    this->m_initialized = 0;
    this->m_flags = CM2Cache::CACHE_FLAGS::CACHE_NONE;
    memset(this->m_shared, 0, sizeof(this->m_shared));
    this->unused_101C[0] = '\0';
    this->unused_105C[0] = '\0';
}
