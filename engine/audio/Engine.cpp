#include "engine/audio/Internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include "engine/audio/Thread.h"

namespace audio {

namespace {

using namespace detail;
using namespace std::chrono_literals;

struct FileCloser {
    void operator()(std::FILE* file) const { std::fclose(file); }
};

// A WAV file of 16-bit frames. The sizes in its header are brought up to date about once a second, so the
// file can be read even when the program is ended from outside.
class WavWriter {
    public:
    WavWriter(const std::string& path, uint32_t sampleRate, uint32_t channels) : m_file(std::fopen(path.c_str(), "wb")), m_sampleRate(sampleRate), m_channels(channels) {
        header();
    }

    ~WavWriter() { header(); }

    void write(const float* frames, uint32_t frameCount) {
        if (!m_file) {
            return;
        }
        m_samples.resize(static_cast<size_t>(frameCount) * m_channels);
        for (size_t i = 0; i < m_samples.size(); i++) {
            m_samples[i] = static_cast<int16_t>(std::clamp(frames[i], -1.0f, 1.0f) * 32767.0f);
        }
        std::fwrite(m_samples.data(), sizeof(int16_t), m_samples.size(), m_file.get());
        m_frames += frameCount;
        if (m_frames - m_headerFrames >= m_sampleRate) {
            header();
        }
    }

    private:
    void header() {
        if (!m_file) {
            return;
        }
        const uint32_t frameBytes = m_channels * 2;
        const uint32_t dataBytes = static_cast<uint32_t>(m_frames * frameBytes);
        std::array<unsigned char, 44> bytes {};
        auto put32 = [&bytes](size_t at, uint32_t value) { std::memcpy(bytes.data() + at, &value, 4); };
        auto put16 = [&bytes](size_t at, uint16_t value) { std::memcpy(bytes.data() + at, &value, 2); };
        std::memcpy(bytes.data(), "RIFF", 4);
        put32(4, dataBytes + 36);
        std::memcpy(bytes.data() + 8, "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);
        put16(22, static_cast<uint16_t>(m_channels));
        put32(24, m_sampleRate);
        put32(28, m_sampleRate * frameBytes);
        put16(32, static_cast<uint16_t>(frameBytes));
        put16(34, 16);
        std::memcpy(bytes.data() + 36, "data", 4);
        put32(40, dataBytes);
        std::fseek(m_file.get(), 0, SEEK_SET);
        std::fwrite(bytes.data(), 1, bytes.size(), m_file.get());
        std::fseek(m_file.get(), 0, SEEK_END);
        std::fflush(m_file.get());
        m_headerFrames = m_frames;
    }

    std::unique_ptr<std::FILE, FileCloser> m_file;
    uint32_t m_sampleRate;
    uint32_t m_channels;
    uint64_t m_frames = 0;
    uint64_t m_headerFrames = 0;
    std::vector<int16_t> m_samples;
};

// The engine takes only numbers: a value that is not one is refused where it comes in, so that none reaches the mix.
template <class... Values>
bool finite(Values... values) {
    return (std::isfinite(values) && ...);
}

bool finite(const Vec3& v) {
    return finite(v.x, v.y, v.z);
}

bool finite(const ReverbProperties& p) {
    return finite(p.environmentSize, p.environmentDiffusion, p.decayTime, p.decayHFRatio, p.decayLFRatio, p.reflectionsDelay, p.reverbDelay, p.hfReference, p.lfReference, p.diffusion, p.density);
}

bool finite(const VoiceParams& p) {
    return finite(p.volume, p.pitch, p.minDistance, p.maxDistance, p.coneInsideAngle, p.coneOutsideAngle, p.coneOutsideVolume) && finite(p.position) && finite(p.coneDirection);
}

class MemorySource final : public FileSource {
    public:
    explicit MemorySource(std::vector<std::byte> bytes) : m_bytes(std::move(bytes)) {}
    size_t size() override { return m_bytes.size(); }
    size_t read(std::span<std::byte> into) override {
        const size_t count = std::min(into.size(), m_bytes.size() - m_offset);
        std::copy_n(m_bytes.begin() + static_cast<ptrdiff_t>(m_offset), count, into.begin());
        m_offset += count;
        return count;
    }

    private:
    std::vector<std::byte> m_bytes;
    size_t m_offset = 0;
};

class EngineImpl final : public Engine {
    public:
    // The device is opened first: its channels are the ones the mixer is made for.
    explicit EngineImpl(const Config& config)
        : m_config(normalized(config))
        , m_device(m_config.output == OutputKind::Device ? Device::open(m_config.deviceName, m_config.sampleRate, m_config.periodFrames, m_config.periods, m_wake) : nullptr)
        , m_layout(m_device ? m_device->layout() : m_config.speakers.empty() ? Layout::standard(m_config.channels) : Layout::named(m_config.speakers))
        , m_mixer(m_config, m_layout) {
        m_output = m_config.output;
        for (uint16_t slot = Mixer::MaxVoices; slot > 0; slot--) {
            m_freeVoices.push_back(static_cast<uint16_t>(slot - 1));
        }
        if (m_output == OutputKind::Device) {
            if (!m_device) {
                m_deviceFailed = true;
                m_output = OutputKind::Null;
            }
            m_knownDevices = Device::list();
        }
        if (m_output == OutputKind::File) {
            m_writer = std::make_unique<WavWriter>(m_config.filePath, m_config.sampleRate, m_layout.count);
        }
        m_loader = std::jthread([this](std::stop_token stop) { loaderThread(stop); });
        m_streamer = std::jthread([this](std::stop_token stop) { streamThread(stop); });
        if (m_output != OutputKind::Manual) {
            m_mixing = std::jthread([this](std::stop_token stop) { mixingThread(stop); });
        }
    }

