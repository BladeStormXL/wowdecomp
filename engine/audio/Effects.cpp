#include "engine/audio/Effects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {

namespace {

constexpr float Pi = std::numbers::pi_v<float>;

float levelToGain(int32_t hundredthsOfDecibel) {
    return std::pow(10.0f, static_cast<float>(hundredthsOfDecibel) / 2000.0f);
}

// Low pass or high pass with a resonance, the same on every channel.
class Filter final : public Effect {
    public:
    Filter(bool highPass, uint32_t sampleRate, uint32_t channels) : Effect(channels), m_highPass(highPass), m_sampleRate(static_cast<float>(sampleRate)) {
        setParameter(param::FilterCutoff, 5000.0f);
        setParameter(param::FilterResonance, 1.0f);
    }

    void process(float* frames, uint32_t frameCount) override {
        const float cutoff = std::clamp(parameter(param::FilterCutoff), 10.0f, m_sampleRate * 0.45f);
        const float resonance = std::clamp(parameter(param::FilterResonance), 0.5f, 10.0f);
        if (cutoff != m_cutoff || resonance != m_resonance) {
            m_cutoff = cutoff;
            m_resonance = resonance;
            const float w = 2.0f * Pi * cutoff / m_sampleRate;
            const float cosW = std::cos(w);
            const float alpha = std::sin(w) / (2.0f * resonance);
            const float a0 = 1.0f + alpha;
            if (m_highPass) {
                m_b0 = (1.0f + cosW) * 0.5f / a0;
                m_b1 = -(1.0f + cosW) / a0;
            } else {
                m_b0 = (1.0f - cosW) * 0.5f / a0;
                m_b1 = (1.0f - cosW) / a0;
            }
            m_b2 = m_b0;
            m_a1 = -2.0f * cosW / a0;
            m_a2 = (1.0f - alpha) / a0;
        }
        for (uint32_t channel = 0; channel < m_channels; channel++) {
            float z1 = m_z1[channel];
            float z2 = m_z2[channel];
            for (uint32_t i = 0; i < frameCount; i++) {
                const float x = frames[i * m_channels + channel];
                const float y = m_b0 * x + z1;
                z1 = m_b1 * x - m_a1 * y + z2;
                z2 = m_b2 * x - m_a2 * y;
                frames[i * m_channels + channel] = y;
            }
            // A state that falls to a denormal number would slow every later block.
            m_z1[channel] = std::abs(z1) < 1e-20f ? 0.0f : z1;
            m_z2[channel] = std::abs(z2) < 1e-20f ? 0.0f : z2;
        }
    }

    private:
    bool m_highPass;
    float m_sampleRate;
    float m_cutoff = 0.0f;
    float m_resonance = 0.0f;
    float m_b0 = 1.0f, m_b1 = 0.0f, m_b2 = 0.0f, m_a1 = 0.0f, m_a2 = 0.0f;
    std::array<float, MaxChannels> m_z1 {};
    std::array<float, MaxChannels> m_z2 {};
};

class Echo final : public Effect {
    public:
    Echo(uint32_t sampleRate, uint32_t channels) : Effect(channels), m_sampleRate(sampleRate), m_buffer(static_cast<size_t>(sampleRate) * 5 * channels, 0.0f) {
        setParameter(param::EchoDelay, 500.0f);
        setParameter(param::EchoDecayRatio, 0.5f);
        setParameter(param::EchoDryMix, 1.0f);
        setParameter(param::EchoWetMix, 1.0f);
    }

    uint32_t tailFrames() const override { return m_sampleRate * 5; }

