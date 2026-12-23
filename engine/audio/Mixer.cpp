#include "engine/audio/Internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

namespace audio {

float Engine::distanceGain(float minDistance, float maxDistance, float distance, float rolloffScale) {
    if (distance >= maxDistance) {
        return 0.0f;
    }
    if (distance <= minDistance) {
        return 1.0f;
    }
    const float gain = minDistance / ((distance - minDistance) * rolloffScale + minDistance);
    const float fadeStart = maxDistance * 0.9f;
    if (distance > fadeStart) {
        return gain * (1.0f - (distance - fadeStart) / (maxDistance - fadeStart));
    }
    return gain;
}

}

namespace audio::detail {

namespace {

constexpr float SpeedOfSound = 340.0f;
constexpr float MaxStep = 8.0f;
constexpr uint64_t One = 1ull << 32;

Vec3 subtract(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(const Vec3& a, const Vec3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

Vec3 normalized(const Vec3& v, const Vec3& fallback) {
    const float length = std::sqrt(dot(v, v));
    if (!(length > 1e-6f)) {
        return fallback;
    }
    return { v.x / length, v.y / length, v.z / length };
}

}

Layout Layout::named(std::string_view names) {
    using S = Speaker;
    static constexpr std::pair<std::string_view, Speaker> known[] = {
        { "M", S::Mono }, { "FL", S::FrontLeft }, { "FR", S::FrontRight }, { "FC", S::FrontCenter }, { "LFE", S::LowFrequency },
        { "BL", S::BackLeft }, { "BR", S::BackRight }, { "BC", S::BackCenter }, { "SL", S::SideLeft }, { "SR", S::SideRight },
    };
    Layout layout;
    layout.count = 0;
    layout.speakers.fill(S::None);
    size_t at = 0;
    while (at < names.size() && layout.count < MaxChannels) {
        const size_t end = std::min(names.find(' ', at), names.size());
        if (end > at) {
            const std::string_view name = names.substr(at, end - at);
            const auto* found = std::find_if(std::begin(known), std::end(known), [name](const auto& entry) { return entry.first == name; });
            layout.speakers[layout.count++] = found != std::end(known) ? found->second : S::None;
        }
        at = end + 1;
    }
    return layout.count ? layout : standard(2);
}

Layout Layout::standard(uint32_t count) {
    using S = Speaker;
    Layout layout;
    layout.count = std::clamp(count, 1u, MaxChannels);
    switch (layout.count) {
        case 1:
            layout.speakers = { S::Mono };
            break;
        case 2:
            layout.speakers = { S::FrontLeft, S::FrontRight };
            break;
        case 3:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::FrontCenter };
            break;
        case 4:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::BackLeft, S::BackRight };
            break;
        case 5:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::FrontCenter, S::BackLeft, S::BackRight };
            break;
        case 6:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::FrontCenter, S::LowFrequency, S::BackLeft, S::BackRight };
            break;
        case 7:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::FrontCenter, S::LowFrequency, S::BackCenter, S::SideLeft, S::SideRight };
            break;
        default:
            layout.speakers = { S::FrontLeft, S::FrontRight, S::FrontCenter, S::LowFrequency, S::BackLeft, S::BackRight, S::SideLeft, S::SideRight };
            break;
    }
    return layout;
}

