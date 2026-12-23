#ifndef ENGINE_AUDIO_INTERNAL_H
#define ENGINE_AUDIO_INTERNAL_H

// Shared by the files of the engine, not by the game.

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <semaphore>
#include <string>
#include <string_view>
#include <vector>
#include "engine/audio/Audio.h"
#include "engine/audio/Effects.h"

namespace audio::detail {

// One writer thread, one reader thread, no lock. Capacity is a power of two.
template <class T, uint32_t Capacity>
class Queue {
    public:
    bool push(const T& value) {
        const uint32_t write = m_write.load(std::memory_order_relaxed);
        if (write - m_read.load(std::memory_order_acquire) == Capacity) {
            return false;
        }
        m_items[write & (Capacity - 1)] = value;
        m_write.store(write + 1, std::memory_order_release);
        return true;
    }

    bool pop(T& value) {
        const uint32_t read = m_read.load(std::memory_order_relaxed);
        if (read == m_write.load(std::memory_order_acquire)) {
            return false;
        }
        value = m_items[read & (Capacity - 1)];
        m_read.store(read + 1, std::memory_order_release);
        return true;
    }

    private:
    static_assert((Capacity & (Capacity - 1)) == 0);
    std::array<T, Capacity> m_items {};
    std::atomic<uint32_t> m_write { 0 };
    std::atomic<uint32_t> m_read { 0 };
};

// What an output channel feeds. None is a channel the engine leaves silent.
enum class Speaker : uint8_t { None, Mono, FrontLeft, FrontRight, FrontCenter, LowFrequency, BackLeft, BackRight, BackCenter, SideLeft, SideRight };

// The channels of an output, in its own order.
struct Layout {
    uint32_t count = 2;
    std::array<Speaker, MaxChannels> speakers { Speaker::FrontLeft, Speaker::FrontRight };

    bool operator==(const Layout&) const = default;
    // The usual order of that many speakers; the count is brought into 1 to MaxChannels.
    static Layout standard(uint32_t count);
    // From names separated by spaces, in the order of the channels: M, FL, FR, FC, LFE, BL, BR, BC, SL, SR; any
    // other word is a channel left silent. Two channels when there is no name.
    static Layout named(std::string_view names);
};

enum class Encoding { Unknown, Wav, Mp3, Flac, Vorbis };

struct SoundData {
    std::string name;
    LoadKind kind = LoadKind::Decoded;
    Encoding encoding = Encoding::Unknown;
    std::atomic<SoundState> state { SoundState::Loading };
    SoundInfo info;
    std::vector<int16_t> samples;  // Decoded
    std::vector<std::byte> encoded; // Streamed
};

Encoding encodingOf(std::string_view name);
// Fills info, and samples or keeps encoded, from the bytes of a file. False for a file that cannot be played, whatever
// is wrong with it; nothing is thrown.
bool loadSoundData(SoundData& sound, std::vector<std::byte> bytes);

// A playing instance of a streamed sound: a decoder and the frames it has ready. fill() is called by one thread (the
// stream thread, or the game's with the manual output) and opens the decoder the first time; the other functions are
// for the mixing thread.
class Stream {
    public:
    Stream(std::shared_ptr<const SoundData> sound, uint64_t startFrame, bool looping);
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    // Decodes until the buffer is full or the sound ends. False when there was nothing to do.
    bool fill();

    uint32_t channels() const { return m_channels; }
    uint32_t available() const { return m_write.load(std::memory_order_acquire) - m_read.load(std::memory_order_relaxed); }
    bool finished() const { return m_finished.load(std::memory_order_acquire); }
    // True once fill() ran: before that an empty buffer is not a late decoder.
    bool primed() const { return m_primed.load(std::memory_order_acquire); }
    // Copies frames without taking them; count must not be more than available().
    void peek(int16_t* into, uint32_t count) const;
    void consume(uint32_t count) { m_read.store(m_read.load(std::memory_order_relaxed) + count, std::memory_order_release); }

    private:
    bool open();

    struct Decoder;
    struct DecoderDeleter {
        void operator()(Decoder* decoder) const;
    };

