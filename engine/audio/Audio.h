#ifndef ENGINE_AUDIO_AUDIO_H
#define ENGINE_AUDIO_AUDIO_H

// The sound engine as the game sees it. Nothing here names the library that opens the device and decodes the files,
// so that library can change without the game.
//
// Threads: every function is called from one thread, the game's. The mixing runs on a thread of the engine, which
// takes no lock and allocates nothing; the device's own thread only copies what that one made ready. Files are read
// and decoded by two more threads of the engine.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/audio/Types.h"

namespace audio {

// The most output channels the engine mixes for: a 7.1 set of speakers.
inline constexpr uint32_t MaxChannels = 8;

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
    // Output channels for the null, file and manual outputs, 1 to 8, in the usual order of that many speakers
    // (2: left right; 4: + back left, back right; 6: left right centre low back left back right; 8: + side left,
    // side right); 0 is 2. A device is opened with its own count and order, whatever this says.
    uint32_t channels = 0;
    // For the same outputs, when not empty, instead of channels: the speaker of each channel, in order, as names
    // separated by spaces among M, FL, FR, FC, LFE, BL, BR, BC, SL, SR; another word is a channel left silent.
    // "FL FR FC LFE SL SR" is the 5.1 set whose surround speakers stand at the sides.
    std::string speakers;
    uint32_t audibleVoices = 32;  // voices mixed together; the others advance without being heard
    uint32_t periodFrames = 0;    // 0 lets the engine choose a short period
    uint32_t periods = 0;         // 0 lets the engine choose
    uint32_t queueMilliseconds = 0; // sound kept ready ahead of the device; 0 lets the engine choose
    bool raiseMixingPriority = true; // the mixing thread asks the system for the priority of sound threads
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

// Where a file's bytes come from. read() is called by a thread of the engine, in order, until the end.
class FileSource {
    public:
    virtual ~FileSource() = default;
    virtual size_t size() = 0;
    virtual size_t read(std::span<std::byte> into) = 0;
};

enum class LimitBehavior {
    Mute,        // the most important, then the loudest voices are heard; the others play silent until they rank
    StealLowest, // a voice over the limit stops the quietest one
    Fail,        // a voice over the limit does not start
};

struct VoiceParams {
    bool spatial = false;        // has a place in the world
    bool looping = false;
    bool reverb = true;          // feeds the reverb
    bool frontOnly = false;      // without a place: only in the front left and right speakers, whatever others exist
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
    bool mixed = false;    // the mixer has taken it at least once: audible and audibility mean something
    bool audible = false;  // among the voices that are mixed
    float audibility = 0.0f; // volume after distance, 0 to 1
    uint64_t frame = 0;    // position in the sound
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
    uint64_t starvedFrames = 0; // frames the device asked for and the mix had not ready: each is a gap that is heard
    double mixSeconds = 0.0;    // time spent mixing since the start
};

class Engine {
    public:
    // Never fails: when the device cannot be opened the engine falls back to the null output and says so.

    static std::unique_ptr<Engine> create(const Config& config);

    // Names of the output devices of the computer; the system's default device is the first.
    static std::vector<std::string> outputDevices();

    // For tests. While enabled, the computer's devices are replaced by this list of names, the first being the
    // default one; a device opened from it takes frames at the pace of the clock and drops them, and counts as lost
    // when its name leaves the list. A name may end with "|" and a number of channels, 2 without; "|0" is a device
    // that is listed and cannot be opened. Nothing reaches a real device.
    static void useStandInDevices(bool enabled, std::vector<std::string> names = {});

    virtual ~Engine() = default;

    virtual OutputKind output() const = 0;
    // Device was asked and could not be opened. The engine then runs on the null output and keeps watching the
    // list of devices: devicesChanged() tells when making an engine again may open one.
    virtual bool deviceFailed() const = 0;
    virtual std::string deviceName() const = 0;  // name of the device in use, empty when none
    virtual uint32_t sampleRate() const = 0;
    virtual uint32_t channels() const = 0;       // of the output the engine mixes for
    // The way the mixing thread runs, for the log: "sound class", "high priority" or "normal priority".
    virtual const char* mixingPriority() const = 0;

    // Once a frame: frees what ended, applies the limits. Then events() gives what happened since the last call.
    virtual void update() = 0;
    virtual std::span<const Event> events() = 0;
    // True once after the list of devices, or the device in use, changed.
    virtual bool devicesChanged() = 0;
    // True once after the device in use took another number or order of channels than the engine mixes for: an engine
    // made again will mix for the new ones. Until then the system fits what it is given to its speakers.
    virtual bool deviceLayoutChanged() = 0;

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

    // Buses and their effects. A bus holds up to eight effects; the one added last is the first the sound goes
    // through.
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

    // Manual output only: mixes the next frames, channels() samples each.
    virtual void render(std::span<float> frames) = 0;

    // The gain of a voice at a distance: 1 up to minDistance, then minDistance / (minDistance + scale * (d -
    // minDistance)), brought down in a straight line to 0 over the last tenth before maxDistance.
    static float distanceGain(float minDistance, float maxDistance, float distance, float rolloffScale);
};

inline bool decode(std::span<const std::byte> file, std::string_view name, DecodedSound& into) {
    return decode(file.data(), file.size(), name, into);
}

}

#endif