    ~EngineImpl() override {
        // The threads end before what they use: the mixing thread first, it reads the voices' streams.
        m_mixing = {};
        m_streamer = {};
        m_loader = {};
        m_device.reset();
        m_writer.reset();
    }

    OutputKind output() const override { return m_output; }
    bool deviceFailed() const override { return m_deviceFailed; }
    std::string deviceName() const override { return m_device ? m_device->name() : std::string(); }
    uint32_t sampleRate() const override { return m_config.sampleRate; }
    uint32_t channels() const override { return m_layout.count; }
    const char* mixingPriority() const override { return m_mixingPriority.load(std::memory_order_acquire); }

    void update() override {
        m_publicEvents.clear();
        MixerEvent event;
        while (m_mixer.pop(event)) {
            VoiceRecord& record = m_voices[event.slot];
            if (event.kind == MixerEvent::Kind::Ended) {
                if (record.used && !record.stopped) {
                    record.ended = true;
                    m_publicEvents.push_back({ EventKind::VoiceEnded, idOf(event.slot) });
                }
            } else if (record.used) {
                freeVoice(event.slot);
            }
        }
        // A voice a limit stopped to make room has ended, for the game.
        for (VoiceId voice : m_stolen) {
            m_publicEvents.push_back({ EventKind::VoiceEnded, voice });
        }
        m_stolen.clear();
        applyMuteLimits();
        const uint64_t chunks = m_mixer.chunks.load(std::memory_order_acquire);
        std::erase_if(m_graveyard, [this, chunks](const Grave& grave) { return m_output == OutputKind::Manual || chunks >= grave.chunk + 2; });
    }

    std::span<const Event> events() override { return m_publicEvents; }

    bool devicesChanged() override {
        const bool moved = m_device && m_device->changed();
        return m_listChanged.exchange(false, std::memory_order_acq_rel) || moved;
    }

    bool deviceLayoutChanged() override { return m_device && m_device->layoutChanged(); }

    SoundId loadSound(std::unique_ptr<FileSource> source, LoadKind kind, std::string_view name) override {
        auto sound = std::make_shared<SoundData>();
        sound->name = name;
        sound->kind = kind;
        sound->encoding = encodingOf(name);
        uint32_t index;
        if (m_freeSounds.empty()) {
            index = static_cast<uint32_t>(m_sounds.size());
            m_sounds.emplace_back();
        } else {
            index = m_freeSounds.back();
            m_freeSounds.pop_back();
        }
        m_sounds[index].data = sound;
        {
            std::lock_guard lock(m_loadMutex);
            m_jobs.push_back({ std::move(sound), std::move(source) });
        }
        m_loadSignal.notify_all();
        return (static_cast<uint32_t>(m_sounds[index].generation) << 20) | (index + 1);
    }

    SoundId loadSound(std::vector<std::byte> bytes, LoadKind kind, std::string_view name) override {
        return loadSound(std::make_unique<MemorySource>(std::move(bytes)), kind, name);
    }

    void releaseSound(SoundId id) override {
        if (SoundSlot* slot = soundSlot(id)) {
            slot->data.reset();
            slot->generation = static_cast<uint16_t>((slot->generation + 1) & 0xFFF);
            m_freeSounds.push_back((id & 0xFFFFF) - 1);
        }
    }

    SoundState soundState(SoundId id) const override {
        const SoundSlot* slot = soundSlot(id);
        return slot ? slot->data->state.load(std::memory_order_acquire) : SoundState::Failed;
    }

    SoundInfo soundInfo(SoundId id) const override {
        const SoundSlot* slot = soundSlot(id);
        return slot && slot->data->state.load(std::memory_order_acquire) == SoundState::Ready ? slot->data->info : SoundInfo {};
    }

    void waitForSound(SoundId id) override {
        const SoundSlot* slot = soundSlot(id);
        if (!slot) {
            return;
        }
        std::shared_ptr<SoundData> sound = slot->data;
        std::unique_lock lock(m_loadMutex);
        m_loadedSignal.wait(lock, [&sound] { return sound->state.load(std::memory_order_acquire) != SoundState::Loading; });
    }

