#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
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
/**
 * Reads rows of a level of a texture that has no palette, of blocks or of plain pixels, as pixels of 32 bits. One with 1 bit of alpha has 0
 * or 255 in them.
 *
 * @param firstRow     a multiple of 4: blocks are 4 rows high
 * @param[out] pixels  rowCount rows of the width of the level
 * @return false when the texture has a palette, or the file has not these rows in a way that is known
 */
bool TextureCacheGetPixels(HTEXTURECACHE handle, uint32_t mipLevel, uint32_t firstRow, uint32_t rowCount, std::vector<C4Pixel>& pixels);
int32_t TextureCacheGetInfo(HTEXTURECACHE handle, TCTEXTUREINFO& info, BOOL wait);
/**
 * The bytes of the file, whole, for whoever reads them for longer than the texture lives. Nobody writes in them. Null
 * while it is read and when it cannot be.
 */
std::shared_ptr<void> TextureCacheShareFile(HTEXTURECACHE handle, uint32_t& size);
const char* TextureCacheGetFileName(HTEXTURECACHE handle);
void* TextureCacheGetMip(HTEXTURECACHE handle, uint32_t mipLevel);
BlpPalPixel* TextureCacheGetPal(HTEXTURECACHE handle);
int32_t TextureCacheHasMips(HTEXTURECACHE handle);
void TextureCacheResetLoadCount();