    void process(float* frames, uint32_t frameCount) override {
        const uint32_t capacity = static_cast<uint32_t>(m_buffer.size() / m_channels);
        const float delayMs = std::clamp(parameter(param::EchoDelay), 10.0f, 5000.0f);
        const uint32_t delay = std::clamp(static_cast<uint32_t>(delayMs * 0.001f * static_cast<float>(m_sampleRate)), 1u, capacity - 1);
        const float decay = std::clamp(parameter(param::EchoDecayRatio), 0.0f, 0.99f);
        const float dry = parameter(param::EchoDryMix);
        const float wet = parameter(param::EchoWetMix);
        for (uint32_t i = 0; i < frameCount; i++) {
            const uint32_t read = (m_index + capacity - delay) % capacity;
            for (uint32_t channel = 0; channel < m_channels; channel++) {
                const float x = frames[i * m_channels + channel];
                const float delayed = m_buffer[read * m_channels + channel];
                m_buffer[m_index * m_channels + channel] = x + delayed * decay;
                frames[i * m_channels + channel] = x * dry + delayed * wet;
            }
            m_index = (m_index + 1) % capacity;
        }
    }

    private:
    uint32_t m_sampleRate;
    std::vector<float> m_buffer;
    uint32_t m_index = 0;
};

class Chorus final : public Effect {
    public:
    Chorus(uint32_t sampleRate, uint32_t channels) : Effect(channels), m_sampleRate(static_cast<float>(sampleRate)), m_buffer(static_cast<size_t>(sampleRate) / 4 * channels, 0.0f) {
        setParameter(param::ChorusDryMix, 0.5f);
        setParameter(param::ChorusWetMix1, 0.5f);
        setParameter(param::ChorusWetMix2, 0.5f);
        setParameter(param::ChorusWetMix3, 0.5f);
        setParameter(param::ChorusDelay, 40.0f);
        setParameter(param::ChorusRate, 0.8f);
        setParameter(param::ChorusDepth, 0.03f);
        setParameter(param::ChorusFeedback, 0.0f);
    }

    uint32_t tailFrames() const override { return static_cast<uint32_t>(m_sampleRate); }

    void process(float* frames, uint32_t frameCount) override {
        const uint32_t capacity = static_cast<uint32_t>(m_buffer.size() / m_channels);
        const float dry = parameter(param::ChorusDryMix);
        const std::array<float, 3> wet { parameter(param::ChorusWetMix1), parameter(param::ChorusWetMix2), parameter(param::ChorusWetMix3) };
        const float delay = std::clamp(parameter(param::ChorusDelay), 0.1f, 100.0f) * 0.001f * m_sampleRate;
        const float rate = std::clamp(parameter(param::ChorusRate), 0.0f, 20.0f);
        const float depth = std::clamp(parameter(param::ChorusDepth), 0.0f, 1.0f);
        const float feedback = std::clamp(parameter(param::ChorusFeedback), 0.0f, 0.95f);
        const float phaseStep = rate / m_sampleRate;
        for (uint32_t i = 0; i < frameCount; i++) {
            std::array<float, MaxChannels> sum {};
            for (size_t tap = 0; tap < 3; tap++) {
                const float lfo = std::sin(2.0f * Pi * (m_phase + static_cast<float>(tap) / 3.0f));
                const float offset = std::clamp(delay * (1.0f + depth * lfo), 1.0f, static_cast<float>(capacity - 2));
                const float position = static_cast<float>(m_index) - offset;
                const float wrapped = position < 0.0f ? position + static_cast<float>(capacity) : position;
                const uint32_t i0 = static_cast<uint32_t>(wrapped) % capacity;
                const uint32_t i1 = (i0 + 1) % capacity;
                const float fraction = wrapped - std::floor(wrapped);
                for (uint32_t channel = 0; channel < m_channels; channel++) {
                    const float a = m_buffer[i0 * m_channels + channel];
                    const float b = m_buffer[i1 * m_channels + channel];
                    sum[channel] += (a + (b - a) * fraction) * wet[tap];
                }
            }
            for (uint32_t channel = 0; channel < m_channels; channel++) {
                const float x = frames[i * m_channels + channel];
                m_buffer[m_index * m_channels + channel] = x + sum[channel] * feedback;
                frames[i * m_channels + channel] = x * dry + sum[channel];
            }
            m_index = (m_index + 1) % capacity;
            m_phase += phaseStep;
            if (m_phase >= 1.0f) {
                m_phase -= 1.0f;
            }
        }
    }