    VoiceId createVoice(SoundId soundId, const VoiceParams& params) override {
        const SoundSlot* soundSlotPtr = soundSlot(soundId);
        if (!soundSlotPtr || soundSlotPtr->data->state.load(std::memory_order_acquire) != SoundState::Ready) {
            return 0;
        }
        const std::shared_ptr<SoundData>& sound = soundSlotPtr->data;
        if (sound->info.frames == 0) {
            return 0;
        }
        if (!finite(params) || m_freeVoices.empty()) {
            return 0;
        }
        // Last: it may stop another voice to make room, which must not be done for a voice that does not start.
        if (!admit(params.limit)) {
            return 0;
        }
        const uint16_t slot = m_freeVoices.back();
        m_freeVoices.pop_back();
        VoiceRecord& record = m_voices[slot];
        record = VoiceRecord {};
        record.used = true;
        record.generation = m_nextGeneration++;
        if (m_nextGeneration == 0) {
            m_nextGeneration = 1;
        }
        record.sound = sound;
        record.limit = params.limit;
        record.bus = params.bus;
        record.order = m_nextOrder++;
        record.looping = params.looping;
        record.priority = params.priority;
        auto start = std::make_unique<StartData>();
        start->samples = sound->samples.data();
        start->stream = nullptr;
        start->frames = sound->info.frames;
        start->loopStart = sound->info.loopStart;
        start->loopEnd = sound->info.loopEnd;
        start->startFrame = params.startFrame < sound->info.frames ? params.startFrame : 0;
        start->channels = sound->info.channels;
        start->sampleRate = sound->info.sampleRate;
        start->params = params;
        // The cone is given by a direction; callers pass vectors of any length.
        Vec3& cone = start->params.coneDirection;
        const float coneLength = std::sqrt(cone.x * cone.x + cone.y * cone.y + cone.z * cone.z);
        cone = coneLength > 1e-6f && std::isfinite(coneLength) ? Vec3 { cone.x / coneLength, cone.y / coneLength, cone.z / coneLength } : Vec3 {};
        start->busIndex = busIndex(params.bus);
        // Over a limit that mutes, the newcomer starts silent; update() then ranks it with the others.
        record.limitTarget = overMuteLimit(params.limit) ? 0.0f : 1.0f;
        start->limitGain = record.limitTarget;
        const Vec3 offset { params.position.x - m_listener.x, params.position.y - m_listener.y, params.position.z - m_listener.z };
        const float distance = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
        const float loudness = params.volume * (params.spatial ? distanceGain(params.minDistance, params.maxDistance, distance, m_config.rolloffScale) : 1.0f);
        m_mixer.shared[slot].loudness.store(std::isfinite(loudness) ? loudness : 0.0f, std::memory_order_relaxed);
        m_mixer.shared[slot].mixed.store(false, std::memory_order_relaxed);
        if (sound->kind == LoadKind::Streamed) {
            record.stream = makeStream(sound, start->startFrame, params.looping);
            start->stream = record.stream.get();
        }
        record.start = std::move(start);
        Command command;
        command.op = Op::Start;
        command.slot = slot;
        command.start = record.start.get();
        send(command);
        return idOf(slot);
    }

    void setPaused(VoiceId voice, bool paused) override { sendValue(voice, Op::Pause, paused ? 1.0f : 0.0f); }

    void stop(VoiceId voice) override {
        if (VoiceRecord* record = voiceRecord(voice); record && !record->stopped) {
            sendValue(voice, Op::Stop, 0.0f);
            record->stopped = true;
        }
    }

    void setVolume(VoiceId voice, float volume) override {
        if (finite(volume)) {
            sendValue(voice, Op::Volume, std::clamp(volume, 0.0f, 4.0f));
        }
    }

    void setPitch(VoiceId voice, float pitch) override {
        if (finite(pitch)) {
            sendValue(voice, Op::Pitch, std::clamp(pitch, 0.01f, 8.0f));
        }
    }

    void setPriority(VoiceId voice, int32_t priority) override {
        if (VoiceRecord* record = voiceRecord(voice)) {
            record->priority = priority;
            sendValue(voice, Op::Priority, static_cast<float>(priority));
        }
    }

    void setPosition(VoiceId voice, const Vec3& position) override { sendValue(voice, Op::Position, position.x, position.y, position.z); }
    void setDistances(VoiceId voice, float minDistance, float maxDistance) override { sendValue(voice, Op::Distances, minDistance, maxDistance); }
    void setSpatialBlend(VoiceId voice, float blend) override { sendValue(voice, Op::Blend, blend); }

    void setBus(VoiceId voice, BusId bus) override {
        if (VoiceRecord* record = voiceRecord(voice)) {
            record->bus = bus;
            sendValue(voice, Op::SetBus, static_cast<float>(busIndex(bus)));
        }
    }

    void setLimit(VoiceId voice, LimitId limit) override {
        if (VoiceRecord* record = voiceRecord(voice); record && record->limit != limit) {
            record->limit = 0;
            const bool over = overMuteLimit(limit);
            record->limit = limit;
            if (over && !record->stopped) {
                setLimitGain(slotOf(voice), 0.0f, m_limits[limit - 1].fade);
            }
        }
    }

    void seek(VoiceId voice, uint64_t frame) override {
        VoiceRecord* record = voiceRecord(voice);
        if (!record || record->stopped) {
            return;
        }
        Command command;
        command.slot = slotOf(voice);
        if (record->stream) {
            // A new decoder at the new place takes over; the old one leaves once the mixing thread has let go of it.
            std::shared_ptr<Stream> stream = makeStream(record->sound, std::min(frame, record->sound->info.frames), record->looping);
            command.op = Op::SwapStream;
            command.stream = stream.get();
            command.extra = std::min(frame, record->sound->info.frames);
            // Told at once to who asks for the place; the mixing thread confirms it when it takes the new decoder.
            m_mixer.shared[command.slot].frame.store(command.extra, std::memory_order_relaxed);
            send(command);
            retire(std::move(record->stream));
            record->stream = std::move(stream);
        } else {
            command.op = Op::Seek;
            command.frame = frame;
            send(command);
        }
    }

