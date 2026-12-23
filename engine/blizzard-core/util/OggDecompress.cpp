#include "engine/blizzard-core/util/OggDecompress.h"
#include <cstdint>
#include <cstring>

#include "engine/audio/Types.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

namespace {

constexpr uint32_t WavHeaderSize = 44;

void Put32(uint8_t* at, uint32_t value) {
    std::memcpy(at, &value, sizeof(value));
}

void Put16(uint8_t* at, uint16_t value) {
    std::memcpy(at, &value, sizeof(value));
}

}

bool DecompressOgg(const void* data, uint32_t size, OggDecompressBuffer* buffer) {
    audio::DecodedSound sound;
    if (!audio::decode(static_cast<const std::byte*>(data), size, ".ogg", sound)) {
        return false;
    }

    const uint32_t channels = sound.info.channels;
    const uint32_t rate = sound.info.sampleRate;
    const uint64_t bytes = sound.samples.size() * sizeof(int16_t);
    if ((channels != 1 && channels != 2) || bytes > UINT32_MAX - WavHeaderSize) {
        return false;
    }
    const uint32_t total = static_cast<uint32_t>(bytes);

    buffer->Resize(total + WavHeaderSize);
    uint8_t* header = buffer->m_data;
    std::memcpy(header + 0, "RIFF", 4);
    Put32(header + 4, total + 36);
    std::memcpy(header + 8, "WAVEfmt ", 8);
    Put32(header + 16, 16);
    Put16(header + 20, 1);
    Put16(header + 22, static_cast<uint16_t>(channels));
    Put32(header + 24, rate);
    Put32(header + 28, 2 * rate * channels);
    Put16(header + 32, static_cast<uint16_t>(2 * channels));
    Put16(header + 34, 16);
    std::memcpy(header + 36, "data", 4);
    Put32(header + 40, total);
    std::memcpy(buffer->m_data + WavHeaderSize, sound.samples.data(), total);
    return true;
}

bool ShutdownOggDecompression() {
    return System_SFile2::ShutdownSoundCache();
}

bool InitOggDecompression() {
    return System_SFile2::InitSoundCache(DecompressOgg);
}
