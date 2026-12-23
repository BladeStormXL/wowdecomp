#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include "engine/blizzard-core/memory/TempBuffer.h"

using OggDecompressBuffer = Blizzard::Memory::TempBuffer<uint8_t, 0x400000>;

// Decodes an Ogg Vorbis file of one or two channels into a 16-bit WAV file.
bool DecompressOgg(const void* data, uint32_t size, OggDecompressBuffer* buffer);
bool InitOggDecompression();
bool ShutdownOggDecompression();
