#include <algorithm>
#include <cstddef>
#include "engine/base/Profile.h"
#include "engine/math/Color.h"
#include <cstdint>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/images/blp.h"
#include "engine/event/Event.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/images/MippedImg.h"
#include "engine/graphics/images/tga.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/textures/TextureBlob.h"
#include "engine/graphics/textures/TextureInt.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"

// STATIC: 0x009F1028
static const uint16_t s_pixelFormatBytesPerBlock[NUM_PIXEL_FORMATS] = { 8, 16, 0, 0, 0, 0, 0, 16, 0, 0, 0, 16 };

// STATIC: 0x009F103C
static const uint16_t s_texFormatBitDepth[GxTexFormats_Last] = { 0, 32, 32, 16, 16, 16, 4, 8, 8, 16, 32, 32, 32, 8 };

// STATIC: 0x009F1058
static const uint16_t s_texFormatBytesPerBlock[GxTexFormats_Last] = { 0, 0, 0, 0, 0, 0, 8, 16, 16, 0, 0, 0, 0, 16 };

// STATIC: 0x009F1074
static const int32_t s_pixelFormatToMipBitsCache[NUM_PIXEL_FORMATS] = { -1, -1, -1, 0, 0, 0, -1, -1, -1, 1, -1, -1 };

// STATIC: 0x009F1120
static const uint32_t s_texFormatBytesPerTexel[GxTexFormats_Last] = { 0, 4, 4, 2, 2, 2, 8, 16, 16, 2, 4, 4, 4, 16 };

// STATIC: 0x009F1154
static const uint32_t s_texFormatTexelsPerBlock[GxTexFormats_Last] = { 1, 1, 1, 1, 1, 1, 4, 4, 4, 1, 1, 1, 1, 4 };

// STATIC: 0x00AC3234
static EGxTexFormat s_pixelFormatToGxTexFormat[NUM_PIXEL_FORMATS] = { GxTex_Dxt1, GxTex_Dxt3, GxTex_Argb8888, GxTex_Argb1555, GxTex_Argb4444, GxTex_Rgb565, GxTex_Unknown, GxTex_Dxt5, GxTex_Unknown, GxTex_Unknown, GxTex_Unknown, GxTex_Bc5 };

// STATIC: 0x00AC3298
static EGxTexFilter s_filterMode = GxTex_LinearMipNearest;

// STATIC: 0x00AC329C
static uint32_t s_maxAnisotropy = 1;

// STATIC: 0x00AC32A0
static int32_t s_createBlpAsync = 1;

// STATIC: 0x00AC3348
static TSExplicitList<CTexture, offsetof(CTexture, link)> s_textureList;

// STATIC: 0x00AC3354
static CImVector s_defaultColor = { COLOR_GREEN_BGRA };

// STATIC: 0x00AC3358
static TSExplicitList<CGxTexCache, offsetof(CGxTexCache, link)> s_gxTexCacheFree;

// STATIC: 0x00AC3364
static TSExplicitList<CMipBitsCache, offsetof(CMipBitsCache, m_link)> s_mipBitsCacheFree;

// STATIC: 0x00AC3370
static TSExplicitList<CTextureAtlas, offsetof(CTextureAtlas, m_link)> s_atlasList;

// STATIC: 0x00AC337C
static TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> s_asyncLoadList;

// STATIC: 0x00AC3388
static TSExplicitList<CAsyncObject, offsetof(CAsyncObject, link)> s_asyncTextureList;

// STATIC: 0x00B49C78
static uint32_t s_currentTime;

// STATIC: 0x00B49C7C
static char* s_substituteFrom;

// STATIC: 0x00B49C80
static char* s_substituteTo;

// STATIC: 0x00B49C84
static int32_t s_atlasEnable;

/// Where the levels of a picture are decoded, one picture at a time. It has room for 1024x1024 in 32 bits, and more only
/// while a larger one is decoded (ReserveMipBits).
static MipBits* s_mipBits;
static uint32_t s_mipBitsSize;

// STATIC: 0x00B49C94
static int32_t s_pumping;

// STATIC: 0x00B49C98
static int32_t s_gxTexCacheSize;

// STATIC: 0x00B49C9C
static int32_t s_gxTexCacheMaxSize;

/// The file that found no room, which is the next one read: see AsyncTextureHandler.
static CAsyncObject* s_asyncLoadNext;
/// Files read before older ones since the oldest had its turn.
static uint32_t s_asyncLoadPassed;
/// How many may be. A client that streams puts what it needs at once first (TextureIncreasePriority).
static constexpr uint32_t ASYNC_LOAD_MOST_PASSED = 8;
static uint32_t s_asyncOrder;

/// Bytes of texture files being read, or read and not made into textures yet.
static uint64_t s_asyncLoadBufferUsed;

/// What s_asyncLoadBufferUsed is kept under: it also bounds the work a frame gets when the files come in. A file larger than
/// all of it is read alone.
static constexpr uint32_t ASYNC_LOAD_BYTES = 4u << 20;

// STATIC: 0x00B49CA4
static TSHashTableReuse<CTexture, HASHKEY_TEXTUREFILE> s_textureCache;

// STATIC: 0x00B49CD8
static TSExplicitList<CGxTexCache, offsetof(CGxTexCache, link)> s_gxTexCache[6][6];

// STATIC: 0x00B49E88
static TSExplicitList<CMipBitsCache, offsetof(CMipBitsCache, m_link)> s_mipBitsCache[6][6][2];

// INLINED
HASHKEY_TEXTUREFILE::HASHKEY_TEXTUREFILE() {
    this->m_filename = nullptr;
    this->m_anyTexFlags = 0;
}

// INLINED
bool HASHKEY_TEXTUREFILE::operator==(const HASHKEY_TEXTUREFILE& key) const {
    return !SStrCmpI(this->m_filename, key.m_filename, 260) && (this->m_anyTexFlags || key.m_anyTexFlags || this->m_texFlags == key.m_texFlags);
}

// INLINED
CGxTexCache::CGxTexCache() {
    this->gxTex = nullptr;
    this->time = 0;
    this->size = 0;
}

// INLINED
CGxTexCache::~CGxTexCache() {
    if (this->gxTex) {
        GxTexDestroy(this->gxTex);
    }
}

// INLINED
CMipBitsCache::CMipBitsCache() {
    this->m_bits = nullptr;
}

// INLINED
CMipBitsCache::~CMipBitsCache() {
    if (this->m_bits) {
        SMemFree(this->m_bits, __FILE__, __LINE__, 0);
    }
}

// VERIFY: c74642f9 manual
// OFFSET: 0x005EEB70
void GxTexNullUserFunc(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
}

// VERIFY: 9d282c43 auto
// OFFSET: 0x004B50C0
EGxTexFormat TexturePixelFormatToGxTexFormat(PIXEL_FORMAT format) {
    EGxTexFormat gxTexFormat = s_pixelFormatToGxTexFormat[format];
    STORM_ASSERT(gxTexFormat != GxTex_Unknown);

    return gxTexFormat;
}

// VERIFY: 10032e81 auto
// OFFSET: 0x004B50D0
void CTextureAtlas::Update(CTexture* texture) {
    this->m_updateSlot = texture->atlasBlockIndex;
    GxTexUpdate(this->m_gxTex, (texture->atlasBlockIndex & 7) * this->m_width, ((texture->atlasBlockIndex >> 3) & 7) * this->m_height, (texture->atlasBlockIndex & 7) * this->m_width + this->m_width, ((texture->atlasBlockIndex >> 3) & 7) * this->m_height + this->m_height, 1);
    this->m_updateSlot = -1;
}

/**
 * Whether the read of a file of this size may start now. Alone, any file may.
 */
static bool AsyncLoadHasRoom(uint32_t size) {
    return !s_asyncLoadBufferUsed || s_asyncLoadBufferUsed + size <= ASYNC_LOAD_BYTES;
}

/**
 * Gives back the memory of a texture's file and its part of ASYNC_LOAD_BYTES. A file that still waited for its turn has
 * neither.
 */
static void AsyncLoadRelease(CAsyncObject* object) {
    if (object == s_asyncLoadNext) {
        s_asyncLoadNext = nullptr;
    }

    if (object->buffer) {
        s_asyncLoadBufferUsed -= object->size;
        SMemFree(object->buffer, __FILE__, __LINE__, 0);
        object->buffer = nullptr;
    }
}

void AsyncTextureDestroyedCallback(CAsyncObject* object) {
    // In this order: the first call waits for a read under way. The object itself is kept for the next file.
    AsyncFileReadDestroyObject(object);
    AsyncLoadRelease(object);
}

/**
 * Whether a texture's file has a size a picture can have. What an archive says is not trusted: memory of that size is taken
 * before the file is read.
 */
static bool TextureFileSizeIsValid(const char* fileName, uint32_t bytes) {
    if (CBLPFile::IsFileSizeValid(bytes)) {
        return true;
    }

    CGxDevice::Log("Texture %s is left out: its archive gives it %u bytes, which no picture has", fileName, bytes);
    return false;
}

/**
 * Makes room in s_mipBits for a picture: one of more than 1024x1024 can come from a palette, or be read again after the
 * loss of the device or for another base mip level.
 */
static void ReserveMipBits(uint32_t format, uint32_t width, uint32_t height) {
    const uint32_t size = MippedImgCalcSize(format, width, height);

    if (size > s_mipBitsSize) {
        SMemFree(s_mipBits, __FILE__, __LINE__, 0);
        s_mipBits = static_cast<MipBits*>(SMemAlloc(size, __FILE__, __LINE__, 0));
        s_mipBitsSize = size;
    }
}

static void ResetMipBits() {
    SMemFree(s_mipBits, __FILE__, __LINE__, 0);
    s_mipBitsSize = MippedImgCalcSize(PIXEL_ARGB8888, 1024, 1024);
    s_mipBits = static_cast<MipBits*>(SMemAlloc(s_mipBitsSize, __FILE__, __LINE__, 0));
    STORM_ASSERT(s_mipBits);
}

// VERIFY: 0a24e97f auto
// OFFSET: 0x004B5170
void TextureReportLoadError(const char* type, const char* fileName, CStatus* status) {
    char buffer[256];
    SErrGetErrorStr(SErrGetLastError(), buffer, sizeof(buffer));
    status->Add(STATUS_FATAL, "Error loading %s file \"%s\": %s\n", type, fileName, buffer);
    SErrSetLastError(0);
}

// VERIFY: 23747110 auto
// OFFSET: 0x004B51C0
char* OsPathFindExtensionWithDot(const char* path) {
    const char* slash = strrchr(path, '\\');

    if (!slash) {
        slash = strrchr(path, '/');
    }

    const char* dot = strrchr(path, '.');

    if (dot && (!slash || slash < dot)) {
        return const_cast<char*>(dot);
    }

    return const_cast<char*>(path + strlen(path));
}

