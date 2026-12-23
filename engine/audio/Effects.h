#ifndef ENGINE_AUDIO_EFFECTS_H
#define ENGINE_AUDIO_EFFECTS_H

// Effects of a bus and the reverb. Each object gets all its memory when it is made, on the game's thread; process()
// runs on the mixing thread and only reads parameters through atomics.

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>
#include "engine/audio/Audio.h"

namespace audio {

class Effect {
    public:
    static constexpr int ParameterCount = 8;

    virtual ~Effect() = default;
    // Interleaved frames of the channels the effect was made for, in place. Every channel gets the same treatment.
    virtual void process(float* frames, uint32_t frameCount) = 0;
    // Frames of sound that may still come out after the input stops.
    virtual uint32_t tailFrames() const { return 0; }

    void setParameter(int index, float value) {
        if (index >= 0 && index < ParameterCount) {
            m_parameters[static_cast<size_t>(index)].store(value, std::memory_order_relaxed);
        }
    }

    std::atomic<bool> bypass { false };
    std::atomic<bool> active { true };

    protected:
    explicit Effect(uint32_t channels) : m_channels(channels) {}
    float parameter(int index) const { return m_parameters[static_cast<size_t>(index)].load(std::memory_order_relaxed); }

    uint32_t m_channels;

    std::array<std::atomic<float>, ParameterCount> m_parameters {};
};

std::unique_ptr<Effect> makeEffect(EffectKind kind, uint32_t sampleRate, uint32_t channels);

class Reverb {
    public:
    explicit Reverb(uint32_t sampleRate);

    // Mixing thread. set() computes a few coefficients and touches no memory outside the object.
    void set(const ReverbProperties& properties);
    bool enabled() const { return m_enabled; }
    // Adds the wet signal of a mono input to interleaved stereo frames.
    void process(const float* input, float* stereoOut, uint32_t frameCount);
    // False when the last process() gave a value that is not a number; clear() then empties the lines.
    bool healthy() const { return m_healthy; }
    void clear();

    private:
    static constexpr int LineCount = 8;
    static constexpr int TapCount = 6;

    struct Line {
        std::vector<float> buffer;
        uint32_t length = 1;
        uint32_t index = 0;
        float gain = 0.0f;
        float damping = 0.0f;
        float state = 0.0f;
    };

    struct AllPass {
        std::vector<float> buffer;
        uint32_t length = 1;
        uint32_t index = 0;
    };

    uint32_t m_sampleRate;
    bool m_enabled = false;
    bool m_healthy = true;
    std::vector<float> m_predelay;
    uint32_t m_predelayIndex = 0;
    std::array<uint32_t, TapCount> m_tapDelay {};
    std::array<float, TapCount> m_tapGain {};
    uint32_t m_lateDelay = 1;
    std::array<Line, LineCount> m_lines;
    std::array<AllPass, 2> m_diffusers;
    float m_roomGain = 0.0f;
    float m_lateGain = 0.0f;
    float m_hfGain = 1.0f;
    float m_hfCoefficient = 0.0f;
    float m_hfState = 0.0f;
    float m_diffusion = 0.6f;
};

}

#endif
