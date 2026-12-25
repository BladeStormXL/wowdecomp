#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/images/Types.h"
#include "engine/storm/stpl.h"
#include "game/entities/appearance/Types.h"

class CACHEENTRY;
using HTEXTURECACHE = CACHEENTRY*;

void TextureCacheComputeLoadProgress(HTEXTURECACHE handle, int64_t& local, int64_t& total);
HTEXTURECACHE TextureCacheCopyTexture(HTEXTURECACHE handle);
HTEXTURECACHE TextureCacheCreateTexture(const char* fileName);
void TextureCacheDestroy();
void TextureCacheDestroyTexture(HTEXTURECACHE handle);
int32_t TextureCacheGetInfo(HTEXTURECACHE handle, TCTEXTUREINFO& info, BOOL wait);
/** The bytes of the file, whole. Null while it is read and when it cannot be. */
const void* TextureCacheGetFile(HTEXTURECACHE handle, uint32_t& size);
const char* TextureCacheGetFileName(HTEXTURECACHE handle);
void* TextureCacheGetMip(HTEXTURECACHE handle, uint32_t mipLevel);
BlpPalPixel* TextureCacheGetPal(HTEXTURECACHE handle);
int32_t TextureCacheHasMips(HTEXTURECACHE handle);
void TextureCacheResetLoadCount();
