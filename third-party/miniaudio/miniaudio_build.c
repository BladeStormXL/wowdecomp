/* The one translation unit that holds miniaudio and stb_vorbis. */
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio_config.h"

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
