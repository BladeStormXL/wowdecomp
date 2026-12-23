#ifndef ENGINE_AUDIO_TYPES_H
#define ENGINE_AUDIO_TYPES_H

// The plain values of the sound engine, for code that names them without driving the engine.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace audio {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

using SoundId = uint32_t;  // data of one file; 0 is none
using VoiceId = uint32_t;  // one playing instance; 0 is none
using BusId = uint32_t;    // a group of voices with effects; 0 is the main mix
using EffectId = uint32_t; // one effect of a bus; 0 is none
using LimitId = uint32_t;  // a limit on voices heard together; 0 is none

struct SoundInfo {
    uint32_t channels = 0;
    uint32_t sampleRate = 0;
    uint64_t frames = 0;
    uint64_t loopStart = 0; // first frame of the loop
    uint64_t loopEnd = 0;   // one past the last frame of the loop
    bool streamed = false;
};

enum class EffectKind {
    PitchShift,
    HighPass,
    LowPass,
    Chorus,
    Echo,
};

// Parameter numbers of the effects. They are the numbers the game's tables were written for.
namespace param {
inline constexpr int PitchShiftPitch = 0;     // 0.5 to 2.0
inline constexpr int PitchShiftWindow = 1;    // accepted, not used
inline constexpr int FilterCutoff = 0;        // Hz
inline constexpr int FilterResonance = 1;     // 1.0 to 10.0
inline constexpr int ChorusDryMix = 0;
inline constexpr int ChorusWetMix1 = 1;
inline constexpr int ChorusWetMix2 = 2;
inline constexpr int ChorusWetMix3 = 3;
inline constexpr int ChorusDelay = 4;         // ms
inline constexpr int ChorusRate = 5;          // Hz
inline constexpr int ChorusDepth = 6;         // 0 to 1
inline constexpr int ChorusFeedback = 7;      // 0 to 1
inline constexpr int EchoDelay = 0;           // ms
inline constexpr int EchoDecayRatio = 1;      // 0 to 1
inline constexpr int EchoDryMix = 3;
inline constexpr int EchoWetMix = 4;
}

// A room, with the numbers of the EAX and I3DL2 listener properties. Levels are in hundredths of a decibel.
struct ReverbProperties {
    int32_t environment = -1;        // -1: no reverb
    float environmentSize = 7.5f;    // metres
    float environmentDiffusion = 1.0f;
    int32_t room = -10000;           // level of the whole effect
    int32_t roomHF = -10000;         // level of the high frequencies, relative
    int32_t roomLF = 0;
    float decayTime = 1.0f;          // seconds to fall by 60 dB
    float decayHFRatio = 1.0f;       // decay of the high frequencies over decayTime
    float decayLFRatio = 1.0f;
    int32_t reflections = -2602;     // level of the early reflections, relative to room
    float reflectionsDelay = 0.007f; // seconds
    int32_t reverb = 200;            // level of the late reverberation, relative to room
    float reverbDelay = 0.011f;      // seconds after the first reflection
    float hfReference = 5000.0f;     // Hz
    float lfReference = 250.0f;
    float diffusion = 100.0f;        // percent
    float density = 100.0f;          // percent

    bool off() const { return environment < 0 || room <= -10000; }
};

// Decodes a whole file, for callers that want the samples and no engine (tests, conversions). The name tells the
// format by its ending; without one the content decides.
struct DecodedSound {
    SoundInfo info;
    std::vector<int16_t> samples; // interleaved
};
bool decode(const std::byte* file, size_t size, std::string_view name, DecodedSound& into);

}

#endif