Mixer::Mixer(const Config& config, const Layout& layout) : m_config(config), m_layout(layout), m_channels(std::clamp(layout.count, 1u, MaxChannels)), m_wet(ChunkFrames * 2, 0.0f), m_reverbInput(ChunkFrames, 0.0f), m_scratch((static_cast<size_t>(MaxStep) * ChunkFrames + 4) * 2, 0), m_reverb(config.sampleRate) {
    m_main.buffer.assign(ChunkFrames * m_channels, 0.0f);
    for (std::vector<float>& source : m_source) {
        source.assign(ChunkFrames, 0.0f);
    }
    m_config.audibleVoices = std::clamp(m_config.audibleVoices, 1u, MaxVoices);

    // A voice without a place: the level of each speaker, as the old engine set them (front 0.6, surround 0.2, centre
    // 0.001, nothing in the low frequency channel), kept in proportion when the front level is another. The old
    // engine went by the number of speakers alone; here the surround level goes to the speakers the device really
    // has behind the listener: the back pair, else the side pair, else a single back speaker. What stands there
    // besides them has the level of the centre.
    const float front = m_config.twoDimensionalGain;
    const float surround = front * (0.2f / 0.6f);
    const float trace = front * (0.001f / 0.6f);
    const float degree = std::numbers::pi_v<float> / 180.0f;
    const auto has = [this](Speaker a, Speaker b) { return std::any_of(m_layout.speakers.begin(), m_layout.speakers.begin() + m_channels, [a, b](Speaker s) { return s == a || s == b; }); };
    const bool backs = has(Speaker::BackLeft, Speaker::BackRight);
    const bool sides = has(Speaker::SideLeft, Speaker::SideRight);
    const bool backCenter = has(Speaker::BackCenter, Speaker::BackCenter);
    const float back = surround;
    const float sideLevel = backs ? trace : surround;
    const float backCenterLevel = backs || sides ? trace : surround;
    // Where the pairs stand: the back pair behind the side pair when there is one, else nearer the sides; a side
    // pair with nothing behind it stands where a back pair alone does.
    const float backAngle = sides ? 150.0f : 110.0f;
    const float sideAngle = backs || backCenter ? 90.0f : 110.0f;
    auto ring = [this, degree](uint32_t channel, float degrees) { m_ring[m_ringCount++] = { degrees * degree, channel }; };
    for (uint32_t c = 0; c < m_channels; c++) {
        switch (m_layout.speakers[c]) {
            case Speaker::Mono:
                m_flatGain[c] = front;
                break;
            case Speaker::FrontLeft:
                m_flatGain[c] = front;
                m_feed[c] = Feed::Left;
                ring(c, -30.0f);
                break;
            case Speaker::FrontRight:
                m_flatGain[c] = front;
                m_feed[c] = Feed::Right;
                ring(c, 30.0f);
                break;
            case Speaker::FrontCenter:
                m_flatGain[c] = trace;
                break;
            case Speaker::BackLeft:
                m_flatGain[c] = back;
                m_feed[c] = Feed::Left;
                ring(c, -backAngle);
                break;
            case Speaker::BackRight:
                m_flatGain[c] = back;
                m_feed[c] = Feed::Right;
                ring(c, backAngle);
                break;
            case Speaker::BackCenter:
                m_flatGain[c] = backCenterLevel;
                ring(c, 180.0f);
                break;
            case Speaker::SideLeft:
                m_flatGain[c] = sideLevel;
                m_feed[c] = Feed::Left;
                ring(c, -sideAngle);
                break;
            case Speaker::SideRight:
                m_flatGain[c] = sideLevel;
                m_feed[c] = Feed::Right;
                ring(c, sideAngle);
                break;
            case Speaker::LowFrequency:
            case Speaker::None:
                break;
        }
    }
    if (m_channels == 2) {
        // Two channels are a left and a right, whatever the device calls them.
        m_flatGain = { front, front };
        m_feed = { Feed::Left, Feed::Right };
    }
    // A voice kept to the front: the same levels, and nothing elsewhere.
    for (uint32_t c = 0; c < m_channels; c++) {
        const Speaker speaker = m_layout.speakers[c];
        const bool isFront = m_channels == 2 || speaker == Speaker::Mono || speaker == Speaker::FrontLeft || speaker == Speaker::FrontRight;
        m_frontGain[c] = isFront ? m_flatGain[c] : 0.0f;
    }
    std::sort(m_ring.begin(), m_ring.begin() + m_ringCount, [](const RingSpeaker& a, const RingSpeaker& b) { return a.angle < b.angle; });
    // The reverb's left and right go to every left and right speaker, at the same power in all as in two.
    const auto pairs = static_cast<float>(std::count(m_feed.begin(), m_feed.begin() + m_channels, Feed::Left));
    for (uint32_t c = 0; c < m_channels; c++) {
        if (m_layout.speakers[c] == Speaker::Mono) {
            m_wetGain[c] = 0.5f;
        } else if (m_feed[c] != Feed::Both && pairs > 0.0f) {
            m_wetGain[c] = 1.0f / std::sqrt(pairs);
        }
    }
}