    VoiceStatus status(VoiceId voice) const override {
        VoiceStatus status;
        const VoiceRecord* record = voiceRecord(voice);
        if (!record) {
            return status;
        }
        const uint16_t slot = slotOf(voice);
        status.playing = !record->ended && !record->stopped;
        status.mixed = m_mixer.shared[slot].mixed.load(std::memory_order_relaxed);
        status.audible = status.mixed && m_mixer.shared[slot].audible.load(std::memory_order_relaxed);
        status.audibility = m_mixer.shared[slot].audibility.load(std::memory_order_relaxed);
        status.frame = m_mixer.shared[slot].frame.load(std::memory_order_relaxed);
        return status;
    }

    SoundInfo voiceSoundInfo(VoiceId voice) const override {
        const VoiceRecord* record = voiceRecord(voice);
        return record ? record->sound->info : SoundInfo {};
    }

    void setListener(const Vec3& position, const Vec3& forward, const Vec3& up, const Vec3& velocity) override {
        if (!finite(position) || !finite(forward) || !finite(up) || !finite(velocity)) {
            return;
        }
        m_listener = position;
        Command command;
        command.op = Op::Listener;
        const std::array<Vec3, 4> vectors { position, forward, up, velocity };
        for (size_t i = 0; i < vectors.size(); i++) {
            command.values[i * 3] = vectors[i].x;
            command.values[i * 3 + 1] = vectors[i].y;
            command.values[i * 3 + 2] = vectors[i].z;
        }
        send(command);
    }

    Vec3 listenerPosition() const override { return m_listener; }

    LimitId createLimit(uint32_t maxAudible) override {
        if (!m_freeLimits.empty()) {
            const uint32_t index = m_freeLimits.back();
            m_freeLimits.pop_back();
            m_limits[index] = { true, maxAudible, LimitBehavior::StealLowest, 0.0f };
            return index + 1;
        }
        m_limits.push_back({ true, maxAudible, LimitBehavior::StealLowest, 0.0f });
        return static_cast<LimitId>(m_limits.size());
    }

    void setLimitBehavior(LimitId limit, LimitBehavior behavior, float muteFadeSeconds) override {
        if (limit >= 1 && limit <= m_limits.size() && m_limits[limit - 1].used) {
            m_limits[limit - 1].behavior = behavior;
            m_limits[limit - 1].fade = finite(muteFadeSeconds) ? std::max(muteFadeSeconds, 0.0f) : 0.0f;
        }
    }

    void destroyLimit(LimitId limit) override {
        if (limit >= 1 && limit <= m_limits.size() && m_limits[limit - 1].used) {
            m_limits[limit - 1].used = false;
            m_freeLimits.push_back(limit - 1);
            for (VoiceRecord& record : m_voices) {
                if (record.used && record.limit == limit) {
                    record.limit = 0;
                }
            }
        }
    }

    BusId createBus() override {
        for (uint16_t index = 1; index < Mixer::MaxBuses; index++) {
            if (!m_buses[index].bus) {
                m_buses[index].bus = std::make_unique<Bus>();
                m_buses[index].bus->buffer.assign(static_cast<size_t>(Mixer::ChunkFrames) * m_layout.count, 0.0f);
                Command command;
                command.op = Op::AddBus;
                command.slot = index;
                command.bus = m_buses[index].bus.get();
                send(command);
                return index;
            }
        }
        return 0;
    }

    void destroyBus(BusId bus) override {
        const uint16_t index = busIndex(bus);
        if (!index) {
            return;
        }
        for (VoiceRecord& record : m_voices) {
            if (record.used && record.bus == bus) {
                record.bus = 0;
            }
        }
        Command command;
        command.op = Op::RemoveBus;
        command.slot = index;
        send(command);
        for (std::unique_ptr<Effect>& effect : m_buses[index].effects) {
            retire(std::move(effect));
        }
        retire(std::move(m_buses[index].bus));
    }

    void setBusVolume(BusId bus, float volume) override {
        if (const uint16_t index = busIndex(bus); index && finite(volume)) {
            m_buses[index].bus->volume.store(volume, std::memory_order_relaxed);
        }
    }

    uint32_t busVoiceCount(BusId bus) const override {
        uint32_t count = 0;
        for (const VoiceRecord& record : m_voices) {
            if (record.used && record.bus == bus && !record.stopped && !record.ended) {
                count++;
            }
        }
        return count;
    }

    EffectId addEffect(BusId bus, EffectKind kind) override {
        const uint16_t index = busIndex(bus);
        if (!index) {
            return 0;
        }
        BusRecord& record = m_buses[index];
        for (size_t i = 0; i < record.effects.size(); i++) {
            if (!record.effects[i]) {
                record.effects[i] = makeEffect(kind, m_config.sampleRate, m_layout.count);
                record.bus->effects[i].store(record.effects[i].get(), std::memory_order_release);
                return (static_cast<EffectId>(index) << 8) | static_cast<EffectId>(i + 1);
            }
        }
        return 0;
    }

