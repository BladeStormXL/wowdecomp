#include "engine/audio/Internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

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

Mixer::Mixer(const Config& config) : m_config(config), m_reverbInput(ChunkFrames, 0.0f), m_scratch((static_cast<size_t>(MaxStep) * ChunkFrames + 4) * 2, 0), m_reverb(config.sampleRate) {
    m_main.buffer.assign(ChunkFrames * 2, 0.0f);
    m_config.audibleVoices = std::clamp(m_config.audibleVoices, 1u, MaxVoices);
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
                voice.left = voice.right = voice.send = 0.0f;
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
            }
            break;
        case Op::SwapStream:
            if (voice.state != State::Free) {
                voice.data.stream = command.stream;
                voice.data.startFrame = command.extra;
                voice.consumed = 0;
                voice.fraction = 0;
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
    float left = m_config.twoDimensionalGain;
    float right = m_config.twoDimensionalGain;
    float doppler = 1.0f;
    if (params.spatial) {
        const Vec3 offset = subtract(voice.place, m_listener);
        const float distance = std::sqrt(dot(offset, offset));
        float attenuation = Engine::distanceGain(voice.minDistance, voice.maxDistance, distance, m_config.rolloffScale);
        float side = 0.0f;
        if (distance > 1e-4f) {
            const Vec3 direction { offset.x / distance, offset.y / distance, offset.z / distance };
            side = std::clamp(dot(direction, m_right), -1.0f, 1.0f);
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
        // Equal power between the two sides.
        const float angle = (side + 1.0f) * (std::numbers::pi_v<float> * 0.25f);
        const float blend = voice.blend;
        left = left + (std::cos(angle) - left) * blend;
        right = right + (std::sin(angle) - right) * blend;
        gain *= 1.0f + (attenuation - 1.0f) * blend;
    }
    // A value that is not a number must not reach the mix: such a voice is silent and keeps its own pace.
    if (!std::isfinite(gain) || !std::isfinite(left) || !std::isfinite(right)) {
        gain = 0.0f;
        left = 0.0f;
        right = 0.0f;
    }
    voice.loudness = gain;
    gain *= voice.limitGain;
    voice.audibility = gain;
    voice.targetLeft = gain * left;
    voice.targetRight = gain * right;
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

    float targetLeft = audible ? voice.targetLeft : 0.0f;
    float targetRight = audible ? voice.targetRight : 0.0f;
    float targetSend = audible ? voice.targetSend : 0.0f;
    if (voice.state == State::Stopping) {
        targetLeft = targetRight = targetSend = 0.0f;
    }
    if (voice.fresh) {
        voice.left = targetLeft;
        voice.right = targetRight;
        voice.send = targetSend;
        voice.fresh = false;
    }
    const bool silent = voice.left == 0.0f && voice.right == 0.0f && voice.send == 0.0f && targetLeft == 0.0f && targetRight == 0.0f && targetSend == 0.0f;

    const int16_t* source = nullptr;
    bool ended = false;
    if (data.stream) {
        Stream& stream = *data.stream;
        // In this order: what the decoder adds between the two reads must not be taken for the end.
        const bool finished = stream.finished();
        const uint32_t available = stream.available();
        if (available < need && !finished) {
            // Nothing is taken: the voice waits for its data.
            if (stream.primed()) {
                streamUnderruns.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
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
        float left = voice.left * scale;
        float right = voice.right * scale;
        float sendGain = voice.send * scale;
        const float leftStep = (targetLeft - voice.left) * scale * inverse;
        const float rightStep = (targetRight - voice.right) * scale * inverse;
        const float sendStep = (targetSend - voice.send) * scale * inverse;
        // The place between two frames, from the 31 high bits below the frame: a signed conversion is the fast one.
        const float fractionScale = 1.0f / 2147483648.0f;
        const auto fractionOf = [fractionScale](uint64_t at) { return static_cast<float>(static_cast<int32_t>(static_cast<uint32_t>(at) >> 1)) * fractionScale; };
        uint64_t cursor = voice.fraction;
        const bool withSend = voice.send != 0.0f || targetSend != 0.0f;
        if (channels == 1) {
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
    voice.left = targetLeft;
    voice.right = targetRight;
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
    std::fill_n(m_main.buffer.begin(), frameCount * 2, 0.0f);
    std::fill_n(m_reverbInput.begin(), frameCount, 0.0f);
    for (Bus* bus : m_buses) {
        if (bus) {
            std::fill_n(bus->buffer.begin(), frameCount * 2, 0.0f);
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
        for (uint32_t i = 0; i < frameCount * 2; i++) {
            m_main.buffer[i] += bus->buffer[i] * volume;
        }
    }

    m_reverb.process(m_reverbInput.data(), m_main.buffer.data(), frameCount);
    if (!m_reverb.healthy()) {
        // Its lines feed themselves: one bad value would stay for ever. What it added to this chunk goes with it.
        m_reverb.clear();
        for (uint32_t i = 0; i < frameCount * 2; i++) {
            if (!std::isfinite(m_main.buffer[i])) {
                m_main.buffer[i] = 0.0f;
            }
        }
    }

    // Limiter: the gain falls at once when a frame would pass full scale and comes back in about a fifth of a second.
    const float release = 1.0f / (0.2f * static_cast<float>(m_config.sampleRate));
    uint32_t clipped = 0;
    for (uint32_t i = 0; i < frameCount; i++) {
        const float l = m_main.buffer[i * 2];
        const float r = m_main.buffer[i * 2 + 1];
        const float peak = std::max(std::abs(l), std::abs(r)) * m_limiterGain;
        if (peak > 0.98f) {
            m_limiterGain *= 0.98f / peak;
            clipped++;
        } else if (m_limiterGain < 1.0f) {
            m_limiterGain = std::min(1.0f, m_limiterGain + release);
        }
        out[i * 2] = l * m_limiterGain;
        out[i * 2 + 1] = r * m_limiterGain;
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
        out += count * 2;
        frameCount -= count;
    }
    mixNanoseconds.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()), std::memory_order_relaxed);
}

}