// The gain of each speaker for a sound in a direction, given by how far it is to the right and to the front. Two
// speakers: equal power between them. More: equal power between the two speakers on either side of the direction,
// all around the listener; the centre speaker is left to sounds without a place. A sound high above or far below has
// no direction on that ring: as it nears the line through the listener's head it spreads over all of the ring, at the
// same power, so that it does not jump from one pair to the opposite one when it crosses that line.
void Mixer::place(float side, float front, std::array<float, MaxChannels>& gains) const {
    const float quarter = std::numbers::pi_v<float> * 0.25f;
    if (m_channels == 2) {
        const float angle = (side + 1.0f) * quarter;
        gains[0] = std::cos(angle);
        gains[1] = std::sin(angle);
        return;
    }
    if (m_ringCount < 2) {
        // One speaker: the level a centred sound has in each of two.
        gains[m_ringCount ? m_ring[0].channel : 0] = std::cos(quarter);
        return;
    }
    if (m_ringCount == 2) {
        // A left and a right among channels that take no placed sound: as with two channels.
        const float angle = (side + 1.0f) * quarter;
        gains[m_ring[0].channel] = std::cos(angle);
        gains[m_ring[1].channel] = std::sin(angle);
        return;
    }
    const float turn = 2.0f * std::numbers::pi_v<float>;
    const float angle = std::atan2(side, front);
    bool placed = false;
    for (uint32_t i = 0; i < m_ringCount; i++) {
        const RingSpeaker& a = m_ring[i];
        const RingSpeaker& b = m_ring[(i + 1) % m_ringCount];
        float to = b.angle;
        float at = angle;
        if (i + 1 == m_ringCount) {
            // The pair across the back, where the angles wrap.
            to += turn;
            if (at < a.angle) {
                at += turn;
            }
        }
        if (at >= a.angle && at <= to) {
            const float t = (at - a.angle) / std::max(to - a.angle, 1e-6f);
            gains[a.channel] = std::cos(t * 2.0f * quarter);
            gains[b.channel] = std::sin(t * 2.0f * quarter);
            placed = true;
            break;
        }
    }
    if (!placed) {
        gains[m_ring[0].channel] = 1.0f;
    }
    // Below this share of the distance lying in the listener's plane (a sound more than 60 degrees up or down) the
    // spreading starts.
    constexpr float SpreadBelow = 0.5f;
    const float level = std::sqrt(side * side + front * front);
    if (level < SpreadBelow) {
        const float share = level / SpreadBelow;
        const float even = (1.0f - share) / static_cast<float>(m_ringCount);
        for (uint32_t i = 0; i < m_ringCount; i++) {
            float& gain = gains[m_ring[i].channel];
            gain = std::sqrt(gain * gain * share + even);
        }
    }
}

bool Mixer::report(MixerEvent::Kind kind, uint16_t slot) {
    return m_events.push({ kind, slot });
}