    std::shared_ptr<const SoundData> m_sound;
    std::unique_ptr<Decoder, DecoderDeleter> m_decoder;
    std::vector<int16_t> m_buffer;
    std::vector<int16_t> m_scratch;
    uint32_t m_capacity = 0; // frames, a power of two
    uint32_t m_channels = 0;
    uint64_t m_frame = 0;    // next frame the decoder gives
    uint64_t m_startFrame = 0;
    bool m_looping = false;
    bool m_opened = false;
    std::atomic<bool> m_primed { false };
    std::atomic<uint32_t> m_write { 0 };
    std::atomic<uint32_t> m_read { 0 };
    std::atomic<bool> m_finished { false };
};

struct Bus {
    static constexpr uint32_t MaxEffects = 8;
    std::array<std::atomic<Effect*>, MaxEffects> effects {};
    std::atomic<float> volume { 1.0f };
    std::atomic<uint32_t> voices { 0 }; // written by the mixing thread
    // Mixing thread only.
    std::vector<float> buffer;
    bool touched = false;
    uint32_t tail = 0;
};

enum class Op : uint8_t {
    Start, Pause, Stop, Volume, Pitch, Priority, Position, Distances, Blend, SetBus, LimitGain, Seek, SwapStream,
    Listener, AddBus, RemoveBus, Reverb, Flush,
};

struct StartData {
    const int16_t* samples;
    Stream* stream;
    uint64_t frames;
    uint64_t loopStart;
    uint64_t loopEnd;
    uint64_t startFrame;
    uint32_t channels;
    uint32_t sampleRate;
    VoiceParams params; // bus and limit are resolved by the sender
    uint16_t busIndex;
    float limitGain;    // 0 for a voice that starts over a limit that mutes
};

struct Command {
    Op op;
    uint16_t slot;
    uint64_t extra = 0;
    union {
        const StartData* start; // owned by the sender until the voice is freed
        float values[12];
        uint64_t frame;
        Stream* stream;
        Bus* bus;
        ReverbProperties reverb;
    };
    Command() : op(Op::Pause), slot(0), values {} {}
};

struct MixerEvent {
    enum class Kind : uint8_t { Ended, Freed };
    Kind kind;
    uint16_t slot;
};

class Mixer {
    public:
    static constexpr uint32_t MaxVoices = 512;
    static constexpr uint32_t MaxBuses = 128;
    static constexpr uint32_t ChunkFrames = 256;

    Mixer(const Config& config, const Layout& layout);

    uint32_t channels() const { return m_channels; }

    // Game thread.
    bool push(const Command& command) { return m_commands.push(command); }
    bool pop(MixerEvent& event) { return m_events.pop(event); }

    // Mixing thread: applies the waiting commands, then mixes interleaved frames of channels() samples.
    void mix(float* out, uint32_t frameCount);
    // Applies the waiting commands without mixing: for the manual output, where the game thread is the mixing thread.
    void drain();

    struct Shared {
        std::atomic<uint64_t> frame { 0 };
        std::atomic<float> audibility { 0.0f };
        // Volume after distance, before the gain of a limit. The game's thread writes its own estimate when it makes
        // the voice, then the mixing thread keeps it up to date, also while the voice is paused.
        std::atomic<float> loudness { 0.0f };
        std::atomic<bool> audible { false };
        std::atomic<bool> mixed { false }; // cleared by the game's thread when it makes the voice
    };
    std::array<Shared, MaxVoices> shared;
    std::atomic<uint32_t> audibleCount { 0 };
    std::atomic<uint64_t> framesMixed { 0 };
    std::atomic<uint64_t> chunks { 0 }; // what the mixing thread dropped two chunks ago is no longer in its hands
    std::atomic<uint64_t> streamUnderruns { 0 };
    std::atomic<uint64_t> clippedFrames { 0 };
    std::atomic<uint64_t> mixNanoseconds { 0 };

    private:
    enum class State : uint8_t { Free, Paused, Playing, Stopping, Done };

