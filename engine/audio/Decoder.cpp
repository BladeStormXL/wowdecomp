#include "engine/audio/Internal.h"

#include <algorithm>
#include <cstring>
#include "miniaudio_config.h"

namespace audio::detail {

namespace {

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool endsWith(std::string_view name, std::string_view extension) {
    if (name.size() < extension.size()) {
        return false;
    }
    return std::equal(extension.begin(), extension.end(), name.end() - static_cast<ptrdiff_t>(extension.size()), [](char a, char b) { return a == lower(b); });
}

ma_decoder_config configFor(Encoding encoding, uint32_t channels) {
    ma_decoder_config config = ma_decoder_config_init(ma_format_s16, channels, 0);
    switch (encoding) {
        case Encoding::Wav:
            config.encodingFormat = ma_encoding_format_wav;
            break;
        case Encoding::Mp3:
            config.encodingFormat = ma_encoding_format_mp3;
            break;
        case Encoding::Flac:
            config.encodingFormat = ma_encoding_format_flac;
            break;
        case Encoding::Vorbis:
            config.encodingFormat = ma_encoding_format_vorbis;
            break;
        case Encoding::Unknown:
            break;
    }
    return config;
}

// Opens a decoder that gives 16-bit frames at the file's rate, one or two channels. A file whose content is not what
// its name says is tried again as any format.
bool openDecoder(ma_decoder& decoder, std::span<const std::byte> bytes, Encoding encoding) {
    for (int attempt = 0; attempt < 2; attempt++) {
        ma_decoder_config config = configFor(attempt == 0 ? encoding : Encoding::Unknown, 0);
        if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) {
            if (encoding == Encoding::Unknown) {
                return false;
            }
            continue;
        }
        if (decoder.outputChannels > 2) {
            ma_decoder_uninit(&decoder);
            config = configFor(attempt == 0 ? encoding : Encoding::Unknown, 2);
            if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) {
                return false;
            }
        }
        return true;
    }
    return false;
}

uint32_t read32(std::span<const std::byte> bytes, size_t offset) {
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

// The first loop of a WAV file's sampler chunk, when it has one.
bool wavLoop(std::span<const std::byte> bytes, uint64_t& start, uint64_t& end) {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return false;
    }
    size_t offset = 12;
    while (offset + 8 <= bytes.size()) {
        const uint32_t size = read32(bytes, offset + 4);
        const size_t body = offset + 8;
        if (std::memcmp(bytes.data() + offset, "smpl", 4) == 0) {
            if (size >= 36 + 24 && body + 36 + 24 <= bytes.size() && read32(bytes, body + 28) >= 1) {
                start = read32(bytes, body + 36 + 8);
                end = static_cast<uint64_t>(read32(bytes, body + 36 + 12)) + 1;
                return true;
            }
            return false;
        }
        const size_t next = body + size + (size & 1);
        if (next <= offset) {
            break;
        }
        offset = next;
    }
    return false;
}

}

Encoding encodingOf(std::string_view name) {
    if (endsWith(name, ".wav")) {
        return Encoding::Wav;
    }
    if (endsWith(name, ".mp3")) {
        return Encoding::Mp3;
    }
    if (endsWith(name, ".ogg")) {
        return Encoding::Vorbis;
    }
    if (endsWith(name, ".flac")) {
        return Encoding::Flac;
    }
    return Encoding::Unknown;
}