void Mixer::apply(const Command& command) {
    Voice& voice = m_voices[command.slot % MaxVoices];
    switch (command.op) {
        case Op::Start: {
            voice = Voice {};
            voice.data = *command.start;
            voice.state = State::Paused;
            voice.position = voice.data.startFrame;
            voice.volume = voice.data.params.volume;
            voice.pitch = voice.data.params.pitch;
            voice.priority = voice.data.params.priority;
            voice.place = voice.data.params.position;
            voice.minDistance = voice.data.params.minDistance;
            voice.maxDistance = voice.data.params.maxDistance;
            voice.bus = voice.data.busIndex;
            voice.limitGain = voice.limitTarget = voice.data.limitGain;
            Shared& s = shared[command.slot % MaxVoices];
            s.frame.store(voice.position, std::memory_order_relaxed);
            s.audibility.store(0.0f, std::memory_order_relaxed);
            s.audible.store(false, std::memory_order_relaxed);
            break;
        }
        case Op::Pause:
            if (voice.state == State::Paused && command.values[0] == 0.0f) {
                voice.state = State::Playing;
            } else if (voice.state == State::Playing && command.values[0] != 0.0f) {
                voice.state = State::Paused;
                voice.gains.fill(0.0f);
                voice.send = 0.0f;
                voice.fresh = true;
            }
            break;
        case Op::Stop:
            if (voice.state == State::Playing && !voice.fresh) {
                voice.state = State::Stopping;
            } else if (voice.state != State::Free) {
                voice.state = State::Done;
            }
            break;
        case Op::Volume:
            voice.volume = command.values[0];
            break;
        case Op::Pitch:
            voice.pitch = command.values[0];
            break;
        case Op::Priority:
            voice.priority = static_cast<int32_t>(command.values[0]);
            break;
        case Op::Position:
            voice.place = { command.values[0], command.values[1], command.values[2] };
            break;
        case Op::Distances:
            voice.minDistance = command.values[0];
            voice.maxDistance = command.values[1];
            break;
        case Op::Blend:
            voice.blend = std::clamp(command.values[0], 0.0f, 1.0f);
            break;
        case Op::SetBus:
            voice.bus = static_cast<uint16_t>(command.values[0]);
            break;
        case Op::LimitGain: {
            voice.limitTarget = command.values[0];
            const float frames = command.values[1] * static_cast<float>(m_config.sampleRate);
            if (frames < 1.0f || voice.fresh) {
                voice.limitGain = voice.limitTarget;
                voice.limitStep = 0.0f;
            } else {
                voice.limitStep = 1.0f / frames;
            }
            break;
        }
        case Op::Seek:
            if (voice.state != State::Free && !voice.data.stream) {
                voice.position = std::min(command.frame, voice.data.frames);
                voice.fraction = 0;
                shared[command.slot % MaxVoices].frame.store(voice.position, std::memory_order_relaxed);
            }
            break;
        case Op::SwapStream:
            if (voice.state != State::Free) {
                voice.data.stream = command.stream;
                voice.data.startFrame = command.extra;
                voice.consumed = 0;
                voice.fraction = 0;
                // The place is the new one from now on, also while the new decoder has given nothing yet.
                shared[command.slot % MaxVoices].frame.store(command.extra, std::memory_order_relaxed);
            }
            break;
        case Op::Listener:
            m_listener = { command.values[0], command.values[1], command.values[2] };
            m_forward = normalized({ command.values[3], command.values[4], command.values[5] }, { 1.0f, 0.0f, 0.0f });
            m_up = normalized({ command.values[6], command.values[7], command.values[8] }, { 0.0f, 0.0f, 1.0f });
            m_right = normalized(cross(m_forward, m_up), { 0.0f, -1.0f, 0.0f });
            m_velocity = { command.values[9], command.values[10], command.values[11] };
            break;
        case Op::AddBus:
            m_buses[command.slot % MaxBuses] = command.bus;
            break;
        case Op::RemoveBus:
            m_buses[command.slot % MaxBuses] = nullptr;
            break;
        case Op::Reverb:
            m_reverb.set(command.reverb);
            break;
        case Op::Flush:
            break;
    }
}

// Sets the gains a voice should reach in this chunk and how loud it is, for the choice of the voices that are mixed.
void Mixer::prepare(Voice& voice) {
    const VoiceParams& params = voice.data.params;
    float gain = voice.volume;
    std::array<float, MaxChannels> level = params.frontOnly ? m_frontGain : m_flatGain;
    float doppler = 1.0f;
    if (params.spatial) {
        const Vec3 offset = subtract(voice.place, m_listener);
        const float distance = std::sqrt(dot(offset, offset));
        float attenuation = Engine::distanceGain(voice.minDistance, voice.maxDistance, distance, m_config.rolloffScale);
        float side = 0.0f;
        float front = 1.0f;
        if (distance > 1e-4f) {
            const Vec3 direction { offset.x / distance, offset.y / distance, offset.z / distance };
            side = std::clamp(dot(direction, m_right), -1.0f, 1.0f);
            front = dot(direction, m_forward);
            doppler = std::clamp(1.0f + dot(m_velocity, direction) / SpeedOfSound, 0.5f, 2.0f);
            if (dot(params.coneDirection, params.coneDirection) > 0.0f && params.coneInsideAngle < 360.0f) {
                // Angle between the way the source points and the way to the listener.
                const float cosine = std::clamp(-dot(params.coneDirection, direction), -1.0f, 1.0f);
                // The cone angles are measured the way the game's data was tuned: in a straight line with the cosine,
                // 0 in front of the source, 180 at its side, 360 behind it.
                const float angle = (1.0f - cosine) * 180.0f;
                if (angle > params.coneOutsideAngle) {
                    attenuation *= params.coneOutsideVolume;
                } else if (angle > params.coneInsideAngle) {
                    const float t = (angle - params.coneInsideAngle) / std::max(params.coneOutsideAngle - params.coneInsideAngle, 1e-3f);
                    attenuation *= 1.0f + (params.coneOutsideVolume - 1.0f) * t;
                }
            }
        }
        std::array<float, MaxChannels> placed {};
        place(side, front, placed);
        const float blend = voice.blend;
        for (uint32_t c = 0; c < m_channels; c++) {
            level[c] = level[c] + (placed[c] - level[c]) * blend;
        }
        gain *= 1.0f + (attenuation - 1.0f) * blend;
    }
    // A value that is not a number must not reach the mix: such a voice is silent and keeps its own pace.
    bool finite = std::isfinite(gain);
    for (uint32_t c = 0; c < m_channels; c++) {
        finite = finite && std::isfinite(level[c]);
    }
    if (!finite) {
        gain = 0.0f;
        level.fill(0.0f);
    }
    voice.loudness = gain;
    gain *= voice.limitGain;
    voice.audibility = gain;
    for (uint32_t c = 0; c < m_channels; c++) {
        voice.targets[c] = gain * level[c];
    }
    voice.targetSend = params.reverb && m_reverb.enabled() ? gain : 0.0f;
    const float rate = static_cast<float>(voice.data.sampleRate) / static_cast<float>(m_config.sampleRate);
    float step = rate * voice.pitch * doppler;
    if (!std::isfinite(step)) {
        step = std::isfinite(rate) ? rate : 1.0f;
    }
    voice.step = std::clamp(step, 1.0f / 64.0f, MaxStep);
}