    void setEffectParameter(EffectId effect, int index, float value) override {
        if (Effect* e = effectOf(effect); e && finite(value)) {
            e->setParameter(index, value);
        }
    }

    void setEffectBypass(EffectId effect, bool bypass) override {
        if (Effect* e = effectOf(effect)) {
            e->bypass.store(bypass, std::memory_order_relaxed);
        }
    }

    void setEffectActive(EffectId effect, bool active) override {
        if (Effect* e = effectOf(effect)) {
            e->active.store(active, std::memory_order_relaxed);
        }
    }

    void removeEffect(EffectId effect) override {
        if (!effectOf(effect)) {
            return;
        }
        BusRecord& record = m_buses[effect >> 8];
        const size_t index = (effect & 0xFF) - 1;
        record.bus->effects[index].store(nullptr, std::memory_order_release);
        retire(std::move(record.effects[index]));
    }

    void setReverb(const ReverbProperties& properties) override {
        if (!finite(properties)) {
            return;
        }
        Command command;
        command.op = Op::Reverb;
        command.reverb = properties;
        send(command);
    }

    Stats stats() const override {
        Stats stats;
        for (const VoiceRecord& record : m_voices) {
            if (record.used && !record.stopped && !record.ended) {
                stats.voices++;
            }
        }
        stats.audible = m_mixer.audibleCount.load(std::memory_order_relaxed);
        stats.framesMixed = m_mixer.framesMixed.load(std::memory_order_relaxed);
        stats.streamUnderruns = m_mixer.streamUnderruns.load(std::memory_order_relaxed);
        stats.clippedFrames = m_mixer.clippedFrames.load(std::memory_order_relaxed);
        stats.starvedFrames = m_device ? m_device->starved() : 0;
        stats.mixSeconds = static_cast<double>(m_mixer.mixNanoseconds.load(std::memory_order_relaxed)) * 1e-9;
        return stats;
    }

    void render(std::span<float> frames) override {
        if (m_output != OutputKind::Manual) {
            return;
        }
        // Streams are decoded here, between blocks, so that a manual render gives the same frames every time.
        const uint32_t total = static_cast<uint32_t>(frames.size() / m_layout.count);
        for (uint32_t done = 0; done < total;) {
            // Only this thread changes the list, and with this output only this thread fills.
            for (const std::shared_ptr<Stream>& stream : m_streams) {
                stream->fill();
            }
            const uint32_t count = std::min(total - done, Mixer::ChunkFrames);
            m_mixer.mix(frames.data() + static_cast<size_t>(done) * m_layout.count, count);
            done += count;
        }
    }

    private:
    struct SoundSlot {
        std::shared_ptr<SoundData> data;
        uint16_t generation = 1;
    };

    struct VoiceRecord {
        bool used = false;
        bool stopped = false;
        bool ended = false;
        bool looping = false;
        uint16_t generation = 0;
        std::shared_ptr<SoundData> sound;
        std::shared_ptr<Stream> stream;
        std::unique_ptr<StartData> start;
        LimitId limit = 0;
        BusId bus = 0;
        uint64_t order = 0;
        int32_t priority = 128;
        float loudness = 0.0f; // as read for the last ranking
        float limitTarget = 1.0f;
    };

    struct Limit {
        bool used;
        uint32_t maxAudible;
        LimitBehavior behavior;
        float fade;
    };

    struct BusRecord {
        std::unique_ptr<Bus> bus;
        std::array<std::unique_ptr<Effect>, Bus::MaxEffects> effects;
    };

    // Something the mixing thread may still hold: freed two chunks later.
    struct Grave {
        uint64_t chunk;
        std::shared_ptr<Stream> stream;
        std::unique_ptr<Effect> effect;
        std::unique_ptr<Bus> bus;
        std::unique_ptr<StartData> start;
    };

    struct Job {
        std::shared_ptr<SoundData> sound;
        std::unique_ptr<FileSource> source;
    };

    static Config normalized(Config config) {
        if (config.sampleRate < 8000 || config.sampleRate > 192000) {
            config.sampleRate = 48000;
        }
        if (config.periodFrames == 0) {
            config.periodFrames = config.sampleRate / 100;
        }
        if (config.periods == 0) {
            config.periods = 3;
        }
        config.channels = config.channels == 0 ? 2 : std::min(config.channels, MaxChannels);
        if (config.queueMilliseconds == 0) {
            config.queueMilliseconds = DefaultQueueMilliseconds;
        }
        config.queueMilliseconds = std::clamp(config.queueMilliseconds, 10u, 250u);
        return config;
    }

    static uint16_t slotOf(VoiceId voice) { return static_cast<uint16_t>((voice & 0xFFFF) - 1); }
    VoiceId idOf(uint16_t slot) const { return (static_cast<VoiceId>(m_voices[slot].generation) << 16) | (static_cast<VoiceId>(slot) + 1); }

    const VoiceRecord* voiceRecord(VoiceId voice) const {
        const uint32_t slot = (voice & 0xFFFF) - 1;
        if (voice == 0 || slot >= Mixer::MaxVoices) {
            return nullptr;
        }
        const VoiceRecord& record = m_voices[slot];
        return record.used && record.generation == (voice >> 16) ? &record : nullptr;
    }

