#ifndef ENGINE_AUDIO_AUDIO_H
#define ENGINE_AUDIO_AUDIO_H

// The sound engine as the game sees it. Nothing here names the library that opens the device and decodes the files,
// so that library can change without the game.
//
// Threads: every function is called from one thread, the game's. The mixing runs on the device's thread (or on a
// thread of ours for the null and file outputs); it takes no lock and allocates nothing. Files are read and decoded
// by two threads of the engine.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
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

enum class OutputKind {
    Device, // the sound device
    Null,   // mixed in real time and dropped
    File,   // mixed in real time and written to a WAV file
    Manual, // mixed only when render() is called: tests and measures
};

struct Config {
    OutputKind output = OutputKind::Device;
    std::string filePath;         // File
    std::string deviceName;       // Device; empty is the system's default device
    uint32_t sampleRate = 48000;  // of the mix
    uint32_t audibleVoices = 32;  // voices mixed together; the others advance without being heard
    uint32_t periodFrames = 0;    // 0 lets the engine choose a short period
    uint32_t periods = 0;         // 0 lets the engine choose
    float rolloffScale = 4.0f;    // distance curve, see Engine::distanceGain
    float twoDimensionalGain = 0.6f; // level of a voice without a place in the world
};

enum class LoadKind {
    Decoded,  // decoded whole into memory
    Streamed, // kept compressed, decoded while it plays
};

enum class SoundState {
    Loading,
    Ready,
    Failed,
};

struct SoundInfo {
    uint32_t channels = 0;
    uint32_t sampleRate = 0;
    uint64_t frames = 0;
    uint64_t loopStart = 0; // first frame of the loop
    uint64_t loopEnd = 0;   // one past the last frame of the loop
    bool streamed = false;
};

// Where a file's bytes come from. read() is called by a thread of the engine, in order, until the end.
class FileSource {
    public:
    virtual ~FileSource() = default;
    virtual size_t size() = 0;
    virtual size_t read(std::span<std::byte> into) = 0;
};

enum class LimitBehavior {
    Mute,        // a voice over the limit plays silent and comes up when a place frees
    StealLowest, // a voice over the limit stops the quietest one
    Fail,        // a voice over the limit does not start
};

struct VoiceParams {
    bool spatial = false;        // has a place in the world
    bool looping = false;
    bool reverb = true;          // feeds the reverb
    float volume = 1.0f;
    float pitch = 1.0f;
    int32_t priority = 128;      // 0 is the most important, 256 the least
    uint64_t startFrame = 0;
    Vec3 position;
    float minDistance = 1.0f;
    float maxDistance = 10000.0f;
    float coneInsideAngle = 360.0f;  // degrees
    float coneOutsideAngle = 360.0f;
    float coneOutsideVolume = 1.0f;
    Vec3 coneDirection;              // zero: no cone
    BusId bus = 0;
    LimitId limit = 0;
};

struct VoiceStatus {
    bool playing = false;  // started and not ended
    bool audible = false;  // among the voices that are mixed
    float audibility = 0.0f; // volume after distance, 0 to 1
    uint64_t frame = 0;    // position in the sound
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

enum class EventKind {
    VoiceEnded, // reached its end, or was stopped by a limit to make room
};

struct Event {
    EventKind kind;
    VoiceId voice;
};

struct Stats {
    uint32_t voices = 0;        // started and not ended
    uint32_t audible = 0;       // mixed in the last block
    uint64_t framesMixed = 0;
    uint64_t streamUnderruns = 0; // blocks where a stream had no data ready
    uint64_t clippedFrames = 0; // frames the limiter had to hold back
    double mixSeconds = 0.0;    // time spent mixing since the start
};

class Engine {
    public:
    // Never fails: when the device cannot be opened the engine falls back to the null output and says so.
    static std::unique_ptr<Engine> create(const Config& config);

    // Names of the output devices of the computer, in the order of the system.
    static std::vector<std::string> outputDevices();

    virtual ~Engine() = default;

    virtual OutputKind output() const = 0;
    virtual bool deviceFailed() const = 0;       // Device was asked and could not be opened
    virtual std::string deviceName() const = 0;  // name of the device in use, empty when none
    virtual uint32_t sampleRate() const = 0;