// VERIFY: 463fb781 auto
// OFFSET: 0x004B5210
int32_t TextureBuildAliasPath(char* buffer, const char* fileName) {
    if (!s_substituteFrom) {
        return 0;
    }

    const char* name = SStrChrR(const_cast<char*>(fileName), '\\');
    name = name ? name + 1 : fileName;

    if (SStrCmpI(s_substituteFrom, name, STORM_MAX_STR)) {
        return 0;
    }

    SStrCopy(buffer, fileName, 260);
    SStrCopy(&buffer[name - fileName], s_substituteTo, 260 - (name - fileName));

    return 1;
}

// VERIFY: a6ae9dde manual
// OFFSET: 0x004B5280
MipBits* GetDefaultTexture(EGxTexTarget target, uint32_t width, uint32_t height) {
    if (target == GxTex_CubeMap) {
        // Its faces are read side by side.
        width *= GxTexCubeFaces_Last;
    }

    ReserveMipBits(PIXEL_ARGB8888, width, height);
    MippedImgSet(PIXEL_ARGB8888, width, height, s_mipBits);

    for (uint32_t level = 0; level < CalcLevelCount(width, height); level++) {
        memset(s_mipBits[level].mip[0], 0xFF, CalcLevelSize(level, width, height, PIXEL_ARGB8888));
    }

    return s_mipBits;
}

void AsyncTextureFailureCallback(CTexture* texture) {
    AsyncTextureDestroyedCallback(texture->asyncObject);
    // The files are being closed: the texture outlives its object, and must not cancel it then.
    texture->asyncObject = nullptr;
}

// VERIFY: 83041e31 auto
// OFFSET: 0x004B5340
SFileImpl* TextureCreateOpenFile(const char* fileName, int32_t flags) {
    SFileImpl* file = nullptr;
    SErrSetLastError(0);

    if (SFile::OpenEx(nullptr, fileName, flags != 0, &file)) {
        return file;
    }

    if (!SErrGetLastError()) {
        SErrSetLastError(STORM_ERROR_FILE_NOT_FOUND);
    }

    return nullptr;
}

// VERIFY: 47fab888 auto
// OFFSET: 0x004B5390
void TextureEnableAtlas(BOOL enable) {
    s_atlasEnable = enable;
}

// VERIFY: dd850258 auto
// OFFSET: 0x004B53A0
int32_t TextureIsSame(HTEXTURE texture, const char* fileName) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    char name[260];
    uint32_t length = SStrCopy(name, fileName, sizeof(name));

    if (length >= 4 && name[length - 4] == '.') {
        length -= 4;
    }

    char* extension = &name[length];

    if (*extension == '.') {
        SStrLower(extension + 1);
        *extension = '\0';
    }

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return SStrCmpI(name, textureptr->filename, sizeof(textureptr->filename)) == 0;
}

// VERIFY: f5c866d4 auto
// OFFSET: 0x004B5430
void TextureSetUserData(HTEXTURE texture, GxTexUserFunc userFunc, void* userArg) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    GxTexSetUserData(textureptr->m_gxTex, userFunc, userArg);
}

// VERIFY: 2db96900 auto
// OFFSET: 0x004B5460
int32_t TextureOnAtlas(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return textureptr->atlas != nullptr;
}

// VERIFY: 26865c8c auto
// OFFSET: 0x004B5490
int32_t TextureGetAtlasOffsetAndScale(HTEXTURE texture, C2Vector& offset, float& scale) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if (!textureptr->atlas) {
        return 0;
    }

    STORM_ASSERT(textureptr->atlasBlockIndex != -1);

    scale = 0.125f;
    offset.x = 0.125f * (textureptr->atlasBlockIndex & 7);
    offset.y = ((textureptr->atlasBlockIndex >> 3) & 7) * scale;

    return 1;
}

// VERIFY: 71c27d9c auto
// OFFSET: 0x004B54F0
int32_t TextureIsOpaque(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return textureptr->flags & CTexture::FLAGS::IS_OPAQUE;
}

// VERIFY: 693ca984 manual
// OFFSET: 0x004B5510
int32_t TextureCalcMipCount(uint32_t width, uint32_t height) {
    int32_t count = 1;

    while (width > 1 || height > 1) {
        width >>= 1;
        count++;

        if (!width) {
            width = 1;
        }

        height >>= 1;

        if (!height) {
            height = 1;
        }
    }

    return count;
}

// VERIFY: 2866c66e manual
// OFFSET: 0x004B5550
void TextureGenerateMips(uint32_t width, uint32_t height, uint32_t levelsProvided, uint32_t levelsDesired, MipBits* levelBits) {
    uint32_t sourceWidth = width;
    uint32_t sourceHeight = height;
    uint32_t sourceLevel = 0;

    if (levelsProvided) {
        sourceWidth = width >> (levelsProvided - 1);
        sourceHeight = height >> (levelsProvided - 1);
        sourceLevel = levelsProvided - 1;
    }

    for (uint32_t level = 1; level < levelsDesired; level++) {
        width = width >> 1 ? width >> 1 : 1;
        height = height >> 1 ? height >> 1 : 1;

        if (level >= levelsProvided) {
            FullShrink(levelBits->mip[level], width, height, levelBits->mip[sourceLevel], sourceWidth, sourceHeight);
        }
    }
}

// VERIFY: 806f5e3e manual
// OFFSET: 0x004B55E0
void TextureFreeMippedImg(MipBits* bits) {
    if (bits) {
        SMemFree(bits, __FILE__, __LINE__, 0);
    }
}

// VERIFY: 118d04a4 auto
// OFFSET: 0x004B5600
TEXFILETYPE TextureDiscoverFileType(const char* fileName) {
    const char* extension = SStrChrR(const_cast<char*>(fileName), '.');

    if (!extension || SStrLen(extension) != 4) {
        return TEXFILETYPE_UNKNOWN;
    }

    if (!SStrCmpI(extension, ".TGA", STORM_MAX_STR)) {
        return TEXFILETYPE_TGA;
    }

    return SStrCmpI(extension, ".BLP", STORM_MAX_STR) ? TEXFILETYPE_UNKNOWN : TEXFILETYPE_BLP;
}

// VERIFY: 813fa654 manual
// OFFSET: 0x004B5670
TEXFILETYPE TexturePickAlternateFilename(const char* fileName, TEXFILETYPE type, char* newpath, uint32_t size) {
    if (fileName != newpath) {
        SStrCopy(newpath, fileName, size);
    }

    if (!type) {
        return TEXFILETYPE_UNKNOWN;
    }

    char* extension = SStrChrR(newpath, '.');

    if (extension) {
        *extension = '\0';
    }

    if (type == TEXFILETYPE_TGA) {
        SStrPack(newpath, ".BLP", size);
        return TEXFILETYPE_BLP;
    }

    if (type == TEXFILETYPE_BLP) {
        SStrPack(newpath, ".TGA", size);
        return TEXFILETYPE_TGA;
    }

    return type;
}

// VERIFY: a342abd9 auto
// OFFSET: 0x004B56F0
const char* TextureGetFilename(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    return textureptr->filename;
}

// VERIFY: 2c853d09 manual
// OFFSET: 0x004B5710
int32_t TextureIsLoaded(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    return textureptr && !textureptr->asyncObject;
}

// VERIFY: b492d3ae auto
// OFFSET: 0x004B5730
void TextureSetTextureSubstitutions(const char* from, const char* to) {
    s_substituteFrom = const_cast<char*>(from);
    s_substituteTo = const_cast<char*>(to);
}

// VERIFY: f55f749a auto
// OFFSET: 0x004B5750
void TextureGetGxTexFlags(HTEXTURE texture, CGxTexFlags* texFlags) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    *texFlags = textureptr->gxTexFlags;
}

// VERIFY: 2f2ecfb3 auto
// OFFSET: 0x004B5770
uint32_t TextureGetBytesPerBlock(PIXEL_FORMAT format) {
    return s_pixelFormatBytesPerBlock[format];
}

// VERIFY: 4ee5ff1e auto
// OFFSET: 0x004B5780
int32_t TextureLoadBlob(const char* fileName) {
    return CTextureBlob::Load(fileName);
}

// VERIFY: 669249b5 auto
// OFFSET: 0x004B5790
int32_t TextureUnloadBlob(const char* fileName) {
    return CTextureBlob::Unload(fileName);
}

// VERIFY: 3e458c99 manual
// OFFSET: 0x004B57A0
void TextureComputeLoadProgress(HTEXTURE texture, int64_t& loaded, int64_t& total) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    char* extension = textureptr->filename + SStrLen(textureptr->filename);
    strcpy(extension, ".blp");
    SFile::FileGetIsLocalAmount(textureptr->filename, loaded, total);
    total++;

    if (!textureptr->asyncObject) {
        loaded++;
    }

    *extension = '\0';
}

// VERIFY: d1f055eb auto
// OFFSET: 0x004B5800
int32_t TextureIsBlob(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    return textureptr->asyncObject && textureptr->m_gxTex;
}

// VERIFY: 762ce4de manual
// OFFSET: 0x004B5930
void ResolveMipLevel(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    // STATIC: 0x00B4A1E8
    static uint32_t s_emptyTexel;

    if (command == GxTex_Recreate) {
        return;
    }

    CTextureAtlas* atlas = static_cast<CTextureAtlas*>(userArg);
    STORM_ASSERT(atlas);

    if (atlas->m_updateSlot == -1) {
        atlas->m_dirty |= 1;
        texelStrideInBytes = 0;
        texels = &s_emptyTexel;
        return;
    }

    CTexture* texture = atlas->m_textures[atlas->m_updateSlot];

    switch (command) {
        case GxTex_Lock:
            break;

        case GxTex_Latch:
            if (s_pumping) {
                if (!GxTexIsCompressed(atlas->m_format)) {
                    texelStrideInBytes = (s_texFormatBitDepth[texture->dataFormat] * atlas->m_width) >> 3;
                } else {
                    texelStrideInBytes = (atlas->m_width >> 2) * s_texFormatBytesPerBlock[atlas->m_dataFormat];

                    if (texelStrideInBytes < s_texFormatBytesPerBlock[texture->dataFormat]) {
                        texelStrideInBytes = s_texFormatBytesPerBlock[texture->dataFormat];
                    }
                }

                texels = s_mipBits[level].mip[0];
            }

            break;
    }
}

// VERIFY: 30b88d54 manual
// OFFSET: 0x004B5A00
uint32_t LoadPredrawnMips(CTgaFile* image, const char* format, int32_t flags, MipBits* buffer) {
    STORM_ASSERT(buffer);

    uint32_t level = 1;
    uint32_t levels = TextureCalcMipCount(image->Width(), image->Height());
    STORM_ASSERT(levels > 0);
    uint32_t count = levels - 1;
    uint32_t width = image->Width() >> 1;
    uint32_t height = image->Height() >> 1;

    if (!count) {
        return level;
    }

    int32_t onDisk = flags != 0;

    do {
        char fileName[260];
        SStrPrintf(fileName, sizeof(fileName), format, level);

        if (!SFile::FileExistsEx(fileName, onDisk)) {
            break;
        }

        CTgaFile mip;

        if (!mip.Open(fileName, flags) || width != mip.Width() || height != mip.Height() || !mip.LoadImageData(2)) {
            return level;
        }

        if (!mip.AlphaBits()) {
            mip.AddAlphaChannel(nullptr);
        }

        mip.SetTopDown(1);

        const TGA32Pixel* source = mip.ImageTGA32Pixel();
        C4Pixel* dest = buffer->mip[level++];

        for (uint32_t pixels = width * height; pixels; pixels--) {
            dest->b = source->b;
            dest->g = source->g;
            dest->r = source->r;
            dest->a = source->a;
            dest++;
            source++;
        }

        if (width > 1) {
            width >>= 1;
        }

        if (height > 1) {
            height >>= 1;
        }
    } while (--count);

    return level;
}