    private:
    float m_sampleRate;
    std::vector<float> m_buffer;
    uint32_t m_index = 0;
    float m_phase = 0.0f;
};

// Two readers move along a short delay line at the wanted speed and cross-fade into each other.
class PitchShift final : public Effect {
    public:
    PitchShift(uint32_t sampleRate, uint32_t channels) : Effect(channels), m_window(static_cast<float>(sampleRate) * 0.04f), m_buffer(static_cast<size_t>(Capacity) * channels, 0.0f) {
        setParameter(param::PitchShiftPitch, 1.0f);
        setParameter(param::PitchShiftWindow, 1024.0f);
    }

    uint32_t tailFrames() const override { return Capacity; }

    void process(float* frames, uint32_t frameCount) override {
        const float pitch = std::clamp(parameter(param::PitchShiftPitch), 0.5f, 2.0f);
        const float phaseStep = (1.0f - pitch) / m_window;
        for (uint32_t i = 0; i < frameCount; i++) {
            for (uint32_t channel = 0; channel < m_channels; channel++) {
                m_buffer[m_index * m_channels + channel] = frames[i * m_channels + channel];
            }
            std::array<float, MaxChannels> out {};
            for (int reader = 0; reader < 2; reader++) {
                float phase = m_phase + (reader ? 0.5f : 0.0f);
                if (phase >= 1.0f) {
                    phase -= 1.0f;
                }
                const float weight = 0.5f - 0.5f * std::cos(2.0f * Pi * phase);
                float position = static_cast<float>(m_index) - phase * m_window - 1.0f;
                if (position < 0.0f) {
                    position += static_cast<float>(Capacity);
                }
                const uint32_t i0 = static_cast<uint32_t>(position) % Capacity;
                const uint32_t i1 = (i0 + 1) % Capacity;
                const float fraction = position - std::floor(position);
                for (uint32_t channel = 0; channel < m_channels; channel++) {
                    const float a = m_buffer[i0 * m_channels + channel];
                    const float b = m_buffer[i1 * m_channels + channel];
                    out[channel] += (a + (b - a) * fraction) * weight;
                }
            }
            for (uint32_t channel = 0; channel < m_channels; channel++) {
                frames[i * m_channels + channel] = out[channel];
            }
            m_index = (m_index + 1) % Capacity;
            m_phase += phaseStep;
            if (m_phase >= 1.0f) {
                m_phase -= 1.0f;
            } else if (m_phase < 0.0f) {
                m_phase += 1.0f;
            }
        }
    }

    private:
    static constexpr uint32_t Capacity = 8192;

    float m_window;
    std::vector<float> m_buffer;
    uint32_t m_index = 0;
    float m_phase = 0.0f;
};

}

std::unique_ptr<Effect> makeEffect(EffectKind kind, uint32_t sampleRate, uint32_t channels) {
    channels = std::clamp(channels, 1u, MaxChannels);
    switch (kind) {
        case EffectKind::PitchShift:
            return std::make_unique<PitchShift>(sampleRate, channels);
        case EffectKind::HighPass:
            return std::make_unique<Filter>(true, sampleRate, channels);
        case EffectKind::LowPass:
            return std::make_unique<Filter>(false, sampleRate, channels);
        case EffectKind::Chorus:
            return std::make_unique<Chorus>(sampleRate, channels);
        case EffectKind::Echo:
            return std::make_unique<Echo>(sampleRate, channels);
    }
    return nullptr;
}