void Mixer::render(Voice& voice, uint16_t slot, bool audible, uint32_t frameCount) {
    const StartData& data = voice.data;
    const uint32_t channels = data.channels;
    const uint64_t step = static_cast<uint64_t>(static_cast<double>(voice.step) * static_cast<double>(One));
    const uint64_t span = voice.fraction + step * frameCount;
    const uint64_t advance = span >> 32;
    const uint32_t need = static_cast<uint32_t>(advance) + 2;

    bool finished = false;
    uint32_t available = 0;
    if (data.stream) {
        // In this order: what the decoder adds between the two reads must not be taken for the end.
        finished = data.stream->finished();
        available = data.stream->available();
        if (available < need && !finished) {
            // Nothing is taken: the voice waits for its data and is not heard yet. Its first block still starts at
            // full level, and a stop before it is silent.
            if (data.stream->primed()) {
                streamUnderruns.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
    }

    std::array<float, MaxChannels> targets {};
    float targetSend = 0.0f;
    if (audible && voice.state != State::Stopping) {
        targets = voice.targets;
        targetSend = voice.targetSend;
    }
    if (voice.fresh) {
        voice.gains = targets;
        voice.send = targetSend;
        voice.fresh = false;
    }
    bool silent = voice.send == 0.0f && targetSend == 0.0f;
    for (uint32_t c = 0; c < m_channels; c++) {
        silent = silent && voice.gains[c] == 0.0f && targets[c] == 0.0f;
    }

    const int16_t* source = nullptr;
    bool ended = false;
    if (data.stream) {
        Stream& stream = *data.stream;
        const uint32_t have = std::min(available, need);
        if (!silent) {
            stream.peek(m_scratch.data(), have);
            std::fill(m_scratch.begin() + static_cast<ptrdiff_t>(have * channels), m_scratch.begin() + static_cast<ptrdiff_t>(need * channels), int16_t { 0 });
            source = m_scratch.data();
        }
        const uint32_t taken = static_cast<uint32_t>(std::min<uint64_t>(advance, available));
        stream.consume(taken);
        voice.consumed += taken;
        ended = finished && available <= advance;
        uint64_t frame = data.startFrame + voice.consumed;
        if (data.params.looping && data.loopEnd > data.loopStart && frame >= data.loopEnd) {
            frame = data.loopStart + (frame - data.loopStart) % (data.loopEnd - data.loopStart);
        }
        shared[slot].frame.store(frame, std::memory_order_relaxed);
    } else {
        const bool looping = data.params.looping && data.loopEnd > data.loopStart;
        const uint64_t end = looping ? data.loopEnd : data.frames;
        if (!silent) {
            if (voice.position + need <= end) {
                source = data.samples + voice.position * channels;
            } else {
                uint64_t frame = voice.position;
                for (uint32_t i = 0; i < need; i++) {
                    if (frame >= end) {
                        if (looping) {
                            frame = data.loopStart;
                        } else {
                            std::fill(m_scratch.begin() + static_cast<ptrdiff_t>(i * channels), m_scratch.begin() + static_cast<ptrdiff_t>(need * channels), int16_t { 0 });
                            break;
                        }
                    }
                    for (uint32_t c = 0; c < channels; c++) {
                        m_scratch[i * channels + c] = data.samples[frame * channels + c];
                    }
                    frame++;
                }
                source = m_scratch.data();
            }
        }
        voice.position += advance;
        if (looping) {
            if (voice.position >= end) {
                voice.position = data.loopStart + (voice.position - data.loopStart) % (end - data.loopStart);
            }
        } else if (voice.position >= end) {
            ended = true;
        }
        shared[slot].frame.store(voice.position, std::memory_order_relaxed);
    }

    if (!silent && source) {
        Bus* bus = voice.bus && m_buses[voice.bus % MaxBuses] ? m_buses[voice.bus % MaxBuses] : &m_main;
        bus->touched = true;
        float* out = bus->buffer.data();
        float* send = m_reverbInput.data();
        const float scale = 1.0f / 32768.0f;
        const float inverse = 1.0f / static_cast<float>(frameCount);
        float left = voice.gains[0] * scale;
        float right = voice.gains[1] * scale;
        float sendGain = voice.send * scale;
        const float leftStep = (targets[0] - voice.gains[0]) * scale * inverse;
        const float rightStep = (targets[1] - voice.gains[1]) * scale * inverse;
        const float sendStep = (targetSend - voice.send) * scale * inverse;
        // The place between two frames, from the 31 high bits below the frame: a signed conversion is the fast one.
        const float fractionScale = 1.0f / 2147483648.0f;
        const auto fractionOf = [fractionScale](uint64_t at) { return static_cast<float>(static_cast<int32_t>(static_cast<uint32_t>(at) >> 1)) * fractionScale; };
        uint64_t cursor = voice.fraction;
        const bool withSend = voice.send != 0.0f || targetSend != 0.0f;
        if (m_channels != 2) {
            // Any number of speakers: the block is read once, then added to each speaker that takes some of it. A
            // sound of two channels without a place keeps its sides; with a place it is one point.
            float* both = m_source[0].data();
            float* leftSource = m_source[1].data();
            float* rightSource = m_source[2].data();
            const bool keepSides = channels == 2 && !data.params.spatial;
            if (channels == 1) {
                for (uint32_t i = 0; i < frameCount; i++) {
                    const uint32_t index = static_cast<uint32_t>(cursor >> 32);
                    const float a = static_cast<float>(source[index]);
                    both[i] = a + (static_cast<float>(source[index + 1]) - a) * fractionOf(cursor);
                    cursor += step;
                }
            } else {
                for (uint32_t i = 0; i < frameCount; i++) {
                    const uint32_t index = static_cast<uint32_t>(cursor >> 32) * 2;
                    const float t = fractionOf(cursor);
                    const float a = static_cast<float>(source[index]);
                    const float b = static_cast<float>(source[index + 1]);
                    const float l = a + (static_cast<float>(source[index + 2]) - a) * t;
                    const float r = b + (static_cast<float>(source[index + 3]) - b) * t;
                    both[i] = l * 0.5f + r * 0.5f;
                    leftSource[i] = l;
                    rightSource[i] = r;
                    cursor += step;
                }
            }
            for (uint32_t c = 0; c < m_channels; c++) {
                if (voice.gains[c] == 0.0f && targets[c] == 0.0f) {
                    continue;
                }
                const float* from = !keepSides || m_feed[c] == Feed::Both ? both : m_feed[c] == Feed::Left ? leftSource : rightSource;
                float gain = voice.gains[c] * scale;
                const float gainStep = (targets[c] - voice.gains[c]) * scale * inverse;
                float* to = out + c;
                for (uint32_t i = 0; i < frameCount; i++) {
                    to[static_cast<size_t>(i) * m_channels] += from[i] * gain;
                    gain += gainStep;
                }
            }
        } else if (channels == 1) {
            for (uint32_t i = 0; i < frameCount; i++) {
                const uint32_t index = static_cast<uint32_t>(cursor >> 32);
                const float a = static_cast<float>(source[index]);
                const float value = a + (static_cast<float>(source[index + 1]) - a) * fractionOf(cursor);
                out[i * 2] += value * left;
                out[i * 2 + 1] += value * right;
                left += leftStep;
                right += rightStep;
                cursor += step;
            }
        } else {
            // A sound with a place is one point: its two channels are added.
            const float cross = data.params.spatial ? 0.5f : 0.0f;
            const float straight = 1.0f - cross;
            for (uint32_t i = 0; i < frameCount; i++) {
                const uint32_t index = static_cast<uint32_t>(cursor >> 32) * 2;
                const float t = fractionOf(cursor);
                const float a = static_cast<float>(source[index]);
                const float b = static_cast<float>(source[index + 1]);
                const float l = a + (static_cast<float>(source[index + 2]) - a) * t;
                const float r = b + (static_cast<float>(source[index + 3]) - b) * t;
                out[i * 2] += (l * straight + r * cross) * left;
                out[i * 2 + 1] += (r * straight + l * cross) * right;
                left += leftStep;
                right += rightStep;
                cursor += step;
            }
        }
        if (withSend) {
            cursor = voice.fraction;
            for (uint32_t i = 0; i < frameCount; i++) {
                const uint32_t index = static_cast<uint32_t>(cursor >> 32) * channels;
                send[i] += static_cast<float>(source[index] + source[index + channels - 1]) * 0.5f * sendGain;
                sendGain += sendStep;
                cursor += step;
            }
        }
    }
    shared[slot].mixed.store(true, std::memory_order_relaxed);
    voice.fraction = span & (One - 1);
    voice.gains = targets;
    voice.send = targetSend;
    if (voice.limitGain != voice.limitTarget) {
        const float change = voice.limitStep * static_cast<float>(frameCount);
        voice.limitGain = voice.limitGain < voice.limitTarget ? std::min(voice.limitGain + change, voice.limitTarget) : std::max(voice.limitGain - change, voice.limitTarget);
    }
    if (voice.state == State::Stopping) {
        voice.state = State::Done;
    } else if (ended) {
        voice.ended = true;
        voice.state = State::Done;
    }
}

void Mixer::chunk(float* out, uint32_t frameCount) {
    const uint32_t sampleCount = frameCount * m_channels;
    std::fill_n(m_main.buffer.begin(), sampleCount, 0.0f);
    std::fill_n(m_reverbInput.begin(), frameCount, 0.0f);
    for (Bus* bus : m_buses) {
        if (bus) {
            std::fill_n(bus->buffer.begin(), sampleCount, 0.0f);
            bus->touched = false;
            bus->voices.store(0, std::memory_order_relaxed);
        }
    }

    uint32_t playing = 0;
    for (uint16_t slot = 0; slot < MaxVoices; slot++) {
        Voice& voice = m_voices[slot];
        if (voice.state == State::Done) {
            // A voice leaves only when the game can be told; until then it waits, silent.
            if (voice.ended && !voice.endReported) {
                voice.endReported = report(MixerEvent::Kind::Ended, slot);
            }
            if ((!voice.ended || voice.endReported) && report(MixerEvent::Kind::Freed, slot)) {
                voice.state = State::Free;
            }
            continue;
        }
        if (voice.state == State::Free) {
            continue;
        }
        if (voice.bus && m_buses[voice.bus % MaxBuses]) {
            m_buses[voice.bus % MaxBuses]->voices.fetch_add(1, std::memory_order_relaxed);
        }
        prepare(voice);
        shared[slot].loudness.store(voice.loudness, std::memory_order_relaxed);
        if (voice.state == State::Paused) {
            continue;
        }
        m_order[playing++] = slot;
    }

    const uint32_t limit = m_config.audibleVoices;
    if (playing > limit) {
        std::nth_element(m_order.begin(), m_order.begin() + limit, m_order.begin() + playing, [this](uint16_t a, uint16_t b) {
            const Voice& va = m_voices[a];
            const Voice& vb = m_voices[b];
            if (va.priority != vb.priority) {
                return va.priority < vb.priority;
            }
            if (va.audibility != vb.audibility) {
                return va.audibility > vb.audibility;
            }
            return a < b;
        });
    }
    for (uint32_t i = 0; i < playing; i++) {
        const uint16_t slot = m_order[i];
        const bool audible = i < limit;
        shared[slot].audible.store(audible, std::memory_order_relaxed);
        shared[slot].audibility.store(m_voices[slot].audibility, std::memory_order_relaxed);
        render(m_voices[slot], slot, audible, frameCount);
    }
    audibleCount.store(std::min(playing, limit), std::memory_order_relaxed);

    for (Bus* bus : m_buses) {
        if (!bus) {
            continue;
        }
        uint32_t tail = 0;
        bool anyEffect = false;
        for (const std::atomic<Effect*>& slot : bus->effects) {
            if (Effect* effect = slot.load(std::memory_order_acquire); effect && effect->active.load(std::memory_order_relaxed)) {
                anyEffect = true;
                tail = std::max(tail, effect->tailFrames());
            }
        }
        if (bus->touched) {
            bus->tail = tail;
        } else if (bus->tail == 0 || !anyEffect) {
            bus->tail = 0;
            continue;
        } else {
            bus->tail -= std::min(bus->tail, frameCount);
        }
        // The effect added last comes first.
        for (auto slot = bus->effects.rbegin(); slot != bus->effects.rend(); ++slot) {
            Effect* effect = slot->load(std::memory_order_acquire);
            if (effect && effect->active.load(std::memory_order_relaxed) && !effect->bypass.load(std::memory_order_relaxed)) {
                effect->process(bus->buffer.data(), frameCount);
            }
        }
        const float volume = bus->volume.load(std::memory_order_relaxed);
        for (uint32_t i = 0; i < sampleCount; i++) {
            m_main.buffer[i] += bus->buffer[i] * volume;
        }
    }

    if (m_channels == 2) {
        m_reverb.process(m_reverbInput.data(), m_main.buffer.data(), frameCount);
    } else if (m_reverb.enabled()) {
        // The reverb gives a left and a right: each goes to the speakers of its side.
        std::fill_n(m_wet.begin(), frameCount * 2, 0.0f);
        m_reverb.process(m_reverbInput.data(), m_wet.data(), frameCount);
        for (uint32_t c = 0; c < m_channels; c++) {
            const float gain = m_wetGain[c];
            if (gain == 0.0f) {
                continue;
            }
            float* to = m_main.buffer.data() + c;
            if (m_feed[c] == Feed::Both) {
                for (uint32_t i = 0; i < frameCount; i++) {
                    to[static_cast<size_t>(i) * m_channels] += (m_wet[i * 2] + m_wet[i * 2 + 1]) * gain;
                }
            } else {
                const float* from = m_wet.data() + (m_feed[c] == Feed::Left ? 0 : 1);
                for (uint32_t i = 0; i < frameCount; i++) {
                    to[static_cast<size_t>(i) * m_channels] += from[i * 2] * gain;
                }
            }
        }
    }
    if (!m_reverb.healthy()) {
        // Its lines feed themselves: one bad value would stay for ever. What it added to this chunk goes with it.
        m_reverb.clear();
        for (uint32_t i = 0; i < sampleCount; i++) {
            if (!std::isfinite(m_main.buffer[i])) {
                m_main.buffer[i] = 0.0f;
            }
        }
    }

    // Limiter: the gain falls at once when a frame would pass full scale and comes back in about a fifth of a second.
    const float release = 1.0f / (0.2f * static_cast<float>(m_config.sampleRate));
    uint32_t clipped = 0;
    // One gain for every channel, so that the picture of the sound does not move.
    for (uint32_t i = 0; i < frameCount; i++) {
        const float* frame = m_main.buffer.data() + static_cast<size_t>(i) * m_channels;
        float loudest = std::abs(frame[0]);
        for (uint32_t c = 1; c < m_channels; c++) {
            loudest = std::max(loudest, std::abs(frame[c]));
        }
        const float peak = loudest * m_limiterGain;
        if (peak > 0.98f) {
            m_limiterGain *= 0.98f / peak;
            clipped++;
        } else if (m_limiterGain < 1.0f) {
            m_limiterGain = std::min(1.0f, m_limiterGain + release);
        }
        for (uint32_t c = 0; c < m_channels; c++) {
            out[static_cast<size_t>(i) * m_channels + c] = frame[c] * m_limiterGain;
        }
    }
    if (clipped) {
        clippedFrames.fetch_add(clipped, std::memory_order_relaxed);
    }
    framesMixed.fetch_add(frameCount, std::memory_order_relaxed);
    chunks.fetch_add(1, std::memory_order_release);
}

void Mixer::drain() {
    Command command;
    while (m_commands.pop(command)) {
        apply(command);
    }
}

void Mixer::mix(float* out, uint32_t frameCount) {
    const auto start = std::chrono::steady_clock::now();
    while (frameCount > 0) {
        Command command;
        while (m_commands.pop(command)) {
            apply(command);
        }
        const uint32_t count = std::min(frameCount, ChunkFrames);
        chunk(out, count);
        out += static_cast<size_t>(count) * m_channels;
        frameCount -= count;
    }
    mixNanoseconds.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()), std::memory_order_relaxed);
}

}