    VoiceRecord* voiceRecord(VoiceId voice) { return const_cast<VoiceRecord*>(std::as_const(*this).voiceRecord(voice)); }

    const SoundSlot* soundSlot(SoundId id) const {
        const uint32_t index = (id & 0xFFFFF) - 1;
        if (id == 0 || index >= m_sounds.size()) {
            return nullptr;
        }
        const SoundSlot& slot = m_sounds[index];
        return slot.data && slot.generation == (id >> 20) ? &slot : nullptr;
    }

    SoundSlot* soundSlot(SoundId id) { return const_cast<SoundSlot*>(std::as_const(*this).soundSlot(id)); }

    uint16_t busIndex(BusId bus) const { return bus < Mixer::MaxBuses && m_buses[bus].bus ? static_cast<uint16_t>(bus) : uint16_t { 0 }; }

    Effect* effectOf(EffectId effect) {
        const uint32_t bus = effect >> 8;
        const uint32_t index = (effect & 0xFF) - 1;
        if (effect == 0 || bus >= Mixer::MaxBuses || index >= Bus::MaxEffects || !m_buses[bus].bus) {
            return nullptr;
        }
        return m_buses[bus].effects[index].get();
    }

    void send(const Command& command) {
        while (!m_mixer.push(command)) {
            if (m_output == OutputKind::Manual) {
                m_mixer.drain();
            } else {
                m_wake.signal();
                std::this_thread::yield();
            }
        }
    }

    void sendValue(VoiceId voice, Op op, float a, float b = 0.0f, float c = 0.0f) {
        const VoiceRecord* record = voiceRecord(voice);
        if (!record || record->stopped || !finite(a, b, c)) {
            return;
        }
        Command command;
        command.op = op;
        command.slot = slotOf(voice);
        command.values[0] = a;
        command.values[1] = b;
        command.values[2] = c;
        send(command);
    }

    void retire(std::shared_ptr<Stream> stream) {
        if (!stream) {
            return;
        }
        {
            std::lock_guard lock(m_streamMutex);
            std::erase(m_streams, stream);
        }
        Grave grave;
        grave.chunk = m_mixer.chunks.load(std::memory_order_acquire);
        grave.stream = std::move(stream);
        m_graveyard.push_back(std::move(grave));
    }

    template <class T>
    void retire(std::unique_ptr<T> object) {
        if (!object) {
            return;
        }
        Grave grave;
        grave.chunk = m_mixer.chunks.load(std::memory_order_acquire);
        if constexpr (std::is_same_v<T, Effect>) {
            grave.effect = std::move(object);
        } else if constexpr (std::is_same_v<T, Bus>) {
            grave.bus = std::move(object);
        } else {
            grave.start = std::move(object);
        }
        m_graveyard.push_back(std::move(grave));
    }

    // The stream thread opens the decoder and decodes the first frames: the game's thread waits for neither. The
    // voice is silent, and stays at its first frame, until they are there.
    std::shared_ptr<Stream> makeStream(const std::shared_ptr<SoundData>& sound, uint64_t frame, bool looping) {
        auto stream = std::make_shared<Stream>(sound, frame, looping);
        {
            std::lock_guard lock(m_streamMutex);
            m_streams.push_back(stream);
            m_streamWork = true;
        }
        m_streamSignal.notify_all();
        return stream;
    }

    void freeVoice(uint16_t slot) {
        VoiceRecord& record = m_voices[slot];
        if (record.stream) {
            std::lock_guard lock(m_streamMutex);
            std::erase(m_streams, record.stream);
        }
        // The mixing thread told that it has let go of the voice: its data can leave now.
        record = VoiceRecord {};
        m_freeVoices.insert(m_freeVoices.begin(), slot);
    }

    // True when a new voice may start under this limit; makes room when the limit says so.
    bool admit(LimitId limitId) {
        if (limitId < 1 || limitId > m_limits.size() || !m_limits[limitId - 1].used) {
            return true;
        }
        const Limit& limit = m_limits[limitId - 1];
        if (limit.behavior == LimitBehavior::Mute) {
            return true;
        }
        uint32_t count = 0;
        int quietest = -1;
        float quietestLevel = 0.0f;
        for (uint16_t slot = 0; slot < Mixer::MaxVoices; slot++) {
            const VoiceRecord& record = m_voices[slot];
            if (!record.used || record.limit != limitId || record.stopped || record.ended) {
                continue;
            }
            count++;
            const float level = m_mixer.shared[slot].audibility.load(std::memory_order_relaxed);
            if (quietest < 0 || level < quietestLevel || (level == quietestLevel && record.order < m_voices[static_cast<size_t>(quietest)].order)) {
                quietest = slot;
                quietestLevel = level;
            }
        }
        if (count < limit.maxAudible) {
            return true;
        }
        if (limit.behavior == LimitBehavior::Fail || quietest < 0) {
            return false;
        }
        m_stolen.push_back(idOf(static_cast<uint16_t>(quietest)));
        stop(idOf(static_cast<uint16_t>(quietest)));
        return true;
    }

    void setLimitGain(uint16_t slot, float target, float fadeSeconds) {
        m_voices[slot].limitTarget = target;
        Command command;
        command.op = Op::LimitGain;
        command.slot = slot;
        command.values[0] = target;
        command.values[1] = fadeSeconds;
        send(command);
    }

