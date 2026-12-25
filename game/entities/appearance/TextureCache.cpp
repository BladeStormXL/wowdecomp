#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <new>
#include "game/entities/appearance/TextureCache.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/graphics/device/gpu-resources/Blit.h"
#include "engine/graphics/images/blp.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/services/AsyncFile.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/services/Types.h"
#include "engine/storm/storm.h"

class CACHEENTRY : public TSHashObject<CACHEENTRY, HASHKEY_NONE> {
    public:
    CAsyncObject* m_asyncObject;
    TCTEXTUREINFO m_info;
    char m_fileName [128];
    int32_t m_refCount;
    uint32_t m_memHandle;
    BLPHeader* m_data;
    /// The same bytes, once somebody else has them too (TextureCacheShareFile): the last one frees them.
    std::shared_ptr<void> m_shared;
    /// Of the whole file, as it is in memory.
    uint32_t m_size;
    bool m_loadFailed;

    CACHEENTRY();
    ~CACHEENTRY();
    int32_t LoadTexture();
};

static HASHKEY_NONE s_cacheKey;

static uint32_t* s_entryHeap;

static int32_t s_loadCount;

static TSHashTable<CACHEENTRY, HASHKEY_NONE> s_cacheTable;

static void FreeRequest(CAsyncObject* object) {
    void* buffer = object->buffer;
    AsyncFileReadDestroyObject(object);
    SMemFree(buffer, __FILE__, __LINE__, 0);
}

static void LoadSuccessCallback(void* param) {
    CACHEENTRY* entry = static_cast<CACHEENTRY*>(param);

    AsyncFileReadDestroyObject(entry->m_asyncObject);
    BLPHeader* header = entry->m_data;
    entry->m_asyncObject = nullptr;
    CBLPFile::ValidateHeader(*header);

    entry->m_info.alphaSize = header->alphaSize;
    entry->m_info.opaque = header->alphaSize == 0;
    entry->m_info.width = header->width;
    entry->m_info.height = header->height;
    entry->m_info.mipCount = TextureCalcMipCount(entry->m_info.width, entry->m_info.height);
}

int32_t CACHEENTRY::LoadTexture() {
    SFileImpl* file = nullptr;

    if (!SFile::OpenEx(nullptr, this->m_fileName, 0, &file)) {
        char alternate[260];
        TEXFILETYPE type = TextureDiscoverFileType(this->m_fileName);
        TexturePickAlternateFilename(this->m_fileName, type, alternate, sizeof(alternate));
        SFile::OpenEx(nullptr, alternate, 0, &file);
    }

    if (!file) {
        this->m_loadFailed = true;
        return 0;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);

    // Without its header nothing of it is read.
    if (size == INVALID_FILE_SIZE || size < offsetof(BLPHeader, m_extended)) {
        SFileCloseFile(file);
        this->m_loadFailed = true;
        return 0;
    }

    this->m_asyncObject = AsyncFileReadAllocObject();
    STORM_ASSERT(m_asyncObject);
    this->m_asyncObject->userArg = this;
    this->m_asyncObject->userPostloadCallback = &LoadSuccessCallback;
    this->m_asyncObject->file = file;
    this->m_asyncObject->size = size;
    this->m_asyncObject->priority = 130;
    this->m_size = size;
    this->m_data = static_cast<BLPHeader*>(SMemAlloc(this->m_size, __FILE__, __LINE__, 0));
    this->m_asyncObject->buffer = this->m_data;
    AsyncFileReadObject(this->m_asyncObject, 0);

    return 1;
}

HTEXTURECACHE TextureCacheCopyTexture(HTEXTURECACHE handle) {
    CACHEENTRY* entry = handle;

    if (entry) {
        entry->m_refCount++;
    }

    return entry;
}

void* TextureCacheGetMip(HTEXTURECACHE handle, uint32_t mipLevel) {
    CACHEENTRY* entry = handle;

    if (!entry || entry->m_loadFailed || !entry->m_data || mipLevel >= entry->m_info.mipCount) {
        return nullptr;
    }

    return reinterpret_cast<uint8_t*>(entry->m_data) + entry->m_data->mipOffsets[mipLevel];
}