    struct Voice {
        State state = State::Free;
        bool fresh = true;      // not heard yet: its first block starts at full level
        bool endReported = false;
        bool ended = false;
        StartData data {};
        uint64_t position = 0;  // frame
        uint64_t fraction = 0;  // 32 bits below the frame
        uint64_t consumed = 0;  // frames taken from a stream
        float volume = 1.0f;
        float pitch = 1.0f;
        float blend = 1.0f;
        float limitGain = 1.0f;
        float limitTarget = 1.0f;
        float limitStep = 0.0f; // a frame
        int32_t priority = 128;
        Vec3 place;
        float minDistance = 1.0f;
        float maxDistance = 10000.0f;
        uint16_t bus = 0;
        std::array<float, MaxChannels> gains {};   // in use, one an output channel
        std::array<float, MaxChannels> targets {}; // to reach by the end of the chunk
        float send = 0.0f;
        float targetSend = 0.0f;
        float audibility = 0.0f;
        float loudness = 0.0f;
        float step = 1.0f;
    };

    void apply(const Command& command);
    void chunk(float* out, uint32_t frameCount);
    void prepare(Voice& voice);
    void place(float side, float front, std::array<float, MaxChannels>& gains) const;
    void render(Voice& voice, uint16_t slot, bool audible, uint32_t frameCount);
    bool report(MixerEvent::Kind kind, uint16_t slot);

    // Which channel of a two-channel sound without a place an output channel takes.
    enum class Feed : uint8_t { Both, Left, Right };

    // A speaker a placed sound can be heard from, by its angle from straight ahead, clockwise.
    struct RingSpeaker {
        float angle;
        uint32_t channel;
    };

    Config m_config;
    Layout m_layout;
    uint32_t m_channels;
    std::array<float, MaxChannels> m_flatGain {}; // of a voice without a place
    std::array<float, MaxChannels> m_frontGain {}; // of one without a place that is kept to the front speakers
    std::array<Feed, MaxChannels> m_feed {};
    std::array<float, MaxChannels> m_wetGain {};  // of the reverb
    std::array<RingSpeaker, MaxChannels> m_ring {};
    uint32_t m_ringCount = 0;
    std::vector<float> m_wet;                     // the reverb's two channels, when the output has not two
    std::array<std::vector<float>, 3> m_source;   // a block of a voice: both channels as one, left, right
    Queue<Command, 4096> m_commands;
    Queue<MixerEvent, 2048> m_events;
    std::array<Voice, MaxVoices> m_voices;
    std::array<uint16_t, MaxVoices> m_order {};
    std::array<Bus*, MaxBuses> m_buses {};
    Bus m_main;
    std::vector<float> m_reverbInput;
    std::vector<int16_t> m_scratch;
    Reverb m_reverb;
    Vec3 m_listener;
    Vec3 m_forward { 1.0f, 0.0f, 0.0f };
    Vec3 m_up { 0.0f, 0.0f, 1.0f };
    Vec3 m_right { 0.0f, -1.0f, 0.0f };
    Vec3 m_velocity;
    float m_limiterGain = 1.0f;
};

// Lets a thread sleep until another has work for it, or a time passes. signal() takes no lock.
class Wake {
    public:
    void signal() {
        if (!m_pending.exchange(true, std::memory_order_acq_rel)) {
            m_semaphore.release();
        }
    }

    template <class Duration>
    void wait(Duration timeout) {
        (void)m_semaphore.try_acquire_for(timeout);
        m_pending.store(false, std::memory_order_release);
        while (m_semaphore.try_acquire()) {
        }
    }

    private:
    std::counting_semaphore<64> m_semaphore { 0 };
    std::atomic<bool> m_pending { false };
};

// The sound device. The device takes frames from a queue that the mixing thread fills: its callback only copies.
class Device {
    public:
    static std::unique_ptr<Device> open(const std::string& name, uint32_t sampleRate, uint32_t periodFrames, uint32_t periods, Wake& wake);
    // The names of the output devices, the system's default one first.
    static std::vector<std::string> list();
    // Replaces the system's devices by a list of names; see Engine::useStandInDevices.
    static void standIn(bool enabled, std::vector<std::string> names);

    virtual ~Device() = default;
    virtual std::string name() const = 0;
    virtual uint32_t queued() const = 0;
    // The channels the device takes, as it gave them when it was opened.
    virtual Layout layout() const = 0;
    virtual void write(const float* frames, uint32_t frameCount) = 0;
    virtual bool changed() = 0; // true once after the device stopped or moved to another output
    virtual bool layoutChanged() = 0; // true once after the device took other channels than layout()
    virtual uint64_t starved() const = 0; // frames the device asked for and did not get
};

}

#endif