    // Once a frame: frees what ended, applies the limits. Then events() gives what happened since the last call.
    virtual void update() = 0;
    virtual std::span<const Event> events() = 0;
    // True once after the list of devices, or the device in use, changed.
    virtual bool devicesChanged() = 0;

    // Sounds. The source is read by another thread; the sound is Loading until then.
    virtual SoundId loadSound(std::unique_ptr<FileSource> source, LoadKind kind, std::string_view name) = 0;
    virtual SoundId loadSound(std::vector<std::byte> bytes, LoadKind kind, std::string_view name) = 0;
    virtual void releaseSound(SoundId sound) = 0; // voices that play it keep it until they end
    virtual SoundState soundState(SoundId sound) const = 0;
    virtual SoundInfo soundInfo(SoundId sound) const = 0;
    virtual void waitForSound(SoundId sound) = 0;


    // Voices. A voice starts paused; 0 when the sound is not Ready or a limit refuses it.
    virtual VoiceId createVoice(SoundId sound, const VoiceParams& params) = 0;
    virtual void setPaused(VoiceId voice, bool paused) = 0;
    virtual void stop(VoiceId voice) = 0; // a few milliseconds of fade, no event
    virtual void setVolume(VoiceId voice, float volume) = 0;
    virtual void setPitch(VoiceId voice, float pitch) = 0;
    virtual void setPriority(VoiceId voice, int32_t priority) = 0;
    virtual void setPosition(VoiceId voice, const Vec3& position) = 0;
    virtual void setDistances(VoiceId voice, float minDistance, float maxDistance) = 0;
    virtual void setSpatialBlend(VoiceId voice, float blend) = 0; // 0: as without a place, 1: fully placed
    virtual void setBus(VoiceId voice, BusId bus) = 0;
    virtual void setLimit(VoiceId voice, LimitId limit) = 0;
    virtual void seek(VoiceId voice, uint64_t frame) = 0;
    virtual VoiceStatus status(VoiceId voice) const = 0;
    virtual SoundInfo voiceSoundInfo(VoiceId voice) const = 0;

    // The listener. Right handed: right = forward x up.
    virtual void setListener(const Vec3& position, const Vec3& forward, const Vec3& up, const Vec3& velocity) = 0;
    virtual Vec3 listenerPosition() const = 0;

    // Limits on the voices heard together (the same sound three times, ...).
    virtual LimitId createLimit(uint32_t maxAudible) = 0;
    virtual void setLimitBehavior(LimitId limit, LimitBehavior behavior, float muteFadeSeconds) = 0;
    virtual void destroyLimit(LimitId limit) = 0;

    // Buses and their effects.
    virtual BusId createBus() = 0;
    virtual void destroyBus(BusId bus) = 0;
    virtual void setBusVolume(BusId bus, float volume) = 0;
    virtual uint32_t busVoiceCount(BusId bus) const = 0;
    virtual EffectId addEffect(BusId bus, EffectKind kind) = 0;
    virtual void setEffectParameter(EffectId effect, int index, float value) = 0;
    virtual void setEffectBypass(EffectId effect, bool bypass) = 0;
    virtual void setEffectActive(EffectId effect, bool active) = 0;
    virtual void removeEffect(EffectId effect) = 0;

    virtual void setReverb(const ReverbProperties& properties) = 0;

    virtual Stats stats() const = 0;

    // Manual output only: mixes the next frames, interleaved stereo.
    virtual void render(std::span<float> stereoFrames) = 0;

    // The gain of a voice at a distance: 1 up to minDistance, then minDistance / (minDistance + scale * (d -
    // minDistance)), brought down in a straight line to 0 over the last tenth before maxDistance.
    static float distanceGain(float minDistance, float maxDistance, float distance, float rolloffScale);
};

// Decodes a whole file, for callers that want the samples and no engine (tests, conversions).
struct DecodedSound {
    SoundInfo info;
    std::vector<int16_t> samples; // interleaved
};
bool decode(std::span<const std::byte> file, std::string_view name, DecodedSound& into);

}

#endif