namespace {

struct DecoderCloser {
    void operator()(ma_decoder* decoder) const { ma_decoder_uninit(decoder); }
};

// The most a sound decoded whole may hold, in samples: half a gigabyte of memory. Longer sounds are streamed.
constexpr uint64_t MaxDecodedSamples = uint64_t { 1 } << 28;

bool loadChecked(SoundData& sound, std::vector<std::byte>& bytes) {
    ma_decoder decoder;
    if (bytes.empty() || !openDecoder(decoder, bytes, sound.encoding)) {
        return false;
    }
    const std::unique_ptr<ma_decoder, DecoderCloser> closer(&decoder);
    SoundInfo info;
    info.channels = decoder.outputChannels;
    info.sampleRate = decoder.outputSampleRate;
    info.streamed = sound.kind == LoadKind::Streamed;
    if (info.channels == 0 || info.sampleRate == 0) {
        return false;
    }
    ma_uint64 length = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &length);
    if (sound.kind == LoadKind::Decoded) {
        std::vector<int16_t> samples;
        // The length is what the file says of itself and may be false: it only saves a few copies, up to a bound.
        const uint64_t expected = std::min<uint64_t>(length, (uint64_t { 1 } << 22) / info.channels);
        samples.reserve(static_cast<size_t>(expected) * info.channels);
        const size_t blockFrames = 16384;
        size_t frames = 0;
        while (true) {
            if ((frames + blockFrames) * info.channels > MaxDecodedSamples) {
                return false;
            }
            samples.resize((frames + blockFrames) * info.channels);
            ma_uint64 read = 0;
            ma_decoder_read_pcm_frames(&decoder, samples.data() + frames * info.channels, blockFrames, &read);
            frames += static_cast<size_t>(read);
            if (read < blockFrames) {
                break;
            }
        }
        samples.resize(frames * info.channels);
        samples.shrink_to_fit();
        info.frames = frames;
        sound.samples = std::move(samples);
    } else {
        if (length == 0) {
            // A format that does not tell its length: count it once.
            std::vector<int16_t> block(4096 * info.channels);
            ma_uint64 read = 0;
            do {
                ma_decoder_read_pcm_frames(&decoder, block.data(), 4096, &read);
                length += read;
            } while (read == 4096);
        }
        info.frames = length;
    }
    info.loopStart = 0;
    info.loopEnd = info.frames;
    uint64_t start = 0;
    uint64_t end = 0;
    if (wavLoop(bytes, start, end) && start < end && end <= info.frames) {
        info.loopStart = start;
        info.loopEnd = end;
    }
    sound.info = info;
    if (sound.kind == LoadKind::Streamed) {
        sound.encoded = std::move(bytes);
    }
    return true;
}

}

bool loadSoundData(SoundData& sound, std::vector<std::byte> bytes) {
    // A damaged file must cost one sound, never the program: running out of memory on it is a failed load.
    try {
        return loadChecked(sound, bytes);
    } catch (...) {
        sound.samples = {};
        sound.encoded = {};
        return false;
    }
}

struct Stream::Decoder {
    ma_decoder decoder;
};

void Stream::DecoderDeleter::operator()(Decoder* decoder) const {
    ma_decoder_uninit(&decoder->decoder);
    delete decoder;
}

Stream::Stream(std::shared_ptr<const SoundData> sound, uint64_t startFrame, bool looping) : m_sound(std::move(sound)), m_startFrame(startFrame) {
    // Only memory here: the caller is the game's thread. The decoder is opened by the first fill().
    m_channels = m_sound->info.channels;
    m_capacity = 16384;
    while (m_capacity < m_sound->info.sampleRate / 2) {
        m_capacity *= 2;
    }
    m_buffer.assign(static_cast<size_t>(m_capacity) * m_channels, 0);
    m_scratch.assign(static_cast<size_t>(4096) * m_channels, 0);
    m_looping = looping && m_sound->info.loopEnd > m_sound->info.loopStart;
}

Stream::~Stream() = default;