    bool mutes(const VoiceRecord& record) const {
        return record.used && !record.stopped && !record.ended && record.limit >= 1 && record.limit <= m_limits.size() && m_limits[record.limit - 1].used && m_limits[record.limit - 1].behavior == LimitBehavior::Mute;
    }

    // True when a limit that mutes already lets as many voices be heard as it may.
    bool overMuteLimit(LimitId limitId) const {
        if (limitId < 1 || limitId > m_limits.size() || !m_limits[limitId - 1].used || m_limits[limitId - 1].behavior != LimitBehavior::Mute) {
            return false;
        }
        uint32_t heard = 0;
        for (const VoiceRecord& record : m_voices) {
            if (record.limit == limitId && mutes(record) && record.limitTarget > 0.0f) {
                heard++;
            }
        }
        return heard >= m_limits[limitId - 1].maxAudible;
    }

    // Under each limit that mutes, the voices heard are the most important ones, then the loudest, then the oldest,
    // chosen again at every update: a voice that comes near takes the place of one that went far.
    void applyMuteLimits() {
        // There can be thousands of limits and few voices: start from the voices.
        m_ordered.clear();
        for (uint16_t slot = 0; slot < Mixer::MaxVoices; slot++) {
            VoiceRecord& record = m_voices[slot];
            if (mutes(record)) {
                // Read once: the mixing thread changes it, and a sort needs values that hold still.
                record.loudness = m_mixer.shared[slot].loudness.load(std::memory_order_relaxed);
                m_ordered.push_back(slot);
            } else if (record.used && !record.stopped && !record.ended && record.limitTarget != 1.0f) {
                // It left the limit that held it down.
                setLimitGain(slot, 1.0f, 0.0f);
            }
        }
        std::sort(m_ordered.begin(), m_ordered.end(), [this](uint16_t a, uint16_t b) {
            const VoiceRecord& ra = m_voices[a];
            const VoiceRecord& rb = m_voices[b];
            if (ra.limit != rb.limit) {
                return ra.limit < rb.limit;
            }
            if (ra.priority != rb.priority) {
                return ra.priority < rb.priority;
            }
            if (ra.loudness != rb.loudness) {
                return ra.loudness > rb.loudness;
            }
            return ra.order < rb.order;
        });
        uint32_t rank = 0;
        for (size_t n = 0; n < m_ordered.size(); n++) {
            VoiceRecord& record = m_voices[m_ordered[n]];
            rank = n > 0 && m_voices[m_ordered[n - 1]].limit == record.limit ? rank + 1 : 0;
            const Limit& limit = m_limits[record.limit - 1];
            const float target = rank < limit.maxAudible ? 1.0f : 0.0f;
            if (record.limitTarget != target) {
                setLimitGain(m_ordered[n], target, limit.fade);
            }
        }
    }

    void loaderThread(std::stop_token stop) {
        while (true) {
            Job job;
            {
                std::unique_lock lock(m_loadMutex);
                if (!m_loadSignal.wait(lock, stop, [this] { return !m_jobs.empty(); })) {
                    return;
                }
                job = std::move(m_jobs.front());
                m_jobs.pop_front();
            }
            // Nothing a file can do may end this thread: a load that throws is a load that failed.
            bool ok = false;
            try {
                std::vector<std::byte> bytes(job.source->size());
                size_t done = 0;
                while (done < bytes.size()) {
                    const size_t read = job.source->read(std::span(bytes).subspan(done));
                    if (read == 0) {
                        break;
                    }
                    done += read;
                }
                job.source.reset();
                ok = done == bytes.size() && loadSoundData(*job.sound, std::move(bytes));
            } catch (...) {
                ok = false;
            }
            {
                std::lock_guard lock(m_loadMutex);
                job.sound->state.store(ok ? SoundState::Ready : SoundState::Failed, std::memory_order_release);
            }
            m_loadedSignal.notify_all();
        }
    }

    void streamThread(std::stop_token stop) {
        auto lastList = std::chrono::steady_clock::now();
        auto lastOpen = lastList;
        std::vector<std::shared_ptr<Stream>> streams;
        while (!stop.stop_requested()) {
            // The list is copied and the decoding done outside the lock, which the game's thread takes for every
            // voice that starts or ends. With the manual output the caller of render() decodes.
            if (m_output != OutputKind::Manual) {
                {
                    std::lock_guard lock(m_streamMutex);
                    streams = m_streams;
                    m_streamWork = false;
                }
                for (const std::shared_ptr<Stream>& stream : streams) {
                    stream->fill();
                }
                streams.clear();
            }
            // Also without a device: one that appears is the way back from the null output.
            if (m_config.output == OutputKind::Device && std::chrono::steady_clock::now() - lastList > 1s) {
                lastList = std::chrono::steady_clock::now();
                std::vector<std::string> names = Device::list();
                if (names != m_knownDevices) {
                    m_knownDevices = std::move(names);
                    m_listChanged.store(true, std::memory_order_release);
                    lastOpen = lastList;
                } else if (m_deviceFailed && !m_knownDevices.empty() && lastList - lastOpen > DeviceRetryTime) {
                    // A device is listed and could not be opened: it may have been busy or not ready yet. The list
                    // does not change when it becomes free, so it is tried now and then, and the game is told as
                    // for a new device once it opens. Nothing is played into it here.
                    lastOpen = lastList;
                    Wake unused;
                    if (Device::open(m_config.deviceName, m_config.sampleRate, m_config.periodFrames, m_config.periods, unused)) {
                        m_listChanged.store(true, std::memory_order_release);
                    }
                }
            }
            std::unique_lock lock(m_streamMutex);
            m_streamSignal.wait_for(lock, stop, 10ms, [this] { return m_streamWork && m_output != OutputKind::Manual; });
        }
    }