// VERIFY: 7a812510 auto
// OFFSET: 0x004B5BB0
void RequestImageDimensions(uint32_t* width, uint32_t* height, uint32_t* bestMip) {
    CGxCaps caps = g_theGxDevicePtr->Caps();
    uint32_t maxSize = caps.m_texMaxSize[0];

    if (!maxSize) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    while (*width > maxSize || *height > maxSize) {
        *width >>= 1;
        *height >>= 1;
        (*bestMip)++;

        if (!*width) {
            *width = 1;
        }

        if (!*height) {
            *height = 1;
        }
    }
}

// VERIFY: b37c3e13 manual
// OFFSET: 0x004B5C30
int32_t TextureLoadBlpMips(char* fileName, char* extension, int32_t flags, MipBits** images, uint32_t* width, uint32_t* height, EGxTexFormat* gxTexFormat, int32_t* opaque, uint32_t* alphaBits, PIXEL_FORMAT* pixelFormat) {
    STORM_ASSERT(fileName);

    if (extension) {
        SStrCopy(extension, ".blp", STORM_MAX_STR);
    }

    CBLPFile image;

    if (!image.Open(fileName, flags)) {
        return 0;
    }

    EGxTexFormat format = GxTex_Argb8888;
    PIXEL_FORMAT pixels = PIXEL_ARGB8888;

    if (image.m_header.colorEncoding == COLOR_DXT) {
        pixels = static_cast<PIXEL_FORMAT>(image.m_header.preferredFormat);

        if (pixels == PIXEL_DXT1) {
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt1]) {
                format = GxTex_Dxt1;
            } else if (image.m_header.alphaSize) {
                format = GxTex_Argb1555;
                pixels = PIXEL_ARGB1555;
            } else {
                format = GxTex_Rgb565;
                pixels = PIXEL_RGB565;
            }
        } else if (pixels == PIXEL_DXT3) {
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt3]) {
                format = GxTex_Dxt3;
            } else {
                format = GxTex_Argb4444;
                pixels = PIXEL_ARGB4444;
            }
        } else if (pixels == PIXEL_DXT5) {
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt5]) {
                format = GxTex_Dxt5;
            } else {
                format = GxTex_Argb4444;
                pixels = PIXEL_ARGB4444;
            }
        } else if (pixels == PIXEL_BC5) {
            format = GxTex_Bc5;
        }
    }

    uint32_t imageWidth = image.m_header.width;
    uint32_t bestMip = 0;
    uint32_t imageHeight = image.m_header.height;
    RequestImageDimensions(&imageWidth, &imageHeight, &bestMip);

    if (width) {
        *width = imageWidth;
    }

    if (height) {
        *height = imageHeight;
    }

    if (gxTexFormat) {
        *gxTexFormat = format;
    }

    uint8_t alphaSize = image.m_header.alphaSize;

    if (opaque) {
        *opaque = image.m_header.alphaSize == 0;
    }

    if (alphaBits) {
        *alphaBits = alphaSize;
    }

    if (pixelFormat) {
        *pixelFormat = pixels;
    }

    if (images == &s_mipBits) {
        ReserveMipBits(pixels, imageWidth, imageHeight);
    }

    if (!image.LockChain(pixels, *images, bestMip)) {
        return 0;
    }

    return 1;
}

// VERIFY: 363481eb manual
// OFFSET: 0x004B5E10
int32_t LoadBlpWithAlias(char* fileName, int32_t flags, MipBits** images) {
    char buffer[260];
    char* extension = &fileName[SStrLen(fileName)];
    extension[0] = '.';
    extension[1] = 'b';
    extension[2] = 'l';
    extension[3] = 'p';
    extension[4] = '\0';

    if (TextureBuildAliasPath(buffer, fileName)) {
        fileName = buffer;
    }

    int32_t result = TextureLoadBlpMips(fileName, nullptr, flags, images, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    *extension = '\0';

    return result;
}

// VERIFY: aac6b028 manual
// OFFSET: 0x004B5E80
void UpdateBlpTextureAsync(EGxTexCommand command, uint32_t width, uint32_t h, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    CTexture* texture = static_cast<CTexture*>(userArg);

    switch (command) {
        case GxTex_Lock:
            if (!s_pumping && !LoadBlpWithAlias(texture->filename, texture->flags & CTexture::FLAGS::UNKNOWN_2, &s_mipBits)) {
                GetDefaultTexture(texture->gxTexTarget, width, h);
                GetGlobalStatusObj().Add(STATUS_ERROR, "Texture %s not loaded -- replaced with default.\n", texture->filename);
            }

            break;

        case GxTex_Latch: {
            if (!GxTexIsCompressed(texture->gxTexFormat)) {
                texelStrideInBytes = (width * s_texFormatBitDepth[texture->dataFormat]) >> 3;
            } else {
                texelStrideInBytes = (width >> 2) * s_texFormatBytesPerBlock[texture->dataFormat];

                if (texelStrideInBytes < s_texFormatBytesPerBlock[texture->dataFormat]) {
                    texelStrideInBytes = s_texFormatBytesPerBlock[texture->dataFormat];
                }
            }

            const uint8_t* bits = reinterpret_cast<const uint8_t*>(s_mipBits[mipLevel].mip[0]);
            texels = bits;

            if (texture->gxTexTarget == GxTex_CubeMap) {
                // Cube faces are stored side by side in the order +X, -Z, -X, +Z, +Y, -Y.
                uint32_t order = d;

                switch (d) {
                    case GxTex_PositiveX:
                        order = 0;
                        break;

                    case GxTex_NegativeX:
                        order = 2;
                        break;

                    case GxTex_PositiveY:
                        order = 4;
                        break;

                    case GxTex_NegativeY:
                        order = 5;
                        break;

                    case GxTex_PositiveZ:
                        order = 3;
                        break;

                    case GxTex_NegativeZ:
                        order = 1;
                        break;
                }

                texels = bits + order * texelStrideInBytes;
                texelStrideInBytes *= GxTexCubeFaces_Last;
            }

            break;
        }

        default:
            break;
    }
}

// VERIFY: 85789b70 manual
// OFFSET: 0x004B5FE0
void TextureGetTextureFormats(PIXEL_FORMAT& pixelFormat, EGxTexFormat& gxTexFormat, PIXEL_FORMAT preferredFormat, uint32_t alphaBits) {
    switch (preferredFormat) {
        case PIXEL_DXT1:
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt1]) {
                gxTexFormat = GxTex_Dxt1;
                pixelFormat = PIXEL_DXT1;
            } else if (alphaBits) {
                gxTexFormat = GxTex_Argb1555;
                pixelFormat = PIXEL_ARGB1555;
            } else {
                gxTexFormat = GxTex_Rgb565;
                pixelFormat = PIXEL_RGB565;
            }

            break;

        case PIXEL_DXT3:
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt3]) {
                gxTexFormat = GxTex_Dxt3;
                pixelFormat = PIXEL_DXT3;
            } else {
                gxTexFormat = GxTex_Argb4444;
                pixelFormat = PIXEL_ARGB4444;
            }

            break;

        case PIXEL_ARGB8888:
            gxTexFormat = GxTex_Argb8888;
            pixelFormat = PIXEL_ARGB8888;
            break;

        case PIXEL_ARGB1555:
            gxTexFormat = GxTex_Argb1555;
            pixelFormat = PIXEL_ARGB8888;
            break;

        case PIXEL_ARGB4444:
            gxTexFormat = GxTex_Argb4444;
            pixelFormat = PIXEL_ARGB8888;
            break;

        case PIXEL_RGB565:
            gxTexFormat = GxTex_Rgb565;
            pixelFormat = PIXEL_ARGB8888;
            break;

        case PIXEL_DXT5:
            if (g_theGxDevicePtr->Caps().m_texFmt[GxTex_Dxt5]) {
                gxTexFormat = GxTex_Dxt5;
                pixelFormat = PIXEL_DXT5;
            } else {
                gxTexFormat = GxTex_Argb4444;
                pixelFormat = PIXEL_ARGB4444;
            }

            break;

        case PIXEL_UNSPECIFIED:
            if (!alphaBits) {
                gxTexFormat = GxTex_Rgb565;
                pixelFormat = PIXEL_ARGB8888;
            } else if (alphaBits == 1) {
                gxTexFormat = GxTex_Argb1555;
                pixelFormat = PIXEL_ARGB8888;
            } else {
                gxTexFormat = alphaBits == 4 ? GxTex_Argb4444 : GxTex_Argb8888;
                pixelFormat = PIXEL_ARGB8888;
            }

            break;

        case PIXEL_BC5:
            gxTexFormat = GxTex_Bc5;
            pixelFormat = PIXEL_BC5;
            break;

        default:
            // A palette and plain texels are decoded whatever the file prefers; blocks of an unknown kind are refused there.
            gxTexFormat = GxTex_Argb8888;
            pixelFormat = PIXEL_ARGB8888;
            break;
    }
}

uint32_t TextureCacheGetMaxSize() {
    // Windows leaves out what the firmware and the graphics keep: the machine has the next whole number of GB.
    const uint64_t gigabytes = (OsGetPhysicalMemory() + (1u << 30) - 1) >> 30;
    // 32 MB with 1 GB of memory and 64 with 2, as ever, and no more from 16 GB on: the size is counted in 32 bits.
    return static_cast<uint32_t>(std::clamp<uint64_t>(gigabytes, 1, 16)) * (32u << 20);
}

// VERIFY: 3db7e996 auto
// OFFSET: 0x004B61C0
void TextureSetFilterMode(EGxTexFilter filter) {
    if (filter >= GxTex_LinearMipLinear && !g_theGxDevicePtr->Caps().m_texFilterTrilinear) {
        s_maxAnisotropy = 1;
        s_filterMode = GxTex_LinearMipNearest;
    } else if (filter >= GxTex_Anisotropic && !g_theGxDevicePtr->Caps().m_texFilterAnisotropic) {
        s_maxAnisotropy = 1;
        s_filterMode = GxTex_LinearMipLinear;
    } else {
        s_filterMode = filter;
    }

    g_theGxDevicePtr->WorldFilterSet(s_filterMode, s_maxAnisotropy);
}