// A feedback delay network of eight lines after a tapped delay for the first reflections. The lengths of the lines
// are fixed, in milliseconds, and share no factor, so the echoes do not line up.
Reverb::Reverb(uint32_t sampleRate) : m_sampleRate(sampleRate), m_predelay(static_cast<size_t>(sampleRate) / 2, 0.0f) {
    static constexpr std::array<float, LineCount> lineMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
    for (size_t i = 0; i < m_lines.size(); i++) {
        // Room for the largest room size.
        m_lines[i].buffer.assign(static_cast<size_t>(lineMs[i] * 0.001f * static_cast<float>(sampleRate) * 2.5f) + 8, 0.0f);
    }
    static constexpr std::array<float, 2> diffuserMs { 5.1f, 12.7f };
    for (size_t i = 0; i < m_diffusers.size(); i++) {
        m_diffusers[i].length = static_cast<uint32_t>(diffuserMs[i] * 0.001f * static_cast<float>(sampleRate));
        m_diffusers[i].buffer.assign(m_diffusers[i].length + 1, 0.0f);
    }
}

void Reverb::set(const ReverbProperties& properties) {
    const bool enable = !properties.off();
    m_enabled = enable;
    if (!enable) {
        m_roomGain = 0.0f;
        return;
    }
    static constexpr std::array<float, LineCount> lineMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
    const float rate = static_cast<float>(m_sampleRate);
    // A larger room spaces the echoes out; the decay time stays the one asked.
    const float size = std::clamp(std::sqrt(std::max(properties.environmentSize, 1.0f) / 7.5f), 0.6f, 2.5f);
    const float decay = std::clamp(properties.decayTime, 0.1f, 20.0f);
    const float hfRatio = std::clamp(properties.decayHFRatio, 0.1f, 1.0f);
    const float hfReference = std::clamp(properties.hfReference, 1000.0f, rate * 0.45f);
    for (size_t i = 0; i < m_lines.size(); i++) {
        Line& line = m_lines[i];
        const uint32_t length = std::clamp(static_cast<uint32_t>(lineMs[i] * 0.001f * rate * size), 8u, static_cast<uint32_t>(line.buffer.size() - 1));
        if (length != line.length) {
            line.length = length;
            line.index = 0;
        }
        const float seconds = static_cast<float>(length) / rate;
        // The gain a pass through the line must have for the level to fall by 60 dB in the decay time.
        line.gain = std::pow(10.0f, -3.0f * seconds / decay);
        const float gainHF = std::pow(10.0f, -3.0f * seconds / (decay * hfRatio));
        // One-pole low pass in the loop whose gain at the reference frequency gives the shorter decay up there.
        const float ratio = gainHF / line.gain;
        if (ratio >= 0.999f) {
            line.damping = 0.0f;
        } else {
            const float cosW = std::cos(2.0f * Pi * hfReference / rate);
            const float r2 = ratio * ratio;
            // Solve |(1 - d) / (1 - d z^-1)|^2 = r2 at the reference frequency for d.
            const float a = 1.0f - r2;
            const float b = 2.0f * (r2 * cosW - 1.0f);
            const float disc = std::max(b * b - 4.0f * a * a, 0.0f);
            line.damping = std::clamp((-b - std::sqrt(disc)) / (2.0f * a), 0.0f, 0.98f);
        }
    }
    const float reflectionsDelay = std::clamp(properties.reflectionsDelay, 0.0f, 0.3f);
    const float reverbDelay = std::clamp(properties.reverbDelay, 0.0f, 0.1f);
    static constexpr std::array<float, TapCount> tapMs { 0.0f, 4.3f, 9.7f, 13.9f, 19.1f, 26.3f };
    static constexpr std::array<float, TapCount> tapLevel { 1.0f, 0.82f, 0.71f, 0.62f, 0.52f, 0.43f };
    const uint32_t capacity = static_cast<uint32_t>(m_predelay.size());
    const float reflections = levelToGain(properties.reflections);
    for (size_t i = 0; i < m_tapDelay.size(); i++) {
        m_tapDelay[i] = std::clamp(static_cast<uint32_t>((reflectionsDelay + tapMs[i] * 0.001f * size) * rate), 1u, capacity - 1);
        m_tapGain[i] = reflections * tapLevel[i];
    }
    m_lateDelay = std::clamp(static_cast<uint32_t>((reflectionsDelay + reverbDelay) * rate), 1u, capacity - 1);
    m_roomGain = levelToGain(properties.room);
    // The network gives more energy the longer it rings; the level asked is the one at the start of the tail.
    m_lateGain = levelToGain(properties.reverb) * 0.35f;
    m_hfGain = std::clamp(levelToGain(properties.roomHF), 0.0f, 1.0f);
    m_hfCoefficient = std::exp(-2.0f * Pi * hfReference / rate);
    m_diffusion = 0.3f + 0.4f * std::clamp(properties.diffusion * 0.01f * properties.environmentDiffusion, 0.0f, 1.0f);
}