std::shared_ptr<void> TextureCacheShareFile(HTEXTURECACHE handle, uint32_t& size) {
    if (!handle || handle->m_loadFailed || handle->m_asyncObject || !handle->m_data) {
        return nullptr;
    }

    if (!handle->m_shared) {
        handle->m_shared = std::shared_ptr<void>(handle->m_data, [](void* data) { SMemFree(data, __FILE__, __LINE__, 0); });
    }

    size = handle->m_size;
    return handle->m_shared;
}

const char* TextureCacheGetFileName(HTEXTURECACHE handle) {
    return handle->m_fileName;
}

BlpPalPixel* TextureCacheGetPal(HTEXTURECACHE handle) {
    CACHEENTRY* entry = handle;

    if (!entry || entry->m_loadFailed || !entry->m_data || entry->m_data->colorEncoding != COLOR_PAL || entry->m_size < sizeof(BLPHeader)) {
        return nullptr;
    }

    return entry->m_data->m_extended.m_palette;
}

/// How the pixels of a file without a palette are stored, Unknown when nothing here reads them.
static BlitFormat StoredFormat(const BLPHeader& header) {
    if (header.colorEncoding == COLOR_RAW) {
        return BlitFormat_Argb8888;
    }

    if (header.colorEncoding != COLOR_DXT) {
        return BlitFormat_Unknown;
    }

    switch (header.preferredFormat) {
        case PIXEL_DXT1:
            return BlitFormat_Dxt1;

        case PIXEL_DXT3:
            return BlitFormat_Dxt3;

        case PIXEL_DXT5:
            return BlitFormat_Dxt5;

        default:
            return BlitFormat_Unknown;
    }
}

bool TextureCacheGetPixels(HTEXTURECACHE handle, uint32_t mipLevel, uint32_t firstRow, uint32_t rowCount, std::vector<C4Pixel>& pixels) {
    const CACHEENTRY* const entry = handle;

    if (!entry || entry->m_loadFailed || !entry->m_data || mipLevel >= entry->m_info.mipCount || !rowCount) {
        return false;
    }

    const BLPHeader& header = *entry->m_data;
    const BlitFormat format = StoredFormat(header);

    if (format == BlitFormat_Unknown || !header.mipSizes[mipLevel]) {
        return false;
    }

    const uint32_t width = std::max(header.width >> mipLevel, 1u);
    const uint32_t height = std::max(header.height >> mipLevel, 1u);
    // Of blocks, a row is one of blocks.
    const uint32_t rowsOfStride = format == BlitFormat_Argb8888 ? 1 : 4;
    const uint32_t stride = CalcRowStride(format, width, height);
    const uint64_t start = header.mipOffsets[mipLevel] + static_cast<uint64_t>(firstRow / rowsOfStride) * stride;
    const uint64_t bytes = static_cast<uint64_t>((rowCount + rowsOfStride - 1) / rowsOfStride) * stride;

    if (firstRow + rowCount > height || start + bytes > entry->m_size) {
        return false;
    }

    pixels.resize(static_cast<size_t>(width) * rowCount);
    const uint8_t* const mip = static_cast<const uint8_t*>(TextureCacheGetMip(handle, mipLevel));
    const C2iVector size = { static_cast<int32_t>(width), static_cast<int32_t>(rowCount) };
    return Blit(size, BlitAlpha_0, mip + (start - header.mipOffsets[mipLevel]), stride, format, pixels.data(), width * sizeof(C4Pixel), BlitFormat_Argb8888) != 0;
}

int32_t TextureCacheHasMips(HTEXTURECACHE handle) {
    CACHEENTRY* entry = handle;

    return entry && entry->m_data && !entry->m_loadFailed;
}

void TextureCacheResetLoadCount() {
    s_loadCount = 0;
}

void TextureCacheComputeLoadProgress(HTEXTURECACHE handle, int64_t& local, int64_t& total) {
    CACHEENTRY* entry = handle;

    if (!entry) {
        return;
    }

    if (!entry->m_loadFailed && !entry->m_data) {
        entry->LoadTexture();
    }

    SFile::FileGetIsLocalAmount(entry->m_fileName, local, total);
    total++;

    if (!entry->m_asyncObject) {
        local++;
    }
}