// VERIFY: dadff56b auto
// OFFSET: 0x004B6230
void TextureSetMaxAnisotropy(uint32_t maxAnisotropy) {
    if (s_filterMode != GxTex_Anisotropic) {
        maxAnisotropy = 1;
    } else if (maxAnisotropy > g_theGxDevicePtr->Caps().m_maxTexAnisotropy) {
        maxAnisotropy = g_theGxDevicePtr->Caps().m_maxTexAnisotropy;
    }

    s_maxAnisotropy = maxAnisotropy;
    g_theGxDevicePtr->WorldFilterSet(s_filterMode, s_maxAnisotropy);
}

// VERIFY: 930620f8 auto
// OFFSET: 0x004B6280
int32_t TextureGetRefCnt(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return textureptr->m_refcount;
}

// VERIFY: 6b2323f9 auto
// OFFSET: 0x004B62A0
int32_t TextureIsReadyNow(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr || !textureptr->m_gxTex) {
        return 0;
    }

    return g_theGxDevicePtr->TexIsReadyNow(textureptr->m_gxTex);
}

// VERIFY: ebac48aa auto
// OFFSET: 0x004B62D0
int32_t TextureCanUpdate(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr || !textureptr->m_gxTex) {
        return 0;
    }

    return g_theGxDevicePtr->TexCanUpdate(textureptr->m_gxTex);
}

// VERIFY: 835e236e auto
// OFFSET: 0x004B6300
uint32_t TextureCalcGxTexSize(EGxTexFormat format, uint32_t width, uint32_t height, EGxTexFilter filter) {
    STORM_ASSERT(format < GxTexFormats_Last);

    uint32_t baseMip = g_theGxDevicePtr->DeviceBaseMipLevel();
    width >>= baseMip;
    height >>= baseMip;

    if (!width) {
        width = 1;
    }

    if (!height) {
        height = 1;
    }

    uint32_t texelsPerBlock = s_texFormatTexelsPerBlock[format];
    uint32_t bytesPerTexel = s_texFormatBytesPerTexel[format];
    uint32_t size = (texelsPerBlock + width - 1) / texelsPerBlock * ((texelsPerBlock + height - 1) / texelsPerBlock) * bytesPerTexel;

    if (filter > GxTex_Linear) {
        while (width != 1 || height != 1) {
            if (width > 1) {
                width >>= 1;
            }

            if (height > 1) {
                height >>= 1;
            }

            size += (texelsPerBlock + width - 1) / texelsPerBlock * ((texelsPerBlock + height - 1) / texelsPerBlock) * bytesPerTexel;
        }
    }

    return size;
}

// VERIFY: b532779f manual
// OFFSET: 0x004B63B0
void CTextureAtlas::Reload() {
    for (uint32_t i = 0; i < 64; i++) {
        CTexture* texture = this->m_textures[i];

        if (!texture) {
            continue;
        }

        s_pumping = 1;
        STORM_ASSERT(s_mipBits);

        if (!LoadBlpWithAlias(texture->filename, texture->flags & CTexture::FLAGS::UNKNOWN_2, &s_mipBits)) {
            GetGlobalStatusObj().Add(STATUS_ERROR, "Texture %s not loaded.\n", texture->filename);
        }

        this->Update(texture);
        s_pumping = 0;
    }

    this->m_dirty &= ~1;
}

void AsyncTextureProcess(CAsyncObject* object, BOOL immediate) {
    if (object == s_asyncLoadNext) {
        s_asyncLoadNext = nullptr;
    }

    object->link.Unlink();
    object->buffer = SMemAlloc(object->size, __FILE__, __LINE__, 0);
    // A read that fails still ends in the call for a file that was read: without a header, it is no picture.
    memset(object->buffer, 0, std::min<size_t>(object->size, sizeof(BLPHeader)));
    s_asyncLoadBufferUsed += object->size;
    AsyncFileReadObject(object, immediate);
}

// VERIFY: 22d68fde auto
// OFFSET: 0x004B6550
void AsyncTextureWait(CTexture* texture) {
    CAsyncObject* object = texture->asyncObject;

    if (object) {
        if (!object->buffer) {
            AsyncTextureProcess(object, 1);
        }

        AsyncFileReadWait(texture->asyncObject);
    }
}

void TextureSetCacheSize(int32_t size) {
    s_gxTexCacheMaxSize = std::clamp(size, 0, static_cast<int32_t>(TextureCacheGetMaxSize()));
}

// VERIFY: 579a09eb auto
// OFFSET: 0x004B65E0
void TextureNotifyGxRestart() {
    for (CTextureAtlas* atlas = s_atlasList.Head(); atlas; atlas = atlas->m_link.Next()) {
        atlas->Reload();
    }
}

// VERIFY: 7a43e0c3 auto
// OFFSET: 0x004B6610
int32_t TextureGetDimensions(HTEXTURE texture, uint32_t* width, uint32_t* height, BOOL wait) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    CAsyncObject* object = textureptr->asyncObject;

    if (object) {
        if (!wait) {
            return 0;
        }

        if (!object->buffer) {
            AsyncTextureProcess(object, 1);
        }

        AsyncFileReadWait(textureptr->asyncObject);
    }

    if (width) {
        *width = textureptr->gxWidth;
    }

    if (height) {
        *height = textureptr->gxHeight;
    }

    return 1;
}

// VERIFY: b2a5ecf0 manual
// OFFSET: 0x004B6700
CTextureAtlas::CTextureAtlas() {
    this->m_slots = 64;
    this->m_refCount = 0;
    this->m_dirty = 0;
    this->m_width = 0;
    this->m_height = 0;
    this->m_capacity = 0;
    this->m_used = 0;
    this->m_freeSlot = -1;
    this->m_gxTex = nullptr;
    this->m_updateSlot = -1;
    memset(this->m_textures, 0, sizeof(this->m_textures));
}

// VERIFY: 00142d3e manual
// OFFSET: 0x004B6760
CGxTex* TextureAllocGxTex(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, EGxTexFormat dataFormat, const char* name) {
    CGxTexParms gxTexParms;
    gxTexParms.target = target;
    gxTexParms.width = width;
    gxTexParms.height = height;
    gxTexParms.depth = depth;
    gxTexParms.format = format;
    gxTexParms.dataFormat = dataFormat;
    gxTexParms.flags = flags;
    gxTexParms.flags.m_generateMipMaps = 0;
    gxTexParms.userArg = userArg;
    gxTexParms.userFunc = userFunc;

    if (GxTexReusable(gxTexParms) && width - 32 <= 480 && height - 32 <= 480) {
        uint32_t w = width >> 5;
        uint32_t h = height >> 5;
        uint32_t x = 0;
        uint32_t y = 0;

        if (!(width & 0x20)) {
            do {
                w >>= 1;
                x++;
            } while (!(w & 1));
        }

        if (!(height & 0x20)) {
            do {
                h >>= 1;
                y++;
            } while (!(h & 1));
        }

        CGxTexParms gxTexParms2;
        TSExplicitList<CGxTexCache, offsetof(CGxTexCache, link)>& list = s_gxTexCache[x][y];

        for (CGxTexCache* entry = list.Head(); entry; entry = list.Next(entry)) {
            GxTexParameters(entry->gxTex, gxTexParms2);
            STORM_ASSERT(gxTexParms2.width == gxTexParms.width);
            STORM_ASSERT(gxTexParms2.height == gxTexParms.height);

            if (gxTexParms.flags.m_filter == gxTexParms2.flags.m_filter && gxTexParms2.format == gxTexParms.format && gxTexParms2.target == gxTexParms.target && gxTexParms2.depth == gxTexParms.depth) {
                s_gxTexCacheSize -= entry->size;
                entry->link.Unlink();
                CGxTex* gxTex = entry->gxTex;
                entry->gxTex = nullptr;
                s_gxTexCacheFree.LinkToHead(entry);
                GxTexSetDataFormat(gxTex, gxTexParms.dataFormat);
                GxTexSetUserData(gxTex, gxTexParms.userFunc, gxTexParms.userArg);
                GxTexSetFlags(gxTex, gxTexParms.flags);

                return gxTex;
            }
        }
    }

    CGxTex* gxTex = nullptr;
    GxTexCreate(gxTexParms, gxTex);

    return gxTex;
}

// VERIFY: ead404bb manual
// OFFSET: 0x004B6920
void FillInSolidTexture(const CImVector& color, CTexture* texture) {
    STORM_ASSERT(texture->atlas == NULL);
    STORM_ASSERT(texture->m_gxTex == NULL);

    texture->m_gxTex = TextureAllocGxTex(GxTex_2d, 8, 8, 0, GxTex_Argb8888, CGxTexFlags(), reinterpret_cast<void*>(static_cast<uintptr_t>(*reinterpret_cast<const uint32_t*>(&color))), GxuUpdateSingleColorTexture, GxTex_Argb8888, texture->filename);
    STORM_ASSERT(texture->m_gxTex);

    if (color.a < 0xFE) {
        texture->flags &= ~CTexture::FLAGS::IS_OPAQUE;
    } else {
        texture->flags |= CTexture::FLAGS::IS_OPAQUE;
    }

    texture->dataFormat = GxTex_Argb8888;
    texture->gxTexFormat = GxTex_Argb8888;
    texture->gxTexTarget = GxTex_2d;
    texture->gxWidth = 8;
    texture->gxHeight = 8;
    texture->gxTexFlags = CGxTexFlags();
    SStrCopy(texture->filename, "SolidTexture", 260);
}

/**
 * The file to read next: one put first, or the oldest when enough of them have passed it.
 */
static CAsyncObject* AsyncLoadChoose() {
    CAsyncObject* first = s_asyncLoadList.Head();

    if (!first) {
        // In the order they were asked for.
        return s_asyncTextureList.Head();
    }

    if (s_asyncLoadPassed < ASYNC_LOAD_MOST_PASSED) {
        s_asyncLoadPassed++;
        return first;
    }

    s_asyncLoadPassed = 0;
    CAsyncObject* oldest = first;

    for (auto* list : { &s_asyncLoadList, &s_asyncTextureList }) {
        for (CAsyncObject* object = list->Head(); !list->IsEnd(object); object = list->RawNext(object)) {
            // The numbers may start again from 0: what counts is which is behind the other.
            const uint32_t behind = static_cast<CTexture*>(oldest->userArg)->asyncOrder - static_cast<CTexture*>(object->userArg)->asyncOrder;
            oldest = static_cast<int32_t>(behind) > 0 ? object : oldest;
        }
    }

    return oldest;
}

void AsyncTextureHandler() {
    while (true) {
        if (!s_asyncLoadNext) {
            s_asyncLoadNext = AsyncLoadChoose();
        }

        // Without room, the others wait too, those put first from now on included. Let past, small files would keep a large
        // one waiting for as long as they come.
        if (!s_asyncLoadNext || !AsyncLoadHasRoom(s_asyncLoadNext->size)) {
            return;
        }

        AsyncTextureProcess(s_asyncLoadNext, 0);
    }
}