// Opens the decoder at the frame asked. False when nothing is to be played: the file no longer opens, or the frame is
// at or past the end of a sound that does not loop.
bool Stream::open() {
    const SoundInfo& info = m_sound->info;
    uint64_t start = m_startFrame;
    if (m_looping && start >= info.loopEnd) {
        start = info.loopStart + (start - info.loopStart) % (info.loopEnd - info.loopStart);
    } else if (start >= info.frames) {
        return false;
    }
    auto decoder = std::unique_ptr<Decoder, DecoderDeleter>(new Decoder);
    if (!openDecoder(decoder->decoder, m_sound->encoded, m_sound->encoding)) {
        delete decoder.release();
        return false;
    }
    if (decoder->decoder.outputChannels != m_channels) {
        return false;
    }
    if (start > 0 && ma_decoder_seek_to_pcm_frame(&decoder->decoder, start) != MA_SUCCESS) {
        // A format that cannot jump: read from the start up to the frame.
        if (ma_decoder_seek_to_pcm_frame(&decoder->decoder, 0) != MA_SUCCESS) {
            return false;
        }
        for (uint64_t left = start; left > 0;) {
            ma_uint64 read = 0;
            ma_decoder_read_pcm_frames(&decoder->decoder, m_scratch.data(), std::min<uint64_t>(left, 4096), &read);
            if (read == 0) {
                return false;
            }
            left -= read;
        }
    }
    m_frame = start;
    m_decoder = std::move(decoder);
    return true;
}

bool Stream::fill() {
    if (m_finished.load(std::memory_order_relaxed)) {
        return false;
    }
    if (!m_opened) {
        m_opened = true;
        if (!open()) {
            m_finished.store(true, std::memory_order_release);
            m_primed.store(true, std::memory_order_release);
            return false;
        }
    }
    bool worked = false;
    int emptyReads = 0;
    while (true) {
        const uint32_t write = m_write.load(std::memory_order_relaxed);
        const uint32_t space = m_capacity - (write - m_read.load(std::memory_order_acquire));
        uint64_t want = std::min<uint64_t>(space, 4096);
        if (m_looping) {
            want = std::min<uint64_t>(want, m_sound->info.loopEnd - std::min(m_frame, m_sound->info.loopEnd));
        }
        ma_uint64 read = 0;
        if (want > 0) {
            ma_decoder_read_pcm_frames(&m_decoder->decoder, m_scratch.data(), want, &read);
        } else if (space == 0) {
            break;
        }
        if (read > 0) {
            const uint32_t offset = write & (m_capacity - 1);
            const uint32_t first = std::min<uint32_t>(static_cast<uint32_t>(read), m_capacity - offset);
            std::copy_n(m_scratch.begin(), static_cast<size_t>(first) * m_channels, m_buffer.begin() + static_cast<ptrdiff_t>(offset * m_channels));
            std::copy_n(m_scratch.begin() + static_cast<ptrdiff_t>(first * m_channels), (static_cast<size_t>(read) - first) * m_channels, m_buffer.begin());
            m_write.store(write + static_cast<uint32_t>(read), std::memory_order_release);
            m_frame += read;
            worked = true;
            emptyReads = 0;
        }
        if (read < want || want == 0) {
            // The end of the sound, or of its loop.
            if (!m_looping || ++emptyReads > 2 || ma_decoder_seek_to_pcm_frame(&m_decoder->decoder, m_sound->info.loopStart) != MA_SUCCESS) {
                m_finished.store(true, std::memory_order_release);
                break;
            }
            m_frame = m_sound->info.loopStart;
        }
    }
    m_primed.store(true, std::memory_order_release);
    return worked;
}

void Stream::peek(int16_t* into, uint32_t count) const {
    const uint32_t offset = m_read.load(std::memory_order_relaxed) & (m_capacity - 1);
    const uint32_t first = std::min(count, m_capacity - offset);
    std::copy_n(m_buffer.begin() + static_cast<ptrdiff_t>(offset * m_channels), static_cast<size_t>(first) * m_channels, into);
    std::copy_n(m_buffer.begin(), static_cast<size_t>(count - first) * m_channels, into + static_cast<size_t>(first) * m_channels);
}

}

namespace audio {

bool decode(const std::byte* file, size_t size, std::string_view name, DecodedSound& into) {
    try {
        detail::SoundData sound;
        sound.kind = LoadKind::Decoded;
        sound.encoding = detail::encodingOf(name);
        if (!detail::loadSoundData(sound, std::vector<std::byte>(file, file + size))) {
            return false;
        }
        into.info = sound.info;
        into.samples = std::move(sound.samples);
        return true;
    } catch (...) {
        return false;
    }
}

}