    void mixingThread(std::stop_token stop) {
        std::vector<float> block(static_cast<size_t>(Mixer::ChunkFrames) * 2 * m_layout.count);
        const uint32_t blockFrames = Mixer::ChunkFrames * 2;
        const double rate = static_cast<double>(m_config.sampleRate);
        const uint32_t target = static_cast<uint32_t>(static_cast<uint64_t>(m_config.sampleRate) * m_config.queueMilliseconds / 1000);
        const MixingThreadScope scope(m_config.raiseMixingPriority && m_device != nullptr);
        m_mixingPriority.store(scope.priority(), std::memory_order_release);
        auto start = std::chrono::steady_clock::now();
        auto lastDeviceMix = start;
        uint64_t produced = 0;
        while (!stop.stop_requested()) {
            m_wake.wait(5ms);
            const auto now = std::chrono::steady_clock::now();
            if (m_device) {
                bool mixed = false;
                while (m_device->queued() < target) {
                    const uint32_t count = std::min(blockFrames, target - m_device->queued());
                    m_mixer.mix(block.data(), count);
                    m_device->write(block.data(), count);
                    mixed = true;
                }
                if (mixed) {
                    lastDeviceMix = now;
                } else if (now - lastDeviceMix > 100ms) {
                    // The device takes nothing: the mix goes on at the pace of the clock so that sounds still end.
                    uint64_t due = static_cast<uint64_t>(std::chrono::duration<double>(now - lastDeviceMix).count() * rate);
                    due = std::min<uint64_t>(due, m_config.sampleRate / 2);
                    while (due > 0) {
                        const uint32_t count = static_cast<uint32_t>(std::min<uint64_t>(blockFrames, due));
                        m_mixer.mix(block.data(), count);
                        due -= count;
                    }
                    lastDeviceMix = now;
                }
                continue;
            }
            uint64_t due = static_cast<uint64_t>(std::chrono::duration<double>(now - start).count() * rate);
            if (due > produced + m_config.sampleRate) {
                // The program did not run for a while: that time is not mixed.
                start = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(static_cast<double>(produced) / rate));
                due = produced;
            }
            while (produced < due) {
                const uint32_t count = static_cast<uint32_t>(std::min<uint64_t>(blockFrames, due - produced));
                m_mixer.mix(block.data(), count);
                if (m_writer) {
                    m_writer->write(block.data(), count);
                }
                produced += count;
            }
        }
    }

    // Measured with every processor busy and the process held to two of them: see the specification.
    static constexpr uint32_t DefaultQueueMilliseconds = 60;
    // Between two tries of a listed device that did not open.
    static constexpr std::chrono::seconds DeviceRetryTime { 3 };

    // In this order: each is made from the ones before it.
    Config m_config;
    Wake m_wake;
    std::unique_ptr<Device> m_device;
    Layout m_layout;
    Mixer m_mixer;
    std::atomic<const char*> m_mixingPriority { "normal priority" };
    OutputKind m_output = OutputKind::Null;
    bool m_deviceFailed = false;
    std::unique_ptr<WavWriter> m_writer;
    std::vector<SoundSlot> m_sounds;
    std::vector<uint32_t> m_freeSounds;
    std::array<VoiceRecord, Mixer::MaxVoices> m_voices;
    std::vector<uint16_t> m_freeVoices;
    std::vector<uint16_t> m_ordered;
    uint16_t m_nextGeneration = 1;
    uint64_t m_nextOrder = 1;
    std::vector<Limit> m_limits;
    std::vector<uint32_t> m_freeLimits;
    std::array<BusRecord, Mixer::MaxBuses> m_buses;
    std::vector<Grave> m_graveyard;
    std::vector<Event> m_publicEvents;
    std::vector<VoiceId> m_stolen;
    Vec3 m_listener;

    std::mutex m_loadMutex;
    std::condition_variable_any m_loadSignal;
    std::condition_variable_any m_loadedSignal;
    std::deque<Job> m_jobs;

    std::mutex m_streamMutex;
    std::condition_variable_any m_streamSignal;
    bool m_streamWork = false; // a stream was added since the last pass
    std::vector<std::shared_ptr<Stream>> m_streams;
    std::vector<std::string> m_knownDevices; // stream thread, after the constructor
    std::atomic<bool> m_listChanged { false };

    std::jthread m_loader;
    std::jthread m_streamer;
    std::jthread m_mixing;
};

}

std::unique_ptr<Engine> Engine::create(const Config& config) {
    return std::make_unique<EngineImpl>(config);
}

std::vector<std::string> Engine::outputDevices() {
    return detail::Device::list();
}

void Engine::useStandInDevices(bool enabled, std::vector<std::string> names) {
    detail::Device::standIn(enabled, std::move(names));
}

}