// VERIFY: 7872daab manual
// OFFSET: 0x004B6AE0
void TextureCacheUpdate() {
    // Nothing on the screen uses these textures: a card that runs out of memory keeps none.
    const int32_t maxSize = g_theGxDevicePtr->m_videoMemoryIsShort ? 0 : s_gxTexCacheMaxSize;
    int32_t destroyed = 0;
    int32_t pressure;

    if (!maxSize) {
        pressure = 1;
    } else if (s_gxTexCacheSize > 2 * maxSize) {
        pressure = 2;
    } else if (s_gxTexCacheSize > maxSize) {
        pressure = 1;
    } else {
        return;
    }

    int32_t maxDestroyed = pressure > 1 ? 32 : 16;

    for (int32_t x = 0; x < 6 && s_gxTexCacheSize > maxSize; x++) {
        for (int32_t y = 0; y < 6 && s_gxTexCacheSize > maxSize; y++) {
            CGxTexCache* gxTexCache = s_gxTexCache[x][y].Head();

            while (gxTexCache && destroyed < maxDestroyed && s_gxTexCacheSize > maxSize) {
                s_gxTexCacheSize -= gxTexCache->size;
                STORM_ASSERT(gxTexCache->gxTex);
                GxTexDestroy(gxTexCache->gxTex);
                destroyed++;
                gxTexCache->gxTex = nullptr;
                gxTexCache->size = 0;
                gxTexCache->time = 0xFFFFFFFF;

                CGxTexCache* next = gxTexCache->link.Next();
                gxTexCache->link.Unlink();
                s_gxTexCacheFree.LinkToHead(gxTexCache);
                gxTexCache = next;
            }
        }
    }
}

// VERIFY: 04d8356e auto
// OFFSET: 0x004B6C50
void TextureIncreasePriority(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!SFile::IsStreamingMode()) {
        return;
    }

    if (textureptr->asyncObject->buffer) {
        AsyncFile::EnterQueueLock();
        CAsyncObject* object = textureptr->asyncObject;

        if (!object->isCurrent && !object->isRead && !object->isProcessed) {
            AsyncFileReadIncreasePriority(textureptr->asyncObject);
        }

        AsyncFile::LeaveQueueLock();
    } else {
        s_asyncLoadList.LinkToHead(textureptr->asyncObject);
    }
}

// VERIFY: 3c936638 auto
// OFFSET: 0x004B6CB0
CGxTex* TextureGetGxTex(HTEXTURE texture, BOOL wait, CStatus* status) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);

    if (!textureptr) {
        DebugValidate("textureptr");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (textureptr->flags & CTexture::FLAGS::USE_ATLAS) {
        if (textureptr->asyncObject) {
            if (wait != 1 && (wait != 2 || textureptr->asyncObject->m_char24)) {
                TextureIncreasePriority(texture);
                return nullptr;
            }

            AsyncTextureWait(textureptr);

            if (status) {
                status->Add(textureptr->status);
            }
        }

        if (textureptr->atlas) {
            if (textureptr->atlas->m_dirty & 1) {
                textureptr->atlas->Reload();
            }

            return textureptr->atlas->m_gxTex;
        }
    }

    if (textureptr->asyncObject) {
        TextureIncreasePriority(texture);
    }

    if (!textureptr->m_gxTex) {
        if (wait != 1 && (wait != 2 || textureptr->asyncObject->m_char24)) {
            return nullptr;
        }

        AsyncTextureWait(textureptr);

        if (status) {
            status->Add(textureptr->status);
        }
    }

    return textureptr->m_gxTex;
}

// VERIFY: 9761fb06 manual
// OFFSET: 0x004B6E90
CTextureAtlas* CTextureAtlas::Alloc(uint32_t width, uint32_t height, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags flags) {
    CTextureAtlas* atlas = new (__FILE__, __LINE__) CTextureAtlas;
    STORM_ASSERT(atlas);
    STORM_ASSERT(width * 8 <= 1024 && height * 8 <= 1024);  // 12213: "atlasWidth <= 1024 && atlasHeight <= 1024"
    atlas->m_height = height;
    atlas->m_width = width;
    atlas->m_used = 0;
    atlas->m_freeSlot = -1;
    atlas->m_capacity = 64;
    atlas->m_gxTex = TextureAllocGxTex(GxTex_2d, 8 * width, 8 * height, 0, format, flags, atlas, ResolveMipLevel, dataFormat, "Atlas");
    atlas->m_dataFormat = dataFormat;
    atlas->m_format = format;
    atlas->m_texFlags = flags;

    return atlas;
}

