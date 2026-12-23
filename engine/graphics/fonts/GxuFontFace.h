#pragma once

#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include "engine/base/Handle.h"
#include "engine/graphics/util/Types.h"
#include "engine/storm/stpl.h"

void FontFaceCloseHandle(HFACE handle);
FT_Face FontFaceGetFace(HFACE handle);
const char* FontFaceGetFontName(HFACE handle);
HFACE FontFaceGetHandle(const char* fileName, FT_Library library);