void Reverb::process(const float* input, float* stereoOut, uint32_t frameCount) {
    if (!m_enabled) {
        return;
    }
    const uint32_t capacity = static_cast<uint32_t>(m_predelay.size());
    float check = 0.0f;
    for (uint32_t i = 0; i < frameCount; i++) {
        // High frequencies of the input are brought down to their level.
        const float x = input[i];
        m_hfState = x + (m_hfState - x) * m_hfCoefficient;
        const float shaped = (m_hfState + (x - m_hfState) * m_hfGain) * m_roomGain;
        m_predelay[m_predelayIndex] = shaped;

        float earlyLeft = 0.0f;
        float earlyRight = 0.0f;
        for (size_t tap = 0; tap < m_tapDelay.size(); tap++) {
            const float value = m_predelay[(m_predelayIndex + capacity - m_tapDelay[tap]) % capacity] * m_tapGain[tap];
            if (tap % 2 == 0) {
                earlyLeft += value;
                earlyRight += value * 0.4f;
            } else {
                earlyRight += value;
                earlyLeft += value * 0.4f;
            }
        }

        float late = m_predelay[(m_predelayIndex + capacity - m_lateDelay) % capacity];
        m_predelayIndex = (m_predelayIndex + 1) % capacity;
        for (AllPass& diffuser : m_diffusers) {
            const float delayed = diffuser.buffer[diffuser.index];
            const float in = late + delayed * m_diffusion;
            diffuser.buffer[diffuser.index] = in;
            late = delayed - in * m_diffusion;
            diffuser.index = (diffuser.index + 1) % diffuser.length;
        }

        std::array<float, LineCount> out;
        float sum = 0.0f;
        for (size_t line = 0; line < m_lines.size(); line++) {
            Line& l = m_lines[line];
            const float value = l.buffer[l.index];
            l.state = value + (l.state - value) * l.damping;
            out[line] = l.state * l.gain;
            sum += out[line];
        }
        // Each line gets what all the lines gave, turned so that no energy is added.
        const float mixed = sum * (2.0f / LineCount);
        float left = 0.0f;
        float right = 0.0f;
        for (size_t line = 0; line < m_lines.size(); line++) {
            Line& l = m_lines[line];
            float value = out[line] - mixed + late;
            if (std::abs(value) < 1e-20f) {
                value = 0.0f;
            }
            l.buffer[l.index] = value;
            l.index = (l.index + 1) % l.length;
            if (line % 2 == 0) {
                left += out[line];
            } else {
                right += out[line];
            }
        }
        stereoOut[i * 2] += earlyLeft + left * m_lateGain;
        stereoOut[i * 2 + 1] += earlyRight + right * m_lateGain;
        check += left + right + earlyLeft + earlyRight;
    }
    // One test for the block: a value that is not a number spreads to every line and stays in the sum.
    m_healthy = std::isfinite(check);
}

void Reverb::clear() {
    std::fill(m_predelay.begin(), m_predelay.end(), 0.0f);
    for (Line& line : m_lines) {
        std::fill(line.buffer.begin(), line.buffer.end(), 0.0f);
        line.state = 0.0f;
    }
    for (AllPass& diffuser : m_diffusers) {
        std::fill(diffuser.buffer.begin(), diffuser.buffer.end(), 0.0f);
    }
    m_hfState = 0.0f;
    m_healthy = true;
}

}