// VERIFY: a49b1a09 auto
// OFFSET: 0x004B6F30
HTEXTURE TextureCacheGetTexture(const char* fileName) {
    STORM_ASSERT(fileName);

    uint32_t hashval = SStrHashHT(fileName);
    HASHKEY_TEXTUREFILE key;
    key.m_anyTexFlags = 1;
    key.m_filename = const_cast<char*>(fileName);
    CTexture* texture = s_textureCache.Ptr(hashval, key);

    if (!texture) {
        return nullptr;
    }

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: 841c7f74 auto
// OFFSET: 0x004B6FA0
HTEXTURE TextureCacheGetTexture(char* fileName, char* extension, CGxTexFlags texFlags) {
    STORM_ASSERT(fileName);

    if (extension) {
        *extension = '\0';
    }

    uint32_t hashval = SStrHashHT(fileName);
    HASHKEY_TEXTUREFILE key;
    key.m_filename = fileName;
    key.m_texFlags = texFlags;
    CTexture* texture = s_textureCache.Ptr(hashval, key);

    if (extension) {
        *extension = '.';
    }

    if (!texture) {
        return nullptr;
    }

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: 028fd060 auto
// OFFSET: 0x004B7020
HTEXTURE TextureCacheGetTexture(const CImVector& color) {
    CGxTexFlags texFlags;
    HASHKEY_TEXTUREFILE key;
    key.m_filename = const_cast<char*>("");
    key.m_texFlags = texFlags;
    CTexture* texture = s_textureCache.Ptr(*reinterpret_cast<const uint32_t*>(&color), key);

    if (!texture) {
        return nullptr;
    }

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: fb7f7312 manual
// OFFSET: 0x004B70A0
void TextureFreeGxTex(CGxTex* gxTex, const char* name) {
    STORM_ASSERT(gxTex);

    CGxTexParms parms;
    GxTexParameters(gxTex, parms);

    if (GxTexReusable(gxTex) && parms.width - 32 <= 480 && parms.height - 32 <= 480) {
        uint32_t w = parms.width >> 5;
        uint32_t h = parms.height >> 5;
        uint32_t x = 0;
        uint32_t y = 0;

        if (!(parms.width & 0x20)) {
            do {
                w >>= 1;
                x++;
            } while (!(w & 1));
        }

        if (!(parms.height & 0x20)) {
            do {
                h >>= 1;
                y++;
            } while (!(h & 1));
        }

        CGxTexCache* gxTexCache = s_gxTexCacheFree.Head();

        if (!gxTexCache) {
            gxTexCache = s_gxTexCacheFree.NewNode(TSLIST_LINK_AFTER, 0, 0);
        }

        STORM_ASSERT(gxTexCache);

        gxTexCache->link.Unlink();
        gxTexCache->gxTex = gxTex;
        gxTexCache->time = s_currentTime;
        gxTexCache->size = TextureCalcGxTexSize(parms.format, parms.width, parms.height, static_cast<EGxTexFilter>(parms.flags.m_filter));
        s_gxTexCache[x][y].LinkToTail(gxTexCache);
        s_gxTexCacheSize += gxTexCache->size;
        GxTexSetUserData(gxTexCache->gxTex, GxTexNullUserFunc, nullptr);
    } else {
        TextureCalcGxTexSize(parms.format, parms.width, parms.height, static_cast<EGxTexFilter>(parms.flags.m_filter));
        GxTexDestroy(gxTex);
    }
}

// VERIFY: c22c0284 auto
// OFFSET: 0x004B7200
int32_t TextureUpdate(const void* data, void* param) {
    PROFILE_ZONE_N("Texture update");
    s_currentTime = OsGetAsyncTimeMs();
    TextureCacheUpdate();

    if (s_mipBitsSize > MippedImgCalcSize(PIXEL_ARGB8888, 1024, 1024)) {
        ResetMipBits();
    }

    return 1;
}

// VERIFY: fea7fb26 manual
// OFFSET: 0x004B7220
MipBits* TextureAllocMippedImg(PIXEL_FORMAT format, uint32_t width, uint32_t height) {
    int32_t cache = s_pixelFormatToMipBitsCache[format];

    if (width < 8 || height < 8 || width > 256 || height > 256 || cache == -1) {
        return MippedImgAllocA(format, width, height, __FILE__, __LINE__);
    }

    uint32_t w = width >> 3;
    uint32_t h = height >> 3;
    uint32_t x = 0;
    uint32_t y = 0;

    if (!(width & 8)) {
        do {
            w >>= 1;
            x++;
        } while (!(w & 1));
    }

    if (!(height & 8)) {
        do {
            h >>= 1;
            y++;
        } while (!(h & 1));
    }

    CMipBitsCache* entry = s_mipBitsCache[x][y][cache].Head();

    if (!entry) {
        return MippedImgAllocA(format, width, height, __FILE__, __LINE__);
    }

    entry->m_link.Unlink();
    MipBits* bits = entry->m_bits;
    entry->m_bits = nullptr;
    s_mipBitsCacheFree.LinkToTail(entry);

    return bits;
}

// VERIFY: 8f6a0308 manual
// OFFSET: 0x004B7300
void TextureFreeMippedImg(MipBits* bits, PIXEL_FORMAT format, uint32_t width, uint32_t height) {
    int32_t cache = s_pixelFormatToMipBitsCache[format];

    if (width < 8 || height < 8 || width > 256 || height > 256 || cache == -1) {
        if (bits) {
            SMemFree(bits, __FILE__, __LINE__, 0);
        }

        return;
    }

    uint32_t w = width >> 3;
    uint32_t h = height >> 3;
    uint32_t x = 0;
    uint32_t y = 0;

    if (!(width & 8)) {
        do {
            w >>= 1;
            x++;
        } while (!(w & 1));
    }

    if (!(height & 8)) {
        do {
            h >>= 1;
            y++;
        } while (!(h & 1));
    }

    CMipBitsCache* entry = s_mipBitsCacheFree.Head();

    if (!entry) {
        entry = s_mipBitsCacheFree.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        entry->m_link.Unlink();
    }

    entry->m_bits = bits;
    s_mipBitsCache[x][y][cache].LinkToTail(entry);
}

// VERIFY: a81fc586 manual
// OFFSET: 0x004B76E0
CTextureAtlas::~CTextureAtlas() {
    STORM_ASSERT(m_refCount == 0);

    if (this->m_gxTex) {
        TextureFreeGxTex(this->m_gxTex, "ATLAS");
    }

    this->m_link.Unlink();
}

// VERIFY: cb110af1 manual
// OFFSET: 0x004B7770
CTextureAtlas* CTextureAtlas::Get(CTexture* texture) {
    uint16_t width = texture->gxWidth;
    uint16_t height = texture->gxHeight;

    if (width != height || width > 64 || height > 64) {
        return nullptr;
    }

    CGxTexFlags texFlags = texture->gxTexFlags;
    texFlags.m_bit15 = 1;
    CTextureAtlas* best = nullptr;

    for (CTextureAtlas* atlas = s_atlasList.Head(); atlas; atlas = atlas->m_link.Next()) {
        if (atlas->m_format == texture->gxTexFormat && atlas->m_texFlags == texFlags && atlas->m_dataFormat == texture->dataFormat && atlas->m_width == width && atlas->m_height == height) {
            if (static_cast<int32_t>(atlas->m_used) < static_cast<int32_t>(atlas->m_capacity) && (!best || static_cast<int32_t>(atlas->m_used) > static_cast<int32_t>(best->m_used))) {
                best = atlas;
            }
        }
    }

    CTextureAtlas* atlas = best;

    if (!atlas) {
        atlas = CTextureAtlas::Alloc(width, height, texture->gxTexFormat, texture->dataFormat, texFlags);
        s_atlasList.LinkToTail(atlas);
    }

    texture->atlasBlockIndex = -1;

    if (atlas->m_freeSlot == -1) {
        for (uint32_t i = 0; i < 64; i++) {
            if (!atlas->m_textures[i]) {
                texture->atlasBlockIndex = i;
                break;
            }
        }
    } else {
        texture->atlasBlockIndex = atlas->m_freeSlot;
        atlas->m_freeSlot = -1;
    }

    STORM_ASSERT(texture->atlasBlockIndex != -1);

    atlas->m_used++;
    atlas->m_refCount++;
    atlas->m_textures[texture->atlasBlockIndex] = texture;

    return atlas;
}

// VERIFY: b9a802ce manual
// OFFSET: 0x004B78A0
int32_t LoadTgaMips(char* fileName, char* extension, int32_t flags, MipBits** images, uint32_t* width, uint32_t* height, EGxTexFormat* gxTexFormat, int32_t* opaque, uint32_t* alphaBits, PIXEL_FORMAT* pixelFormat) {
    STORM_ASSERT(fileName);

    if (extension) {
        strcpy(extension, ".tga");
    }

    CTgaFile image;

    if (!image.Open(fileName, flags)) {
        return 0;
    }

    if (opaque) {
        *opaque = image.AlphaBits() == 0;
    }

    if (!image.LoadImageData(3)) {
        return 0;
    }

    image.SetTopDown(1);

    uint32_t imageWidth = image.Width();
    uint32_t imageHeight = image.Height();
    uint32_t mipCount = TextureCalcMipCount(imageWidth, imageHeight);

    if (*images) {
        if (images == &s_mipBits) {
            ReserveMipBits(PIXEL_ARGB8888, imageWidth, imageHeight);
        }

        MippedImgSet(PIXEL_ARGB8888, imageWidth, imageHeight, *images);
    } else {
        *images = TextureAllocMippedImg(PIXEL_ARGB8888, imageWidth, imageHeight);
    }

    const TGA32Pixel* source = image.ImageTGA32Pixel();
    C4Pixel* dest = (*images)->mip[0];

    for (uint32_t pixels = imageWidth * imageHeight; pixels; pixels--) {
        dest->b = source->b;
        dest->g = source->g;
        dest->r = source->r;
        dest->a = source->a;
        dest++;
        source++;
    }

    image.Close();

    char mipName[260];
    SStrCopy(mipName, fileName, sizeof(mipName));
    char* dot = SStrChrR(mipName, '.');

    if (dot) {
        *dot = '\0';
    }

    SStrPack(mipName, "_mip%d.tga", sizeof(mipName));
    uint32_t predrawn = LoadPredrawnMips(&image, mipName, flags, *images);
    TextureGenerateMips(image.Width(), image.Height(), predrawn, mipCount, *images);

    if (width) {
        *width = image.Width();
    }

    if (height) {
        *height = image.Height();
    }

    if (gxTexFormat) {
        *gxTexFormat = GxTex_Argb8888;
    }

    if (alphaBits) {
        *alphaBits = image.AlphaBits();
    }

    if (pixelFormat) {
        *pixelFormat = PIXEL_ARGB8888;
    }

    return 1;
}

// VERIFY: 8ee83473 manual
// OFFSET: 0x004B7AA0
void UpdateTgaTexture(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    CTexture* texture = static_cast<CTexture*>(userArg);

    switch (command) {
        case GxTex_Lock:
            if (!s_pumping) {
                char* extension = texture->filename + SStrLen(texture->filename);
                int32_t result = LoadTgaMips(texture->filename, extension, texture->flags & CTexture::FLAGS::UNKNOWN_2, &s_mipBits, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
                *extension = '\0';

                if (!result) {
                    GetDefaultTexture(texture->gxTexTarget, width, height);
                    GetGlobalStatusObj().Add(STATUS_ERROR, "Texture %s not loaded -- replaced with default.\n", texture->filename);
                }
            }

            break;

        case GxTex_Latch: {
            texelStrideInBytes = 4 * width;

            const uint8_t* bits = reinterpret_cast<const uint8_t*>(s_mipBits[level].mip[0]);
            texels = bits;

            if (texture->gxTexTarget == GxTex_CubeMap) {
                // Cube faces are stored side by side in the order +X, -Z, -X, +Z, +Y, -Y.
                uint32_t order = face;

                switch (face) {
                    case GxTex_PositiveX:
                        order = 0;
                        break;

                    case GxTex_NegativeX:
                        order = 2;
                        break;

                    case GxTex_PositiveY:
                        order = 4;
                        break;

                    case GxTex_NegativeY:
                        order = 5;
                        break;

                    case GxTex_PositiveZ:
                        order = 3;
                        break;

                    case GxTex_NegativeZ:
                        order = 1;
                        break;
                }

                texels = bits + order * texelStrideInBytes;
                texelStrideInBytes *= GxTexCubeFaces_Last;
            }

            break;
        }

        default:
            break;
    }
}

// VERIFY: c0a503e5 manual
// OFFSET: 0x004B7BD0
int32_t PumpBlpTextureAsync(CTexture* texture, void* textureBuffer, uint32_t bytes) {
    STORM_ASSERT(textureBuffer);

    CBLPFile image;

    if (!image.Source(textureBuffer, bytes)) {
        // Of a constant type: the log takes a lone char* for a list of arguments.
        const char* name = texture->filename;
        CGxDevice::Log("Texture %s is left out: its file is damaged or of a version this client does not know", name);
        texture->status.Add(STATUS_FATAL, "BLP Texture failure: \"%s\" invalid file\n", texture->filename);
        return 0;
    }

    if (texture->flags & CTexture::FLAGS::USE_ATLAS) {
        STORM_ASSERT(texture->m_gxTex == NULL);

        if (!(image.m_header.hasMips & 0x10)) {
            texture->flags &= ~CTexture::FLAGS::USE_ATLAS;
        }
    }

    texture->alphaBits = image.m_header.alphaSize;

    if (!image.m_header.alphaSize) {
        texture->flags |= CTexture::FLAGS::IS_OPAQUE;
    }

    uint32_t width = image.m_header.width;
    uint32_t bestMip = 0;
    uint32_t height = image.m_header.height;
    RequestImageDimensions(&width, &height, &bestMip);
    texture->bestMip = bestMip;

    PIXEL_FORMAT pixelFormat;
    EGxTexFormat gxTexFormat;
    TextureGetTextureFormats(pixelFormat, gxTexFormat, static_cast<PIXEL_FORMAT>(image.m_header.preferredFormat), image.m_header.alphaSize);

    // The other pictures are taken from the file's memory as they are.
    if (image.m_header.colorEncoding == COLOR_PAL || (image.m_header.colorEncoding == COLOR_DXT && !s_pixelFormatBytesPerBlock[pixelFormat])) {
        ReserveMipBits(pixelFormat, width, height);
    }

    s_pumping = 1;

    if (!image.LockChain2(texture->filename, pixelFormat, s_mipBits, texture->bestMip, 1)) {
        s_pumping = 0;
        texture->status.Add(STATUS_FATAL, "BLP Texture failure: \"%s\" decompression failed.\n", texture->filename);
        return 0;
    }

    uint32_t faceWidth = width;
    EGxTexTarget target = GxTex_2d;

    if (width == GxTexCubeFaces_Last * height) {
        target = GxTex_CubeMap;
        faceWidth = width / GxTexCubeFaces_Last;
    }

    texture->gxHeight = height;
    texture->dataFormat = s_pixelFormatToGxTexFormat[pixelFormat];
    texture->gxTexTarget = target;
    texture->gxWidth = faceWidth;
    texture->gxTexFormat = gxTexFormat;

    if (faceWidth < 256 && image.m_numLevels == 1 && !texture->gxTexFlags.m_generateMipMaps) {
        texture->gxTexFlags.m_filter = GxTex_Nearest;
    } else if (image.m_numLevels == 1 && !texture->gxTexFlags.m_generateMipMaps && texture->gxTexFlags.m_filter > GxTex_Linear) {
        // Of a larger one too, the levels the file does not have are not read: they have no texels.
        texture->gxTexFlags.m_filter = GxTex_Linear;
    }

    if (texture->flags & CTexture::FLAGS::USE_ATLAS) {
        texture->atlas = CTextureAtlas::Get(texture);

        if (texture->atlas) {
            texture->atlas->Update(texture);
        } else {
            texture->flags &= ~CTexture::FLAGS::USE_ATLAS;
        }
    }

    if (!texture->atlas) {
        if (texture->m_gxTex) {
            TextureFreeGxTex(texture->m_gxTex, texture->filename);
            texture->m_gxTex = nullptr;
        }

        texture->m_gxTex = TextureAllocGxTex(texture->gxTexTarget, texture->gxWidth, texture->gxHeight, 0, texture->gxTexFormat, texture->gxTexFlags, texture, UpdateBlpTextureAsync, texture->dataFormat, texture->filename);

        if (!texture->m_gxTex) {
            s_pumping = 0;
            texture->status.Add(STATUS_FATAL, "BLP Texture failure: \"%s\" allocating %dx%d texture failed.\n", texture->filename, faceWidth, height);
            return 0;
        }

        GxTexUpdate(texture->m_gxTex, 0, 0, faceWidth, height, 1);
    }

    s_pumping = 0;

    return 1;
}

// VERIFY: 85a7ce70 manual
// OFFSET: 0x004B7E80
void AsyncTextureSuccessCallback(CTexture* texture) {
    if (!PumpBlpTextureAsync(texture, texture->asyncObject->buffer, texture->asyncObject->size)) {
        if (!texture->status.IsEmpty()) {
            SysMsgAdd(&texture->status);
        }

        FillInSolidTexture(s_defaultColor, texture);
    }

    SFileCloseFile(texture->asyncObject->file);
    texture->asyncObject->file = nullptr;
    AsyncTextureDestroyedCallback(texture->asyncObject);
    texture->asyncObject = nullptr;
}

// VERIFY: f4bfd60d manual
// OFFSET: 0x004B7F10
int32_t AsyncTextureStatus() {
    int32_t count = 0;

    for (CAsyncObject* object = s_asyncLoadList.Head(); !s_asyncLoadList.IsEnd(object); object = s_asyncLoadList.RawNext(object)) {
        count++;
    }

    for (CAsyncObject* object = s_asyncTextureList.Head(); !s_asyncTextureList.IsEnd(object); object = s_asyncTextureList.RawNext(object)) {
        count++;
    }

    return count;
}

// VERIFY: f4a9a3e6 manual
// OFFSET: 0x004B7F80
void TextureInitialize() {
    ResetMipBits();
    AsyncFileReadAddPollHandler(AsyncTextureHandler);
    AsyncFileReadAddStatusHandler(AsyncTextureStatus);
    s_currentTime = OsGetAsyncTimeMs();
    s_gxTexCacheSize = 0;
    s_gxTexCacheMaxSize = 0;
    EventRegisterEx(EVENT_ID_POLL, TextureUpdate, nullptr, EVENT_PRIORITY_NORMAL);
}

// VERIFY: 7711ba71 manual
// OFFSET: 0x004B8000
void TextureGxCacheClear() {
    for (int32_t x = 0; x < 6; x++) {
        for (int32_t y = 0; y < 6; y++) {
            for (CGxTexCache* entry = s_gxTexCache[x][y].Head(); !s_gxTexCache[x][y].IsEnd(entry); entry = entry->link.RawNext()) {
                s_gxTexCacheSize -= entry->size;
            }

            s_gxTexCache[x][y].Clear();
        }
    }
}

// VERIFY: f2cfa4ab auto
// OFFSET: 0x004B8060
void TextureGxCacheFlush() {
    TextureGxCacheClear();
    s_gxTexCacheFree.Clear();
}

// VERIFY: 2bc4b3ae manual
// OFFSET: 0x004B8070
int32_t LoadBlpMips(char* fileName, char* extension, int32_t flags, MipBits** images, uint32_t* width, uint32_t* height, int32_t* opaque, uint32_t* alphaBits, PIXEL_FORMAT* pixelFormat) {
    if (extension) {
        strcpy(extension, ".blp");
    }

    CBLPFile image;

    if (!image.Open(fileName, flags)) {
        return 0;
    }

    uint32_t alphaSize = image.m_header.alphaSize;
    uint32_t imageWidth = image.m_header.width;
    uint32_t imageHeight = image.m_header.height;
    PIXEL_FORMAT format;

    if (!pixelFormat || (format = *pixelFormat) == PIXEL_UNSPECIFIED) {
        if (image.m_header.alphaSize) {
            format = image.m_header.alphaSize != 1 ? PIXEL_ARGB4444 : PIXEL_ARGB1555;
        } else {
            format = PIXEL_RGB565;
        }
    }

    *images = TextureAllocMippedImg(format, image.m_header.width, image.m_header.height);

    if (!image.LockChain2(fileName, format, *images, 0, 0)) {
        return 0;
    }

    if (width) {
        *width = imageWidth;
    }

    if (height) {
        *height = imageHeight;
    }

    if (opaque) {
        *opaque = alphaSize == 0;
    }

    if (alphaBits) {
        *alphaBits = alphaSize;
    }

    if (pixelFormat) {
        *pixelFormat = format;
    }

    return 1;
}

// VERIFY: 604826aa manual
// OFFSET: 0x004B81D0
MipBits* TextureLoadImage(const char* fileName, uint32_t* width, uint32_t* height, PIXEL_FORMAT* dataFormat, int32_t* opaque, CStatus* status, uint32_t* alphaBits, int32_t flags) {
    if (!fileName) {
        DebugValidate("filename");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!width) {
        DebugValidate("width");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!height) {
        DebugValidate("height");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!dataFormat) {
        DebugValidate("dataFormat");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    DebugLog("TextureLoadImage() blocking load: %s.\n", fileName);

    MipBits* images = nullptr;
    char name[260];
    strcpy(name, fileName);
    char* extension = OsPathFindExtensionWithDot(name);
    *extension = '\0';

    int32_t type = 1;

    for (int32_t tries = 0; tries < 2; tries++) {
        if (type == 0) {
            LoadTgaMips(name, extension, flags, &images, width, height, nullptr, opaque, alphaBits, dataFormat);
        } else if (type == 1) {
            LoadBlpMips(name, extension, flags, &images, width, height, opaque, alphaBits, dataFormat);
        }

        if (images) {
            return images;
        }

        type = (type + 1) % 2;
    }

    if (status) {
        status->Add(STATUS_FATAL, "Error loading texure file \"%s\": unsupported image format\n", fileName);
    }

    return images;
}

// VERIFY: 83c488d3 manual
// OFFSET: 0x004B8420
void TextureDestroy() {
    CTextureBlob::UnloadAll();
    TextureGxCacheClear();
    s_gxTexCacheFree.Clear();
    SMemFree(s_mipBits, __FILE__, __LINE__, 0);
    s_mipBits = nullptr;
    s_mipBitsSize = 0;

    for (int32_t x = 0; x < 6; x++) {
        for (int32_t y = 0; y < 6; y++) {
            s_mipBitsCache[x][y][0].Clear();
            s_mipBitsCache[x][y][1].Clear();
        }
    }

    s_mipBitsCacheFree.Clear();

    for (CTexture* texture = s_textureList.Head(); !s_textureList.IsEnd(texture); texture = s_textureList.RawNext(texture)) {
        DebugLog("TextureDestroy() found unfreed texture: %s\n", texture->filename);
    }

    EventUnregisterEx(EVENT_ID_POLL, TextureUpdate, nullptr, 0xFFFFFFFF);
}

// VERIFY: 3e889496 manual
// OFFSET: 0x004B8720
void CTextureAtlas::Free(CTextureAtlas* atlas, CTexture* texture) {
    STORM_ASSERT(texture->atlasBlockIndex != -1);

    atlas->m_textures[texture->atlasBlockIndex] = nullptr;
    atlas->m_refCount--;
    atlas->m_used--;
    atlas->m_freeSlot = texture->atlasBlockIndex;

    if (static_cast<int16_t>(atlas->m_refCount) < 1) {
        delete atlas;
    }

    texture->atlasBlockIndex = -1;
}

// VERIFY: 0882c3ed manual
// OFFSET: 0x004B8770
CTexture::CTexture() {
    this->flags = CTexture::FLAGS::NONE;
    this->bestMip = 0;
    this->alphaBits = 0;
    this->asyncObject = nullptr;
    this->asyncOrder = 0;
    this->m_gxTex = nullptr;
    this->gxTexTarget = GxTex_2d;
    this->gxWidth = 0;
    this->gxHeight = 0;
    this->gxTexFormat = GxTex_Unknown;
    this->dataFormat = GxTex_Unknown;
    this->atlas = nullptr;
    this->atlasBlockIndex = 0;
    this->filename[0] = '\0';
    s_textureList.LinkToTail(this);
}

// VERIFY: 2820aa71 auto
// OFFSET: 0x004B8820
const char* CTexture::GetObjectName() {
    return this->filename;
}

// VERIFY: e23c2bfb manual
// OFFSET: [0x004B8830, 0x004B91D0]
CTexture::~CTexture() {
    if (this->m_gxTex) {
        TextureFreeGxTex(this->m_gxTex, this->filename);
    }

    if (this->atlas) {
        CTextureAtlas::Free(this->atlas, this);
    }

    if (this->asyncObject) {
        // One that still waits for its turn has nothing to finish: it is dropped at once, streamed or not.
        if ((this->flags & CTexture::FLAGS::STREAMING_ASYNC) && this->asyncObject->buffer) {
            this->asyncObject->userArg = this->asyncObject;
            this->asyncObject->userPostUnloadCallback = reinterpret_cast<CAsyncObject::POST_CALLBACK>(AsyncTextureDestroyedCallback);
            this->asyncObject->userPostloadCallback = this->asyncObject->userPostUnloadCallback;
        } else if (AsyncFile::Cancel(this->asyncObject, AsyncTextureDestroyedCallback)) {
            AsyncLoadRelease(this->asyncObject);
        }
    }
}

// VERIFY: 996bc4c4 manual
// OFFSET: 0x004B8910
CTexture* CreateBlpSync(const char* fileName, char* extension, uint32_t flags, CGxTexFlags texFlags) {
    SFileImpl* file = nullptr;
    SErrSetLastError(0);

    if (!SFile::OpenEx(nullptr, fileName, (flags >> 1) & 1, &file)) {
        if (!SErrGetLastError()) {
            SErrSetLastError(STORM_ERROR_FILE_NOT_FOUND);
        }

        return nullptr;
    }

    if (!file) {
        return nullptr;
    }

    CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;
    texture->gxTexFlags = texFlags;

    if (flags & 2) {
        texture->flags |= CTexture::FLAGS::UNKNOWN_2;
    }

    if ((flags & 4) && s_atlasEnable) {
        texture->flags |= CTexture::FLAGS::USE_ATLAS;
    }

    if (extension) {
        *extension = '\0';
    }

    SStrCopy(texture->filename, fileName, STORM_MAX_STR);
    uint32_t size = SFileGetFileSize(file, nullptr);

    if (!TextureFileSizeIsValid(fileName, size)) {
        FillInSolidTexture(s_defaultColor, texture);
        SFileCloseFile(file);
        return texture;
    }

    void* data = SMemAlloc(size, __FILE__, __LINE__, 0);
    uint32_t bytesRead = 0;

    if (!SFileReadFile(file, data, size, &bytesRead, nullptr, 0)) {
        DebugLog("CreateBlpTexture() failed read: %s.\n", fileName);
    }

    if (!PumpBlpTextureAsync(texture, data, bytesRead)) {
        FillInSolidTexture(s_defaultColor, texture);
    }

    SFileCloseFile(file);
    SMemFree(data, __FILE__, __LINE__, 0);

    return texture;
}

// VERIFY: 1c0f47e5 manual
// OFFSET: 0x004B8A50
CTexture* CreateBlpAsync(char* extension, const char* fileName, uint32_t flags, CGxTexFlags texFlags) {
    SFileImpl* file = nullptr;
    SErrSetLastError(0);

    if (!SFile::OpenEx(nullptr, fileName, (flags >> 1) & 1, &file)) {
        if (!SErrGetLastError()) {
            SErrSetLastError(STORM_ERROR_FILE_NOT_FOUND);
        }

        return nullptr;
    }

    if (!file) {
        return nullptr;
    }

    if (extension) {
        *extension = '\0';
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);

    if (!TextureFileSizeIsValid(fileName, size)) {
        // As a file found bad once it is read.
        CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;
        FillInSolidTexture(s_defaultColor, texture);
        SFileCloseFile(file);
        return texture;
    }

    CTextureBlobTexture* blobTexture = nullptr;

    if (!(flags & 4)) {
        blobTexture = CTextureBlob::GetTexture(fileName);
    }

    CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;
    texture->gxTexFlags = texFlags;

    if (flags & 2) {
        texture->flags |= CTexture::FLAGS::UNKNOWN_2;
    }

    if ((flags & 4) && s_atlasEnable) {
        texture->flags |= CTexture::FLAGS::USE_ATLAS;
    }

    if ((flags & 0x20) && SFile::IsStreamingMode()) {
        texture->flags |= CTexture::FLAGS::STREAMING_ASYNC;
    }

    SStrCopy(texture->filename, fileName, STORM_MAX_STR);

    if (blobTexture) {
        CTextureBlob::CreateTexture(texture, blobTexture);
    }

    texture->asyncObject = AsyncFileReadAllocObject();
    STORM_ASSERT(texture->asyncObject);
    texture->asyncObject->userArg = texture;
    texture->asyncObject->userPostloadCallback = reinterpret_cast<CAsyncObject::POST_CALLBACK>(AsyncTextureSuccessCallback);
    texture->asyncObject->userPostUnloadCallback = reinterpret_cast<CAsyncObject::POST_CALLBACK>(AsyncTextureFailureCallback);
    texture->asyncObject->file = file;
    texture->asyncObject->size = size;
    texture->asyncOrder = s_asyncOrder++;

    if (blobTexture) {
        texture->asyncObject->priority = 131;
    } else if (flags & 0x10) {
        texture->asyncObject->priority = 129;
    } else {
        texture->asyncObject->priority = 130;
    }

    CAsyncObject* object = texture->asyncObject;

    // Not before those that wait already: see AsyncTextureHandler.
    if (s_asyncLoadList.Head() || s_asyncTextureList.Head() || !AsyncLoadHasRoom(size)) {
        s_asyncTextureList.LinkNode(object, TSLIST_LINK_BEFORE, nullptr);
    } else {
        AsyncTextureProcess(object, 0);
    }

    return texture;
}

// VERIFY: 77916a1a auto
// OFFSET: 0x004B8BE0
HTEXTURE CreateBlpTexture(const char* fileName, char* extension, uint32_t flags, CGxTexFlags texFlags) {
    char buffer[260];

    if (extension) {
        SStrCopy(extension, ".blp", STORM_MAX_STR);
    }

    const char* name = fileName;

    if (TextureBuildAliasPath(buffer, fileName)) {
        name = buffer;
        extension = OsPathFindExtensionWithDot(buffer);
    }

    CTexture* texture = s_createBlpAsync ? CreateBlpAsync(extension, name, flags, texFlags) : CreateBlpSync(name, extension, flags, texFlags);

    if (!texture) {
        return nullptr;
    }

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: b54359c2 manual
// OFFSET: 0x004B8C80
HTEXTURE TextureCreate(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags texFlags, void* userArg, GxTexUserFunc userFunc, const char* name, int32_t defaultFilter) {
    CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;

    if (defaultFilter) {
        texFlags.m_filter = s_filterMode;
    }

    texFlags.m_maxAnisotropy = texFlags.m_filter == GxTex_Anisotropic ? s_maxAnisotropy : 1;
    texture->m_gxTex = TextureAllocGxTex(target, width, height, depth, format, texFlags, userArg, userFunc, dataFormat, name);
    STORM_ASSERT(texture->m_gxTex);
    texture->dataFormat = dataFormat;
    texture->gxWidth = width;
    texture->gxTexFormat = format;
    texture->gxTexTarget = target;
    texture->gxHeight = height;
    texture->gxTexFlags = texFlags;
    texture->asyncObject = nullptr;
    SStrCopy(texture->filename, name ? name : "UniqueTexture", sizeof(texture->filename));

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: 42c19e46 manual
// OFFSET: 0x004B8D70
HTEXTURE TextureCreateBlob(char* fileName, CGxTexFlags texFlags, CStatus* status, int32_t defaultFilter) {
    if (!fileName) {
        DebugValidate("fileName");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!fileName[0]) {
        DebugValidate("fileName[0]");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!status) {
        DebugValidate("status");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (defaultFilter) {
        texFlags.m_filter = s_filterMode;
    }

    texFlags.m_maxAnisotropy = texFlags.m_filter == GxTex_Anisotropic ? s_maxAnisotropy : 1;
    char* extension = OsPathFindExtensionWithDot(fileName);

    if (extension) {
        *extension = '\0';
    }

    CTextureBlobTexture* blobTexture = CTextureBlob::GetTexture(fileName);
    HTEXTURE handle = nullptr;

    if (blobTexture) {
        CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;
        texture->gxTexFlags = texFlags;
        SStrCopy(texture->filename, fileName, STORM_MAX_STR);
        CTextureBlob::CreateTexture(texture, blobTexture);
        handle = reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
    }

    if (extension) {
        *extension = '.';
    }

    return handle;
}

// VERIFY: c357de66 auto
// OFFSET: 0x004B9200
HTEXTURE TextureCreate(uint32_t width, uint32_t height, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags texFlags, void* userArg, GxTexUserFunc userFunc, const char* name, int32_t defaultFilter) {
    return TextureCreate(GxTex_2d, width, height, 0, format, dataFormat, texFlags, userArg, userFunc, name, defaultFilter);
}

// VERIFY: 70b37ccc auto
// OFFSET: 0x004B9420
void TextureCacheNewTexture(HTEXTURE texture) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);
    STORM_ASSERT(textureptr);

    uint32_t hashval = SStrHashHT(textureptr->filename);
    HASHKEY_TEXTUREFILE key;
    key.m_anyTexFlags = 0;
    key.m_texFlags = textureptr->gxTexFlags;
    key.m_filename = textureptr->filename;
    s_textureCache.Insert(textureptr, hashval, key);
}

// VERIFY: 07bcfe26 manual
// OFFSET: 0x004B9480
void TextureCacheNewTexture(HTEXTURE texture, CGxTexFlags texFlags) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);
    STORM_ASSERT(textureptr);

    uint32_t hashval = SStrHashHT(textureptr->filename);
    HASHKEY_TEXTUREFILE key;
    key.m_filename = textureptr->filename;
    key.m_texFlags = texFlags;
    s_textureCache.Insert(textureptr, hashval, key);
}

// VERIFY: 27dbedb5 manual
// OFFSET: 0x004B94E0
void TextureCacheNewTexture(HTEXTURE texture, const CImVector& color) {
    CTexture* textureptr = reinterpret_cast<CTexture*>(texture);
    STORM_ASSERT(textureptr);

    CGxTexFlags texFlags;
    HASHKEY_TEXTUREFILE key;
    key.m_filename = const_cast<char*>("");
    key.m_texFlags = texFlags;
    s_textureCache.Insert(textureptr, *reinterpret_cast<const uint32_t*>(&color), key);
}

// VERIFY: 875e1f5e auto
// OFFSET: 0x004B9550
HTEXTURE TextureCreateSolid(const CImVector& color) {
    HTEXTURE cached = TextureCacheGetTexture(color);

    if (cached) {
        return cached;
    }

    CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;

    if (!texture) {
        return nullptr;
    }

    FillInSolidTexture(color, texture);
    HTEXTURE handle = reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
    TextureCacheNewTexture(handle, color);

    return handle;
}

// VERIFY: ea203deb manual
// OFFSET: 0x004B95B0
HTEXTURE CreateTgaTexture(const char* fileName, char* extension, int32_t flags, CGxTexFlags texFlags, CStatus* status) {
    if (extension) {
        SStrCopy(extension, ".tga", STORM_MAX_STR);
    }

    CTgaFile image;

    if (!image.Open(fileName, flags)) {
        return nullptr;
    }

    uint32_t width = image.Width();
    uint32_t height = image.Height();
    EGxTexTarget target = GxTex_2d;

    if (width == 6 * height) {
        target = GxTex_CubeMap;
        width /= 6;
    }

    if (width < 8 || height < 8) {
        status->Add(STATUS_FATAL, "Error loading file \"%s\": Texture size must be at least %dx%d\n", fileName, 8, 8);
        return TextureCreateSolid(s_defaultColor);
    }

    CTexture* texture = new ("HTEXTURE", SLOG_OBJECT) CTexture;

    if (!texture) {
        return nullptr;
    }

    texture->alphaBits = image.AlphaBits();

    if (!texture->alphaBits) {
        texture->flags |= CTexture::FLAGS::IS_OPAQUE;
    }

    if (flags) {
        texture->flags |= CTexture::FLAGS::UNKNOWN_2;
    }

    if (extension) {
        *extension = '\0';
    }

    SStrCopy(texture->filename, fileName, sizeof(texture->filename));
    STORM_ASSERT(texture->atlas == NULL);
    STORM_ASSERT(texture->m_gxTex == NULL);
    texture->m_gxTex = TextureAllocGxTex(target, width, height, 0, GxTex_Argb8888, texFlags, texture, UpdateTgaTexture, GxTex_Argb8888, texture->filename);

    if (!texture->m_gxTex) {
        texture->~CTexture();
        SMemFree(texture, __FILE__, __LINE__, 0);
        return nullptr;
    }

    texture->gxTexTarget = target;
    texture->gxWidth = width;
    texture->gxHeight = height;

    return reinterpret_cast<HTEXTURE>(HandleCreate(texture, "HTEXTURE"));
}

// VERIFY: 8821b223 manual
// OFFSET: 0x004B9760
HTEXTURE TextureCreate(const char* fileName, CGxTexFlags texFlags, CStatus* status, uint32_t flags) {
    if (!fileName) {
        DebugValidate("fileName");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!fileName[0]) {
        DebugValidate("fileName[0]");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!status) {
        DebugValidate("status");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!(flags & 1)) {
        texFlags.m_filter = s_filterMode;
    }

    texFlags.m_maxAnisotropy = texFlags.m_filter == GxTex_Anisotropic ? s_maxAnisotropy : 1;
    CGxTexFlags requested = texFlags;

    int32_t tries = 2;
    int32_t type = 1;
    char name[260];
    SStrCopy(name, fileName, 260);
    char* extension = OsPathFindExtensionWithDot(name);

    if ((flags & 8) && extension) {
        tries = 1;
        type = SStrCmpI(extension, ".blp", STORM_MAX_STR) == 0;
        extension = nullptr;
    }

    HTEXTURE texture = TextureCacheGetTexture(name, extension, texFlags);

    if (texture) {
        return texture;
    }

    for (int32_t i = 0; i < tries; i++) {
        if (type == 0) {
            texture = CreateTgaTexture(name, extension, flags & 2, texFlags, status);
        } else if (type == 1) {
            texture = CreateBlpTexture(name, extension, flags, texFlags);
        } else {
            type = (type + 1) % 2;
            continue;
        }

        if (texture) {
            TextureCacheNewTexture(texture, requested);
            return texture;
        }

        texFlags = requested;
        type = (type + 1) % 2;
    }

    TextureReportLoadError("texture", fileName, status);

    return TextureCreateSolid(s_defaultColor);
}