void TextureCacheDestroy() {
#if defined(WOWDECOMP_ASSERTIONS)
    const CACHEENTRY* entry = s_cacheTable.m_fulllist.Head();
    STORM_ASSERT(!entry);
#endif

    delete s_entryHeap;
    s_entryHeap = nullptr;
}

int32_t TextureCacheGetInfo(HTEXTURECACHE handle, TCTEXTUREINFO& info, BOOL wait) {
    CACHEENTRY* entry = handle;

    if (!entry) {
        return 0;
    }

    if (!entry->m_loadFailed) {
        if (!entry->m_data) {
            entry->LoadTexture();
        }

        if (!entry->m_loadFailed && !entry->m_info.width && entry->m_asyncObject) {
            if (!wait) {
                if (SFile::IsStreamingMode()) {
                    AsyncFile::EnterQueueLock();
                    CAsyncObject* object = entry->m_asyncObject;

                    if (object->IsPending()) {
                        AsyncFileReadIncreasePriority(object);
                    }

                    AsyncFile::LeaveQueueLock();
                }

                return 0;
            }

            AsyncFileReadWait(entry->m_asyncObject);
        }
    }

    info = entry->m_info;

    return 1;
}

CACHEENTRY::~CACHEENTRY() {
    int32_t freeData = 1;

    if (this->m_asyncObject) {
        freeData = AsyncFile::Cancel(this->m_asyncObject, &FreeRequest);
        this->m_asyncObject = nullptr;
    }

    if (this->m_data && freeData && !this->m_shared) {
        SMemFree(this->m_data, __FILE__, __LINE__, 0);
    }

    this->m_size = 0;
    this->m_data = nullptr;
    this->m_fileName[0] = '\0';
}

CACHEENTRY::CACHEENTRY() {
    this->m_info.mipCount = 0;
    this->m_info.opaque = 1;
    this->m_info.width = 0;
    this->m_info.height = 0;
    this->m_info.alphaSize = 0;
    this->m_size = 0;
    this->m_loadFailed = false;
    this->m_asyncObject = nullptr;
    this->m_fileName[0] = '\0';
    this->m_refCount = 0;
    this->m_memHandle = 0;
    this->m_data = nullptr;
}

static CACHEENTRY* TextureCacheAllocEntry() {
    if (!s_entryHeap) {
        s_entryHeap = new (__FILE__, __LINE__) uint32_t(ObjectAllocAddHeap(sizeof(CACHEENTRY), 1024, "TCACHEENTRY", true));
        STORM_ASSERT(s_entryHeap);
    }

    uint32_t memHandle;
    void* object = nullptr;

    if (!ObjectAlloc(*s_entryHeap, &memHandle, &object, false)) {
        return nullptr;
    }

    CACHEENTRY* entry = new (object) CACHEENTRY();
    entry->m_memHandle = memHandle;

    return entry;
}

void TextureCacheDestroyTexture(HTEXTURECACHE handle) {
    CACHEENTRY* entry = handle;

    if (!entry) {
        return;
    }

    if (--entry->m_refCount <= 0) {
        s_cacheTable.Unlink(entry);
        uint32_t* heap = s_entryHeap;
        entry->~CACHEENTRY();
        ObjectFree(*heap, entry->m_memHandle);
    }
}

HTEXTURECACHE TextureCacheCreateTexture(const char* fileName) {
    uint32_t hashval = SStrHash(fileName, 0, 0);
    CACHEENTRY* entry = s_cacheTable.Ptr(hashval, s_cacheKey);

    if (entry) {
        entry->m_refCount++;
        return entry;
    }

    entry = TextureCacheAllocEntry();
    s_cacheTable.Insert(entry, hashval, s_cacheKey);
    size_t nCopied = SStrCopy(entry->m_fileName, fileName, sizeof(entry->m_fileName));
    STORM_ASSERT(nCopied < 128 - 1);
    entry->m_refCount++;

    return entry;
}
