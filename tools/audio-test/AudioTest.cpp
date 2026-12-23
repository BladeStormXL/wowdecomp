// Tests of the sound engine. Everything is mixed by render() or goes to a stand-in device that drops the frames: no
// device of the computer is opened and nothing is heard.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <string>
#include <thread>
#include <vector>
#include "engine/audio/Audio.h"
#include "engine/audio/Effects.h"

#if defined(_WIN32)
#include <windows.h>
// Words of the system's headers that are plain names here.
#undef near
#undef far
#endif

namespace {

int s_failures = 0;
int s_checks = 0;

void check(bool ok, const char* what, double got = 0.0, double wanted = 0.0) {
    s_checks++;
    if (!ok) {
        s_failures++;
        std::printf("FAIL  %s (got %g, wanted %g)\n", what, got, wanted);
    } else {
        std::printf("ok    %s (%g)\n", what, got);
    }
}

void put32(std::vector<std::byte>& bytes, uint32_t value) {
    for (int i = 0; i < 4; i++) {
        bytes.push_back(static_cast<std::byte>((value >> (i * 8)) & 0xFF));
    }
}

void put16(std::vector<std::byte>& bytes, uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value & 0xFF));
    bytes.push_back(static_cast<std::byte>(value >> 8));
}

void putText(std::vector<std::byte>& bytes, const char* text) {
    for (int i = 0; i < 4; i++) {
        bytes.push_back(static_cast<std::byte>(text[i]));
    }
}

// A 16-bit WAV file in memory, with a loop in a sampler chunk when loopEnd is not 0.
std::vector<std::byte> makeWav(const std::vector<int16_t>& samples, uint32_t channels, uint32_t rate, uint32_t loopStart = 0, uint32_t loopEnd = 0) {
    std::vector<std::byte> bytes;
    const uint32_t dataBytes = static_cast<uint32_t>(samples.size() * 2);
    putText(bytes, "RIFF");
    put32(bytes, 36 + dataBytes + (loopEnd ? 68 : 0));
    putText(bytes, "WAVE");
    putText(bytes, "fmt ");
    put32(bytes, 16);
    put16(bytes, 1);
    put16(bytes, static_cast<uint16_t>(channels));
    put32(bytes, rate);
    put32(bytes, rate * channels * 2);
    put16(bytes, static_cast<uint16_t>(channels * 2));
    put16(bytes, 16);
    if (loopEnd) {
        putText(bytes, "smpl");
        put32(bytes, 60);
        for (int i = 0; i < 7; i++) {
            put32(bytes, 0);
        }
        put32(bytes, 1);
        put32(bytes, 0);
        put32(bytes, 0);
        put32(bytes, 0);
        put32(bytes, loopStart);
        put32(bytes, loopEnd - 1);
        put32(bytes, 0);
        put32(bytes, 0);
    }
    putText(bytes, "data");
    put32(bytes, dataBytes);
    for (int16_t sample : samples) {
        put16(bytes, static_cast<uint16_t>(sample));
    }
    return bytes;
}

std::vector<int16_t> sine(uint32_t frames, uint32_t rate, double hertz, double amplitude) {
    std::vector<int16_t> samples(frames);
    for (uint32_t i = 0; i < frames; i++) {
        samples[i] = static_cast<int16_t>(std::sin(2.0 * std::numbers::pi * hertz * i / rate) * amplitude * 32767.0);
    }
    return samples;
}

std::unique_ptr<audio::Engine> makeEngine(uint32_t audible = 32, uint32_t channels = 2) {
    audio::Config config;
    config.output = audio::OutputKind::Manual;
    config.audibleVoices = audible;
    config.channels = channels;
    return audio::Engine::create(config);
}

audio::SoundId load(audio::Engine& engine, std::vector<std::byte> bytes, audio::LoadKind kind = audio::LoadKind::Decoded) {
    const audio::SoundId sound = engine.loadSound(std::move(bytes), kind, "test.wav");
    engine.waitForSound(sound);
    return sound;
}

std::vector<float> render(audio::Engine& engine, uint32_t frames) {
    std::vector<float> out(static_cast<size_t>(frames) * 2);
    engine.render(out);
    engine.update();
    return out;
}

double rms(const std::vector<float>& frames, int channel, size_t from, size_t to) {
    double sum = 0.0;
    for (size_t i = from; i < to; i++) {
        const double v = frames[i * 2 + static_cast<size_t>(channel)];
        sum += v * v;
    }
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(to - from, 1)));
}

double peak(const std::vector<float>& frames) {
    double value = 0.0;
    for (float v : frames) {
        value = std::max(value, static_cast<double>(std::abs(v)));
    }
    return value;
}

// The largest change from one frame to the next, of the left channel.
double largestJump(const std::vector<float>& frames) {
    double value = 0.0;
    for (size_t i = 2; i < frames.size(); i += 2) {
        value = std::max(value, static_cast<double>(std::abs(frames[i] - frames[i - 2])));
    }
    return value;
}

bool near(double a, double b, double tolerance) {
    return std::abs(a - b) <= tolerance;
}

void testOneShot() {
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.5), 1, 48000));
    check(engine->soundState(sound) == audio::SoundState::Ready, "wav loads");
    check(engine->soundInfo(sound).frames == 48000, "wav length in frames", static_cast<double>(engine->soundInfo(sound).frames), 48000);
    const audio::VoiceId voice = engine->createVoice(sound, {});
    engine->setPaused(voice, false);
    std::vector<float> out = render(*engine, 48000);
    check(near(rms(out, 0, 0, 48000), 0.5 * 0.6 / std::sqrt(2.0), 0.002), "level of a voice without a place: 0.6 of the file", rms(out, 0, 0, 48000), 0.5 * 0.6 / std::sqrt(2.0));
    check(near(rms(out, 0, 0, 48000), rms(out, 1, 0, 48000), 1e-6), "left equals right");
    out = render(*engine, 4800);
    check(peak(out) == 0.0, "silence after the end", peak(out), 0.0);
    bool ended = false;
    for (const audio::Event& event : engine->events()) {
        ended = ended || (event.kind == audio::EventKind::VoiceEnded && event.voice == voice);
    }
    check(ended, "end event");
    check(!engine->status(voice).playing, "voice gone after its end");
}

void testLoopPoints() {
    auto engine = makeEngine();
    // 1000 frames of a ramp; the loop is frames 200 to 700.
    std::vector<int16_t> samples(1000);
    for (size_t i = 0; i < samples.size(); i++) {
        samples[i] = static_cast<int16_t>(i * 20);
    }
    for (audio::LoadKind kind : { audio::LoadKind::Decoded, audio::LoadKind::Streamed }) {
        const char* name = kind == audio::LoadKind::Decoded ? "decoded" : "streamed";
        const audio::SoundId sound = load(*engine, makeWav(samples, 1, 48000, 200, 700), kind);
        const audio::SoundInfo info = engine->soundInfo(sound);
        check(info.loopStart == 200 && info.loopEnd == 700, name, static_cast<double>(info.loopEnd), 700);
        audio::VoiceParams params;
        params.looping = true;
        const audio::VoiceId voice = engine->createVoice(sound, params);
        engine->setPaused(voice, false);
        const std::vector<float> out = render(*engine, 3000);
        // Frame n of the output is frame n of the file up to 699, then 200 + (n - 200) mod 500.
        size_t wrong = 0;
        for (size_t n = 0; n < 3000; n++) {
            const size_t frame = n < 700 ? n : 200 + (n - 200) % 500;
            const float wanted = static_cast<float>(frame * 20) / 32768.0f * 0.6f;
            if (std::abs(out[n * 2] - wanted) > 1e-5f) {
                wrong++;
            }
        }
        check(wrong == 0, "loop points exact, frames wrong", static_cast<double>(wrong), 0);
        engine->seek(voice, 650);
        const std::vector<float> after = render(*engine, 100);
        const float wantedFirst = 650.0f * 20.0f / 32768.0f * 0.6f;
        const float wantedWrapped = (200.0f + 10.0f) * 20.0f / 32768.0f * 0.6f;
        check(near(after[0], wantedFirst, 1e-5) && near(after[60 * 2], wantedWrapped, 1e-5), "seek is exact and keeps the loop", after[0], wantedFirst);
        engine->stop(voice);
        render(*engine, 512);
        engine->releaseSound(sound);
    }
}

void testPlace() {
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.5), 1, 48000));
    engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
    audio::VoiceParams params;
    params.spatial = true;
    params.looping = true;
    params.minDistance = 2.0f;
    params.maxDistance = 60.0f;
    params.position = { 0, 1, 0 }; // to the left: right is forward x up = -y
    const audio::VoiceId voice = engine->createVoice(sound, params);
    engine->setPaused(voice, false);
    std::vector<float> out = render(*engine, 4800);
    check(rms(out, 0, 0, 4800) > 0.3 && rms(out, 1, 0, 4800) < 0.001, "a source on the left is heard on the left", rms(out, 0, 0, 4800));
    engine->setPosition(voice, { 0, -1, 0 });
    render(*engine, 4800);
    out = render(*engine, 4800);
    check(rms(out, 1, 0, 4800) > 0.3 && rms(out, 0, 0, 4800) < 0.001, "a source on the right is heard on the right", rms(out, 1, 0, 4800));
    const double full = 0.5 / std::sqrt(2.0) * std::cos(std::numbers::pi / 4.0);
    for (float distance : { 1.0f, 2.0f, 10.0f, 30.0f, 57.0f, 60.0f }) {
        engine->setPosition(voice, { distance, 0, 0 });
        render(*engine, 4800);
        out = render(*engine, 4800);
        const double wanted = full * audio::Engine::distanceGain(2.0f, 60.0f, distance, 4.0f);
        check(near(rms(out, 0, 0, 4800), wanted, 0.0005), "level at a distance follows the curve", rms(out, 0, 0, 4800), wanted);
    }
    check(near(audio::Engine::distanceGain(2.0f, 60.0f, 10.0f, 4.0f), 2.0 / 34.0, 1e-6), "curve at 10 with 2 and 60", audio::Engine::distanceGain(2.0f, 60.0f, 10.0f, 4.0f), 2.0 / 34.0);
}

// A cone of 90 and 180 degrees that is silent outside: the level against the angle between the way the source points
// and the way to the listener.
void testCone() {
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.5), 1, 48000));
    engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
    const double full = 0.5 / std::sqrt(2.0) * std::cos(std::numbers::pi / 4.0);
    struct Case {
        double degrees;
        double wanted;
    };
    for (const Case& c : { Case { 0.0, 1.0 }, Case { 60.0, 1.0 }, Case { 75.0, 0.518 }, Case { 90.0, 0.0 }, Case { 120.0, 0.0 }, Case { 180.0, 0.0 } }) {
        audio::VoiceParams params;
        params.spatial = true;
        params.looping = true;
        params.minDistance = 10.0f;
        params.maxDistance = 100.0f;
        params.position = { 5, 0, 0 };
        params.coneInsideAngle = 90.0f;
        params.coneOutsideAngle = 180.0f;
        params.coneOutsideVolume = 0.0f;
        // Not of length one: callers give vectors of any length.
        const double radians = c.degrees * std::numbers::pi / 180.0;
        params.coneDirection = { static_cast<float>(-7.0 * std::cos(radians)), static_cast<float>(7.0 * std::sin(radians)), 0.0f };
        const audio::VoiceId voice = engine->createVoice(sound, params);
        engine->setPaused(voice, false);
        const std::vector<float> out = render(*engine, 4800);
        char text[96];
        std::snprintf(text, sizeof(text), "cone of 90 and 180: level at %.0f degrees", c.degrees);
        check(near(rms(out, 0, 0, 4800) / full, c.wanted, 0.002), text, rms(out, 0, 0, 4800) / full, c.wanted);
        engine->stop(voice);
        render(*engine, 1024);
    }
}

bool allFinite(const std::vector<float>& frames) {
    return std::all_of(frames.begin(), frames.end(), [](float v) { return std::isfinite(v); });
}

// Values that are not numbers are refused where they come in, and one that got in does not stay.
void testNotFinite() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.5), 1, 48000));
    engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
    audio::ReverbProperties room;
    room.environment = 0;
    room.room = -1000;
    room.roomHF = -100;
    room.decayTime = 1.49f;
    engine->setReverb(room);
    audio::VoiceParams params;
    params.spatial = true;
    params.looping = true;
    params.minDistance = 10.0f;
    params.maxDistance = 100.0f;
    params.position = { 5, 0, 0 };
    audio::VoiceParams bad = params;
    bad.position = { nan, 0, 0 };
    check(engine->createVoice(sound, bad) == 0, "a voice at a place that is not a number does not start");
    bad = params;
    bad.pitch = inf;
    check(engine->createVoice(sound, bad) == 0, "nor one with an infinite pitch");
    const audio::VoiceId voice = engine->createVoice(sound, params);
    engine->setPaused(voice, false);
    // The room takes a few seconds to fill.
    render(*engine, 192000);
    const std::vector<float> before = render(*engine, 9600);
    engine->setPosition(voice, { nan, 0, 0 });
    engine->setPosition(voice, { 0, inf, 0 });
    engine->setPitch(voice, nan);
    engine->setVolume(voice, inf);
    engine->setDistances(voice, nan, 100.0f);
    engine->setSpatialBlend(voice, nan);
    engine->setListener({ nan, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
    engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { inf, 0, 0 });
    audio::ReverbProperties badRoom = room;
    badRoom.decayTime = nan;
    engine->setReverb(badRoom);
    std::vector<float> out = render(*engine, 9600);
    out = render(*engine, 9600);
    check(allFinite(out) && near(rms(out, 0, 4800, 9600), rms(before, 0, 4800, 9600), 0.01), "values that are not numbers change nothing", rms(out, 0, 4800, 9600), rms(before, 0, 4800, 9600));
    // Numbers so large that their difference is not one.
    engine->setPosition(voice, { 3e38f, 3e38f, 0 });
    engine->setListener({ -3e38f, -3e38f, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 3e38f, 0, 0 });
    out = render(*engine, 9600);
    out = render(*engine, 96000);
    check(allFinite(out) && engine->status(voice).playing, "a place too far to measure gives silence, not a fault", peak(out));
    engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
    engine->setPosition(voice, { 5, 0, 0 });
    render(*engine, 192000);
    out = render(*engine, 9600);
    check(allFinite(out) && near(rms(out, 0, 4800, 9600), rms(before, 0, 4800, 9600), 0.01), "and the voice is heard again when it comes back", rms(out, 0, 4800, 9600), rms(before, 0, 4800, 9600));

    // The reverb alone, given a bad value from inside.
    audio::Reverb reverb(48000);
    reverb.set(room);
    std::vector<float> input(256, 0.25f);
    std::vector<float> wet(512, 0.0f);
    reverb.process(input.data(), wet.data(), 256);
    check(reverb.healthy(), "the reverb is sound with numbers");
    input[10] = nan;
    for (int i = 0; i < 40; i++) {
        reverb.process(input.data(), wet.data(), 256);
    }
    check(!reverb.healthy(), "it sees a value that is not a number");
    reverb.clear();
    input[10] = 0.25f;
    std::fill(wet.begin(), wet.end(), 0.0f);
    for (int i = 0; i < 40; i++) {
        reverb.process(input.data(), wet.data(), 256);
    }
    check(reverb.healthy() && allFinite(wet) && peak(wet) > 0.0, "and gives numbers again once cleared", peak(wet));
}

void testNoClick() {
    auto engine = makeEngine();
    // A slow full-scale sine: from one frame to the next it changes by 0.6 * 2 pi 100 / 48000 = 0.0079 at most.
    const audio::SoundId sound = load(*engine, makeWav(sine(96000, 48000, 100.0, 1.0), 1, 48000));
    audio::VoiceParams params;
    params.looping = true;
    const audio::VoiceId voice = engine->createVoice(sound, params);
    engine->setPaused(voice, false);
    std::vector<float> all = render(*engine, 4800);
    engine->setVolume(voice, 0.1f);
    std::vector<float> part = render(*engine, 4800);
    all.insert(all.end(), part.begin(), part.end());
    engine->setVolume(voice, 1.0f);
    part = render(*engine, 4800);
    all.insert(all.end(), part.begin(), part.end());
    engine->stop(voice);
    part = render(*engine, 4800);
    all.insert(all.end(), part.begin(), part.end());
    check(largestJump(all) < 0.02, "no jump when the volume changes or the voice stops", largestJump(all), 0.02);
    check(peak(part) > 0.0 && rms(part, 0, 600, 4800) == 0.0, "a stopped voice fades in a few milliseconds", rms(part, 0, 600, 4800), 0.0);
}

void testLimiter() {
    auto engine = makeEngine(64);
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 300.0, 1.0), 1, 48000));
    audio::VoiceParams params;
    params.looping = true;
    for (int i = 0; i < 40; i++) {
        engine->setPaused(engine->createVoice(sound, params), false);
    }
    const std::vector<float> out = render(*engine, 48000);
    check(peak(out) <= 1.0, "forty full-scale voices do not pass full scale", peak(out), 1.0);
    check(engine->stats().clippedFrames > 0, "the limiter says that it worked", static_cast<double>(engine->stats().clippedFrames));
}

void testPitch() {
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.5), 1, 48000));
    audio::VoiceParams params;
    params.pitch = 2.0f;
    const audio::VoiceId voice = engine->createVoice(sound, params);
    engine->setPaused(voice, false);
    const std::vector<float> out = render(*engine, 48000);
    check(rms(out, 0, 23000, 23900) > 0.1 && rms(out, 0, 24300, 48000) == 0.0, "at twice the pitch a second lasts half a second", rms(out, 0, 24300, 48000), 0.0);
    // 22050 Hz file in a 48000 Hz mix keeps its length.
    const audio::SoundId slow = load(*engine, makeWav(sine(22050, 22050, 440.0, 0.5), 1, 22050));
    const audio::VoiceId second = engine->createVoice(slow, {});
    engine->setPaused(second, false);
    const std::vector<float> other = render(*engine, 60000);
    check(rms(other, 0, 47000, 47900) > 0.1 && rms(other, 0, 48300, 60000) == 0.0, "a 22050 Hz file lasts its own time", rms(other, 0, 48300, 60000), 0.0);
}

void testVoiceChoice() {
    auto engine = makeEngine(4);
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.25), 1, 48000));
    audio::VoiceParams params;
    params.looping = true;
    std::vector<audio::VoiceId> voices;
    for (int i = 0; i < 10; i++) {
        params.priority = i < 2 ? 10 : 128;
        params.volume = i < 2 ? 0.1f : 0.2f + 0.05f * static_cast<float>(i);
        voices.push_back(engine->createVoice(sound, params));
        engine->setPaused(voices.back(), false);
    }
    render(*engine, 2400);
    int audible = 0;
    for (audio::VoiceId voice : voices) {
        audible += engine->status(voice).audible ? 1 : 0;
    }
    check(audible == 4, "four voices are mixed out of ten", audible, 4);
    check(engine->status(voices[0]).audible && engine->status(voices[1]).audible, "the important ones first, though quiet");
    check(engine->status(voices[9]).audible && engine->status(voices[8]).audible && !engine->status(voices[2]).audible, "then the loudest");
    check(engine->status(voices[2]).playing && engine->status(voices[2]).frame > 0, "a voice that is not mixed still advances", static_cast<double>(engine->status(voices[2]).frame));
}

void testLimits() {
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(sine(48000, 48000, 440.0, 0.25), 1, 48000));
    const audio::LimitId fail = engine->createLimit(3);
    engine->setLimitBehavior(fail, audio::LimitBehavior::Fail, 0.0f);
    audio::VoiceParams params;
    params.looping = true;
    params.limit = fail;
    int started = 0;
    for (int i = 0; i < 5; i++) {
        const audio::VoiceId voice = engine->createVoice(sound, params);
        started += voice ? 1 : 0;
        engine->setPaused(voice, false);
    }
    check(started == 3, "a limit of three that refuses lets three start", started, 3);

    const audio::LimitId steal = engine->createLimit(3);
    params.limit = steal;
    std::vector<audio::VoiceId> voices;
    for (int i = 0; i < 4; i++) {
        params.volume = i == 1 ? 0.1f : 0.8f;
        voices.push_back(engine->createVoice(sound, params));
        engine->setPaused(voices.back(), false);
        render(*engine, 512);
    }
    check(voices[3] != 0 && !engine->status(voices[1]).playing && engine->status(voices[0]).playing, "a limit that steals stops the quietest");

    const audio::LimitId mute = engine->createLimit(1);
    engine->setLimitBehavior(mute, audio::LimitBehavior::Mute, 0.1f);
    params.limit = mute;
    params.volume = 1.0f;
    const audio::VoiceId first = engine->createVoice(sound, params);
    engine->setPaused(first, false);
    const audio::VoiceId second = engine->createVoice(sound, params);
    engine->setPaused(second, false);
    engine->update();
    render(*engine, 9600);
    check(engine->status(second).playing && engine->status(second).audibility == 0.0f, "a limit that mutes keeps the second voice silent", engine->status(second).audibility, 0.0);
    engine->stop(first);
    render(*engine, 512);
    render(*engine, 9600);
    check(near(engine->status(second).audibility, 1.0, 1e-3), "and lets it up when the first stops", engine->status(second).audibility, 1.0);

    // The voice heard under a limit that mutes is the most important one, then the loudest; not the oldest.
    {
        auto ranked = makeEngine();
        const audio::SoundId tone = load(*ranked, makeWav(sine(48000, 48000, 440.0, 0.25), 1, 48000));
        ranked->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
        const audio::LimitId one = ranked->createLimit(1);
        ranked->setLimitBehavior(one, audio::LimitBehavior::Mute, 0.05f);
        audio::VoiceParams placed;
        placed.spatial = true;
        placed.looping = true;
        placed.limit = one;
        placed.minDistance = 2.0f;
        placed.maxDistance = 100.0f;
        placed.position = { 40, 0, 0 };
        const audio::VoiceId far = ranked->createVoice(tone, placed);
        ranked->setPaused(far, false);
        render(*ranked, 4800);
        placed.position = { 4, 0, 0 };
        const audio::VoiceId close = ranked->createVoice(tone, placed);
        ranked->setPaused(close, false);
        // The newcomer starts silent over the limit, then takes the place: one voice at most is heard at full gain.
        std::vector<float> out = render(*ranked, 256);
        const double nearLevel = 0.25 / std::sqrt(2.0) * std::cos(std::numbers::pi / 4.0) * audio::Engine::distanceGain(2.0f, 100.0f, 4.0f, 4.0f);
        check(peak(out) < nearLevel * 0.5, "a newcomer over a limit that mutes starts silent", peak(out), 0.0);
        render(*ranked, 9600);
        out = render(*ranked, 9600);
        check(ranked->status(far).audibility == 0.0f && ranked->status(close).audibility > 0.0f && near(rms(out, 0, 0, 9600), nearLevel, 0.0005), "then the nearer voice is the one heard, the older and farther one is silent", rms(out, 0, 0, 9600), nearLevel);
        ranked->setPosition(close, { 80, 0, 0 });
        render(*ranked, 9600);
        render(*ranked, 9600);
        check(ranked->status(far).audibility > 0.0f && ranked->status(close).audibility == 0.0f, "the two change places when the near one goes far", ranked->status(far).audibility);
        ranked->setPriority(close, 10);
        render(*ranked, 9600);
        render(*ranked, 9600);
        check(ranked->status(far).audibility == 0.0f && ranked->status(close).audibility > 0.0f, "and a more important voice is heard before a louder one", ranked->status(close).audibility);
        ranked->setLimit(close, 0);
        render(*ranked, 9600);
        render(*ranked, 9600);
        check(ranked->status(far).audibility > 0.0f && ranked->status(close).audibility > 0.0f, "a voice that leaves the limit frees its place and is heard", ranked->status(far).audibility);
    }

    // Every voice in use: a newcomer cannot start, so the limit must not stop a voice for it.
    auto full = makeEngine();
    const audio::SoundId loop = load(*full, makeWav(sine(48000, 48000, 440.0, 0.25), 1, 48000));
    const audio::LimitId one = full->createLimit(1);
    audio::VoiceParams limited;
    limited.looping = true;
    limited.limit = one;
    const audio::VoiceId kept = full->createVoice(loop, limited);
    full->setPaused(kept, false);
    audio::VoiceParams free;
    free.looping = true;
    free.volume = 0.001f;
    int filled = 1;
    while (full->createVoice(loop, free)) {
        filled++;
    }
    render(*full, 512);
    const audio::VoiceId refused = full->createVoice(loop, limited);
    render(*full, 512);
    check(refused == 0 && full->status(kept).playing, "with every voice in use a limit stops nothing for a voice that cannot start", filled, 512);
}

void testEffects() {
    auto engine = makeEngine();
    const audio::SoundId low = load(*engine, makeWav(sine(48000, 48000, 200.0, 0.5), 1, 48000));
    const audio::SoundId high = load(*engine, makeWav(sine(48000, 48000, 8000.0, 0.5), 1, 48000));
    const audio::BusId bus = engine->createBus();
    const audio::EffectId filter = engine->addEffect(bus, audio::EffectKind::LowPass);
    engine->setEffectParameter(filter, audio::param::FilterCutoff, 1000.0f);
    audio::VoiceParams params;
    params.looping = true;
    params.bus = bus;
    audio::VoiceId voice = engine->createVoice(low, params);
    engine->setPaused(voice, false);
    std::vector<float> out = render(*engine, 9600);
    const double lowLevel = rms(out, 0, 4800, 9600);
    engine->stop(voice);
    render(*engine, 512);
    voice = engine->createVoice(high, params);
    engine->setPaused(voice, false);
    out = render(*engine, 9600);
    const double highLevel = rms(out, 0, 4800, 9600);
    check(lowLevel > 0.19 && highLevel < 0.01, "a low pass at 1 kHz keeps 200 Hz and removes 8 kHz", highLevel, 0.0);
    check(engine->busVoiceCount(bus) == 1, "a bus counts its voices", engine->busVoiceCount(bus), 1);
    engine->setEffectBypass(filter, true);
    render(*engine, 2400);
    out = render(*engine, 9600);
    check(rms(out, 0, 4800, 9600) > 0.19, "a bypassed effect lets the sound through", rms(out, 0, 4800, 9600));
    engine->stop(voice);
    render(*engine, 512);

    // Echo: a click comes back after the delay at the wet level times the dry input.
    engine->removeEffect(filter);
    const audio::EffectId echo = engine->addEffect(bus, audio::EffectKind::Echo);
    engine->setEffectParameter(echo, audio::param::EchoDelay, 100.0f);
    engine->setEffectParameter(echo, audio::param::EchoDecayRatio, 0.5f);
    engine->setEffectParameter(echo, audio::param::EchoDryMix, 1.0f);
    engine->setEffectParameter(echo, audio::param::EchoWetMix, 0.5f);
    std::vector<int16_t> click(480, 0);
    std::fill(click.begin(), click.begin() + 48, int16_t { 16000 });
    const audio::SoundId clickSound = load(*engine, makeWav(click, 1, 48000));
    params.looping = false;
    voice = engine->createVoice(clickSound, params);
    engine->setPaused(voice, false);
    out = render(*engine, 14400);
    const double dry = rms(out, 0, 0, 48);
    const double firstEcho = rms(out, 0, 4800, 4848);
    const double secondEcho = rms(out, 0, 9600, 9648);
    check(near(firstEcho / dry, 0.5, 0.01) && near(secondEcho / dry, 0.25, 0.01), "echo of 100 ms: half, then a quarter", firstEcho / dry, 0.5);

    // Pitch shift: an octave down halves the frequency. Count the zero crossings.
    engine->removeEffect(echo);
    render(*engine, 1024);
    const audio::EffectId shift = engine->addEffect(bus, audio::EffectKind::PitchShift);
    engine->setEffectParameter(shift, audio::param::PitchShiftPitch, 0.5f);
    const audio::SoundId tone = load(*engine, makeWav(sine(48000, 48000, 1000.0, 0.5), 1, 48000));
    params.looping = true;
    voice = engine->createVoice(tone, params);
    engine->setPaused(voice, false);
    render(*engine, 9600);
    out = render(*engine, 48000);
    int crossings = 0;
    for (size_t i = 1; i < 48000; i++) {
        crossings += (out[i * 2] >= 0.0f) != (out[(i - 1) * 2] >= 0.0f) ? 1 : 0;
    }
    check(near(crossings / 2.0, 500.0, 40.0), "pitch shift of 0.5 turns 1000 Hz into about 500 Hz", crossings / 2.0, 500.0);
}

// Time for the tail of the reverb to fall by 60 dB, from the slope between -5 and -35 dB of the energy that is left.
double decayTime(const std::vector<float>& out, size_t from, uint32_t rate) {
    std::vector<double> left(out.size() / 2 + 1, 0.0);
    for (size_t i = out.size() / 2; i-- > from;) {
        const double v = (out[i * 2] + out[i * 2 + 1]) * 0.5;
        left[i] = left[i + 1] + v * v;
    }
    const double total = left[from];
    if (total <= 0.0) {
        return 0.0;
    }
    size_t at5 = from;
    size_t at35 = from;
    for (size_t i = from; i < out.size() / 2; i++) {
        const double decibel = 10.0 * std::log10(std::max(left[i] / total, 1e-30));
        if (decibel > -5.0) {
            at5 = i;
        }
        if (decibel > -35.0) {
            at35 = i;
        }
    }
    return static_cast<double>(at35 - at5) / rate * 2.0;
}

void testReverb() {
    struct Room {
        const char* name;
        audio::ReverbProperties properties;
    };
    auto room = [](int environment, float size, int level, int levelHF, float decay, float hfRatio, int reflections, float reflectionsDelay, int reverb, float reverbDelay) {
        audio::ReverbProperties p;
        p.environment = environment;
        p.environmentSize = size;
        p.room = level;
        p.roomHF = levelHF;
        p.decayTime = decay;
        p.decayHFRatio = hfRatio;
        p.reflections = reflections;
        p.reflectionsDelay = reflectionsDelay;
        p.reverb = reverb;
        p.reverbDelay = reverbDelay;
        return p;
    };
    const Room rooms[] = {
        { "generic", room(0, 7.5f, -1000, -100, 1.49f, 0.83f, -2602, 0.007f, 200, 0.011f) },
        { "bathroom", room(3, 1.4f, -1000, -1200, 1.49f, 0.54f, -370, 0.007f, 1030, 0.011f) },
        { "stone room", room(5, 11.6f, -1000, -300, 2.31f, 0.64f, -711, 0.012f, 83, 0.017f) },
        { "cave", room(8, 14.6f, -1000, 0, 2.91f, 1.30f, -602, 0.015f, -302, 0.022f) },
        { "concert hall", room(7, 19.6f, -1000, -500, 3.92f, 0.70f, -1230, 0.020f, -2, 0.029f) },
        { "hangar", room(10, 50.3f, -1000, -1000, 10.05f, 0.23f, -602, 0.020f, 198, 0.030f) },
        { "underwater", room(22, 1.8f, -1000, -4000, 1.49f, 0.10f, -449, 0.007f, 1700, 0.011f) },
    };
    std::vector<int16_t> click(480, 0);
    std::fill(click.begin(), click.begin() + 24, int16_t { 30000 });
    for (const Room& r : rooms) {
        auto engine = makeEngine();
        const audio::SoundId sound = load(*engine, makeWav(click, 1, 48000));
        engine->setReverb(r.properties);
        const audio::VoiceId voice = engine->createVoice(sound, {});
        engine->setPaused(voice, false);
        const uint32_t frames = static_cast<uint32_t>(48000.0f * (r.properties.decayTime * 1.6f + 1.0f));
        const std::vector<float> out = render(*engine, frames);
        const double measured = decayTime(out, 4800, 48000);
        // High frequencies die sooner, so a click's tail is a little shorter than the mid-frequency time asked.
        const double shortest = r.properties.decayTime * (r.properties.decayHFRatio < 0.5f ? 0.45 : 0.7);
        char text[128];
        std::snprintf(text, sizeof(text), "reverb %s: decay asked %.2f s, measured", r.name, static_cast<double>(r.properties.decayTime));
        check(measured > shortest && measured < r.properties.decayTime * 1.2, text, measured, r.properties.decayTime);
        check(peak(out) < 1.0, "reverb stays under full scale", peak(out));
    }
    auto engine = makeEngine();
    const audio::SoundId sound = load(*engine, makeWav(click, 1, 48000));
    engine->setReverb(audio::ReverbProperties {});
    const audio::VoiceId voice = engine->createVoice(sound, {});
    engine->setPaused(voice, false);
    const std::vector<float> out = render(*engine, 48000);
    check(rms(out, 0, 960, 48000) == 0.0, "no reverb, no tail", rms(out, 0, 960, 48000), 0.0);
}

void testStreamEqualsDecoded() {
    std::vector<int16_t> samples(200000);
    uint32_t seed = 7;
    for (int16_t& sample : samples) {
        seed = seed * 1664525u + 1013904223u;
        sample = static_cast<int16_t>(seed >> 18);
    }
    std::vector<std::vector<float>> results;
    for (audio::LoadKind kind : { audio::LoadKind::Decoded, audio::LoadKind::Streamed }) {
        auto engine = makeEngine();
        const audio::SoundId sound = load(*engine, makeWav(samples, 2, 44100), kind);
        audio::VoiceParams params;
        params.looping = true;
        params.pitch = 1.07f;
        const audio::VoiceId voice = engine->createVoice(sound, params);
        engine->setPaused(voice, false);
        results.push_back(render(*engine, 300000));
    }
    size_t different = 0;
    for (size_t i = 0; i < results[0].size(); i++) {
        different += results[0][i] != results[1][i] ? 1 : 0;
    }
    check(different == 0, "a streamed sound gives the frames of the decoded one, loop included; frames that differ", static_cast<double>(different), 0);
}

// A jump to the end of a streamed sound ends it, as for a decoded one; it must not play again from its start.
void testStreamSeek() {
    const std::vector<int16_t> samples = sine(48000, 48000, 440.0, 0.5);
    for (audio::LoadKind kind : { audio::LoadKind::Decoded, audio::LoadKind::Streamed }) {
        const char* name = kind == audio::LoadKind::Decoded ? "decoded" : "streamed";
        char text[128];
        for (uint64_t target : { uint64_t { 48000 }, uint64_t { 47999 }, uint64_t { 1000000 } }) {
            auto engine = makeEngine();
            const audio::SoundId sound = load(*engine, makeWav(samples, 1, 48000), kind);
            const audio::VoiceId voice = engine->createVoice(sound, {});
            engine->setPaused(voice, false);
            render(*engine, 4800);
            engine->seek(voice, target);
            render(*engine, 512);
            const std::vector<float> out = render(*engine, 9600);
            bool ended = !engine->status(voice).playing;
            std::snprintf(text, sizeof(text), "%s: a jump to frame %llu of 48000 ends the sound, level after it", name, static_cast<unsigned long long>(target));
            check(ended && rms(out, 0, 0, 9600) == 0.0, text, rms(out, 0, 0, 9600), 0.0);
        }
        auto engine = makeEngine();
        const audio::SoundId sound = load(*engine, makeWav(samples, 1, 48000), kind);
        const audio::VoiceId voice = engine->createVoice(sound, {});
        engine->setPaused(voice, false);
        render(*engine, 4800);
        engine->seek(voice, 24000);
        render(*engine, 4800);
        std::snprintf(text, sizeof(text), "%s: a jump to the middle goes on from there, frame", name);
        check(engine->status(voice).playing && engine->status(voice).frame == 28800, text, static_cast<double>(engine->status(voice).frame), 28800);
    }
}

// A file whose header promises far more sound than it holds must fail or load empty, not take the memory.
void testDamaged() {
    std::vector<std::byte> flac;
    for (int c : { 0x66, 0x4C, 0x61, 0x43, 0x80, 0x00, 0x00, 0x22, 0x10, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0xC4, 0x42, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }) {
        flac.push_back(static_cast<std::byte>(c));
    }
    flac.resize(flac.size() + 16, std::byte { 0 });
    for (audio::LoadKind kind : { audio::LoadKind::Decoded, audio::LoadKind::Streamed }) {
        auto engine = makeEngine();
        const audio::SoundId sound = engine->loadSound(flac, kind, "damaged.flac");
        engine->waitForSound(sound);
        const audio::VoiceId voice = engine->createVoice(sound, {});
        engine->setPaused(voice, false);
        const std::vector<float> out = render(*engine, 4800);
        check(peak(out) == 0.0 && !engine->status(voice).playing, kind == audio::LoadKind::Decoded ? "a FLAC file with a false length, decoded whole, plays nothing and ends" : "a FLAC file with a false length, streamed, plays nothing and ends", static_cast<double>(engine->soundInfo(sound).frames));
    }
    audio::DecodedSound decoded;
    check(!audio::decode(flac, "damaged.flac", decoded) || decoded.samples.empty(), "and decodes to nothing", static_cast<double>(decoded.samples.size()), 0);
    // Bytes that are no sound at all.
    std::vector<std::byte> noise(5000);
    uint32_t seed = 99;
    for (std::byte& b : noise) {
        seed = seed * 1664525u + 1013904223u;
        b = static_cast<std::byte>(seed >> 24);
    }
    for (const char* name : { "noise.wav", "noise.mp3", "noise.ogg", "noise.flac", "noise" }) {
        auto engine = makeEngine();
        const audio::SoundId sound = engine->loadSound(noise, audio::LoadKind::Decoded, name);
        engine->waitForSound(sound);
        const audio::VoiceId voice = engine->createVoice(sound, {});
        engine->setPaused(voice, false);
        const std::vector<float> out = render(*engine, 48000);
        check(allFinite(out) && peak(out) <= 1.0, "bytes that are no sound do no harm", peak(out));
    }
}

// Calls update() until the test is true or the time is over.
template <class Test>
bool waitFor(audio::Engine& engine, double seconds, Test test) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        engine.update();
        if (test()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

bool endsWithin(audio::Engine& engine, audio::SoundId sound, double seconds) {
    const audio::VoiceId voice = engine.createVoice(sound, {});
    engine.setPaused(voice, false);
    return voice && waitFor(engine, seconds, [&] {
        for (const audio::Event& event : engine.events()) {
            if (event.kind == audio::EventKind::VoiceEnded && event.voice == voice) {
                return true;
            }
        }
        return false;
    });
}

// A computer without an output device, then with one, then without again: the engine goes on, sounds end, and it
// tells when the list changes. The devices are stand-ins.
void testDevices() {
    audio::Engine::useStandInDevices(true, {});
    audio::Config config;
    config.output = audio::OutputKind::Device;
    const std::vector<std::byte> wav = makeWav(sine(4800, 48000, 440.0, 0.25), 1, 48000);
    {
        auto engine = audio::Engine::create(config);
        check(engine->deviceFailed() && engine->output() == audio::OutputKind::Null && audio::Engine::outputDevices().empty(), "no device: the engine runs on the null output and says so");
        const audio::SoundId sound = load(*engine, wav);
        check(endsWithin(*engine, sound, 2.0), "a sound still ends there");
        check(!engine->devicesChanged(), "nothing changed yet");
        audio::Engine::useStandInDevices(true, { "Speakers" });
        check(waitFor(*engine, 4.0, [&] { return engine->devicesChanged(); }), "a device that appears is told, though none was open");
    }
    {
        auto engine = audio::Engine::create(config);
        check(!engine->deviceFailed() && engine->output() == audio::OutputKind::Device && engine->deviceName() == "Speakers", "an engine made then opens it");
        const audio::SoundId sound = load(*engine, wav);
        check(endsWithin(*engine, sound, 2.0), "a sound ends on the device");
        waitFor(*engine, 0.5, [] { return false; });
        check(engine->stats().framesMixed > 12000 && engine->stats().starvedFrames < 4800, "the device is given frames; frames it lacked", static_cast<double>(engine->stats().starvedFrames), 0);
        engine->devicesChanged();
        audio::Engine::useStandInDevices(true, {});
        check(waitFor(*engine, 4.0, [&] { return engine->devicesChanged(); }), "a device that is lost is told");
        check(endsWithin(*engine, sound, 2.0), "a sound still ends on the lost device");
    }
    {
        auto engine = audio::Engine::create(config);
        check(engine->deviceFailed() && engine->output() == audio::OutputKind::Null, "an engine made then is on the null output");
        audio::Engine::useStandInDevices(true, { "Headphones", "Speakers" });
        check(waitFor(*engine, 4.0, [&] { return engine->devicesChanged(); }), "and tells when devices come back");
    }
    for (const char* asked : { "", "Speakers", "Gone" }) {
        config.deviceName = asked;
        auto engine = audio::Engine::create(config);
        const std::string wanted = std::string(asked) == "Speakers" ? "Speakers" : "Headphones";
        char text[96];
        std::snprintf(text, sizeof(text), "asked for \"%s\", the device is \"%s\"", asked, engine->deviceName().c_str());
        check(engine->deviceName() == wanted, text);
    }
    audio::Engine::useStandInDevices(false);
}

// Frames of any number of channels.
std::vector<float> renderAll(audio::Engine& engine, uint32_t frames) {
    std::vector<float> out(static_cast<size_t>(frames) * engine.channels());
    engine.render(out);
    engine.update();
    return out;
}

std::vector<double> levels(const std::vector<float>& out, uint32_t channels, size_t from, size_t to) {
    std::vector<double> sums(channels, 0.0);
    for (size_t i = from; i < to; i++) {
        for (uint32_t c = 0; c < channels; c++) {
            const double v = out[i * channels + c];
            sums[c] += v * v;
        }
    }
    for (double& sum : sums) {
        sum = std::sqrt(sum / static_cast<double>(std::max<size_t>(to - from, 1)));
    }
    return sums;
}

bool levelsAre(const std::vector<double>& got, const std::vector<double>& wanted, double tolerance) {
    if (got.size() != wanted.size()) {
        return false;
    }
    for (size_t c = 0; c < got.size(); c++) {
        if (!near(got[c], wanted[c], tolerance)) {
            return false;
        }
    }
    return true;
}

std::string text(const std::vector<double>& values) {
    std::string out;
    char number[32];
    for (double value : values) {
        std::snprintf(number, sizeof(number), "%s%.3f", out.empty() ? "" : " ", value);
        out += number;
    }
    return out;
}

void checkLevels(const std::vector<double>& got, const std::vector<double>& wanted, double tolerance, const std::string& what) {
    const std::string line = what + ": " + text(got) + " (wanted " + text(wanted) + ")";
    check(levelsAre(got, wanted, tolerance), line.c_str());
}

// One, two, four, six and eight output channels: where a sound goes, with and without a place.
void testChannels() {
    const double amplitude = 0.5;
    const double unit = amplitude / std::sqrt(2.0); // level of the file
    const double h = std::sqrt(0.5);
    const double c675 = std::cos(67.5 * std::numbers::pi / 180.0);
    const double s675 = std::sin(67.5 * std::numbers::pi / 180.0);
    struct Case {
        uint32_t channels;
        std::vector<double> flat;   // a sound without a place
        std::vector<double> ahead;  // a placed sound straight ahead
        std::vector<double> right;  // to the right
        std::vector<double> behind;
        std::vector<int> side;      // -1 a left speaker, 1 a right one, 0 neither
        std::vector<double> wet;    // share of the reverb
    };
    const Case cases[] = {
        { 1, { 0.6 }, { h }, { h }, { h }, { 0 }, { 1 } },
        { 2, { 0.6, 0.6 }, { h, h }, { 0, 1 }, { h, h }, { -1, 1 }, { 1, 1 } },
        { 4, { 0.6, 0.6, 0.2, 0.2 }, { h, h, 0, 0 }, { 0, c675, 0, s675 }, { 0, 0, h, h }, { -1, 1, -1, 1 }, { 1, 1, 1, 1 } },
        { 6, { 0.6, 0.6, 0.001, 0, 0.2, 0.2 }, { h, h, 0, 0, 0, 0 }, { 0, c675, 0, 0, 0, s675 }, { 0, 0, 0, 0, h, h }, { -1, 1, 0, 0, -1, 1 }, { 1, 1, 0, 0, 1, 1 } },
        { 8, { 0.6, 0.6, 0.001, 0, 0.2, 0.2, 0.001, 0.001 }, { h, h, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 1 }, { 0, 0, 0, 0, h, h, 0, 0 }, { -1, 1, 0, 0, -1, 1, -1, 1 }, { 1, 1, 0, 0, 1, 1, 1, 1 } },
    };
    for (const Case& c : cases) {
        const uint32_t n = c.channels;
        const std::string name = std::to_string(n) + " channels";
        auto scaled = [unit](std::vector<double> values) {
            for (double& value : values) {
                value *= unit;
            }
            return values;
        };
        auto engine = makeEngine(32, n);
        check(engine->channels() == n, (name + ": the engine mixes for them").c_str(), engine->channels(), n);
        engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
        const audio::SoundId tone = load(*engine, makeWav(sine(48000, 48000, 440.0, amplitude), 1, 48000));

        audio::VoiceParams flat;
        flat.looping = true;
        flat.reverb = false;
        audio::VoiceId voice = engine->createVoice(tone, flat);
        engine->setPaused(voice, false);
        std::vector<float> out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.flat), 0.0005, name + ", without a place");
        engine->stop(voice);
        renderAll(*engine, 1024);

        audio::VoiceParams placed = flat;
        placed.spatial = true;
        placed.minDistance = 10.0f;
        placed.maxDistance = 100.0f;
        placed.position = { 5, 0, 0 };
        voice = engine->createVoice(tone, placed);
        engine->setPaused(voice, false);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.ahead), 0.0005, name + ", straight ahead");
        engine->setPosition(voice, { 0, -5, 0 });
        renderAll(*engine, 4800);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.right), 0.0005, name + ", to the right");
        engine->setPosition(voice, { -5, 0, 0 });
        renderAll(*engine, 4800);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.behind), 0.0005, name + ", behind");

        // All around: the same power from every direction, and no step when the sound passes from a pair of
        // speakers to the next.
        double least = 10.0;
        double most = 0.0;
        double jump = 0.0;
        std::vector<float> last(n, 0.0f);
        for (int step = 0; step <= 720; step++) {
            const double angle = step * std::numbers::pi / 360.0;
            engine->setPosition(voice, { static_cast<float>(5.0 * std::cos(angle)), static_cast<float>(5.0 * std::sin(angle)), 0.0f });
            out = renderAll(*engine, 960);
            double power = 0.0;
            for (double level : levels(out, n, 0, 960)) {
                power += level * level;
            }
            if (step > 0) {
                least = std::min(least, power / (unit * unit));
                most = std::max(most, power / (unit * unit));
                for (size_t i = 0; i < out.size(); i++) {
                    const float before = i < n ? last[i] : out[i - n];
                    jump = std::max(jump, static_cast<double>(std::abs(out[i] - before)));
                }
            }
            std::copy(out.end() - n, out.end(), last.begin());
        }
        const double wantedPower = n == 1 ? 0.5 : 1.0;
        check(near(least, wantedPower, 0.02) && near(most, wantedPower, 0.02), (name + ", a turn around the listener: least and most power").c_str(), least, most);
        check(jump < 0.05, (name + ", the same turn: largest step between two frames").c_str(), jump, 0.03);
        engine->stop(voice);
        renderAll(*engine, 1024);

        // A sound of two channels without a place keeps its sides: its left on the left speakers only.
        std::vector<int16_t> leftOnly(96000, 0);
        const std::vector<int16_t> wave = sine(48000, 48000, 440.0, amplitude);
        for (size_t i = 0; i < wave.size(); i++) {
            leftOnly[i * 2] = wave[i];
        }
        const audio::SoundId sided = load(*engine, makeWav(leftOnly, 2, 48000));
        voice = engine->createVoice(sided, flat);
        engine->setPaused(voice, false);
        out = renderAll(*engine, 9600);
        std::vector<double> wanted = scaled(c.flat);
        for (size_t i = 0; i < wanted.size(); i++) {
            wanted[i] *= c.side[i] < 0 ? 1.0 : c.side[i] > 0 ? 0.0 : 0.5;
        }
        checkLevels(levels(out, n, 0, 9600), wanted, 0.0005, name + ", the left of a two-channel sound");
        engine->stop(voice);
        renderAll(*engine, 1024);

        // An effect treats every channel: a low pass far under the tone leaves almost nothing anywhere.
        const audio::BusId bus = engine->createBus();
        const audio::EffectId lowPass = engine->addEffect(bus, audio::EffectKind::LowPass);
        engine->setEffectParameter(lowPass, audio::param::FilterCutoff, 40.0f);
        audio::VoiceParams filtered = flat;
        filtered.bus = bus;
        voice = engine->createVoice(tone, filtered);
        engine->setPaused(voice, false);
        renderAll(*engine, 9600);
        out = renderAll(*engine, 9600);
        std::vector<double> got = levels(out, n, 0, 9600);
        bool cut = true;
        for (size_t i = 0; i < got.size(); i++) {
            cut = cut && got[i] <= c.flat[i] * unit * 0.02 && (c.flat[i] == 0.0 || got[i] > 0.0);
        }
        check(cut, (name + ", a low pass on a group reaches every channel: " + text(got)).c_str());
        engine->stop(voice);
        renderAll(*engine, 48000);

        // The limiter holds every channel under full scale by the same gain.
        audio::VoiceParams loud = flat;
        loud.volume = 4.0f;
        voice = engine->createVoice(tone, loud);
        engine->setPaused(voice, false);
        renderAll(*engine, 4800);
        out = renderAll(*engine, 9600);
        got = levels(out, n, 0, 9600);
        bool sameGain = peak(out) <= 0.9801;
        for (size_t i = 0; i < got.size(); i++) {
            sameGain = sameGain && near(got[i] * c.flat[0], got[0] * c.flat[i], 0.0005);
        }
        check(sameGain, (name + ", the limiter: peak " + std::to_string(peak(out)) + ", levels " + text(got)).c_str());
        engine->stop(voice);
        renderAll(*engine, 48000);

        // The reverb goes to the left and right speakers, not to the centre or the low channel.
        audio::ReverbProperties room;
        room.environment = 0;
        room.room = -1000;
        room.roomHF = -100;
        room.decayTime = 1.49f;
        engine->setReverb(room);
        std::vector<int16_t> click(480, 0);
        std::fill(click.begin(), click.begin() + 24, int16_t { 30000 });
        const audio::SoundId clickSound = load(*engine, makeWav(click, 1, 48000));
        audio::VoiceParams echoing;
        voice = engine->createVoice(clickSound, echoing);
        engine->setPaused(voice, false);
        out = renderAll(*engine, 48000);
        got = levels(out, n, 4800, 48000);
        bool placedWell = true;
        for (size_t i = 0; i < got.size(); i++) {
            placedWell = placedWell && (c.wet[i] > 0.0 ? got[i] > 1e-5 : got[i] == 0.0);
        }
        double wetPower = 0.0;
        for (double level : got) {
            wetPower += level * level;
        }
        check(placedWell, (name + ", the tail of the reverb: " + text(got)).c_str(), std::sqrt(wetPower));
    }
}

std::unique_ptr<audio::Engine> makeEngineFor(const char* speakers) {
    audio::Config config;
    config.output = audio::OutputKind::Manual;
    config.speakers = speakers;
    return audio::Engine::create(config);
}

// The sets of speakers Windows offers besides the usual ones: who gets a sound without a place, and where a placed
// one goes. "x" is a speaker the engine has no use for.
void testLayouts() {
    const double amplitude = 0.5;
    const double unit = amplitude / std::sqrt(2.0);
    const double h = std::sqrt(0.5);
    const double c675 = std::cos(67.5 * std::numbers::pi / 180.0);
    const double s675 = std::sin(67.5 * std::numbers::pi / 180.0);
    struct Case {
        const char* name;
        const char* speakers;
        std::vector<double> flat;
        std::vector<double> right;
        std::vector<double> behind;
        std::vector<double> front; // a sound kept to the front
    };
    const Case cases[] = {
        { "5.1 with side speakers", "FL FR FC LFE SL SR", { 0.6, 0.6, 0.001, 0, 0.2, 0.2 }, { 0, c675, 0, 0, 0, s675 }, { 0, 0, 0, 0, h, h }, { 0.6, 0.6, 0, 0, 0, 0 } },
        { "5.1 with back speakers", "FL FR FC LFE BL BR", { 0.6, 0.6, 0.001, 0, 0.2, 0.2 }, { 0, c675, 0, 0, 0, s675 }, { 0, 0, 0, 0, h, h }, { 0.6, 0.6, 0, 0, 0, 0 } },
        { "5.0 with side speakers", "FL FR FC SL SR", { 0.6, 0.6, 0.001, 0.2, 0.2 }, { 0, c675, 0, 0, s675 }, { 0, 0, 0, h, h }, { 0.6, 0.6, 0, 0, 0 } },
        { "four speakers", "FL FR BL BR", { 0.6, 0.6, 0.2, 0.2 }, { 0, c675, 0, s675 }, { 0, 0, h, h }, { 0.6, 0.6, 0, 0 } },
        { "four speakers with side speakers", "FL FR SL SR", { 0.6, 0.6, 0.2, 0.2 }, { 0, c675, 0, s675 }, { 0, 0, h, h }, { 0.6, 0.6, 0, 0 } },
        { "4.0 with a centre and one back speaker", "FL FR FC BC", { 0.6, 0.6, 0.001, 0.2 }, { 0, std::cos(0.2 * std::numbers::pi), 0, std::sin(0.2 * std::numbers::pi) }, { 0, 0, 0, 1 }, { 0.6, 0.6, 0, 0 } },
        { "6.1", "FL FR FC LFE BC SL SR", { 0.6, 0.6, 0.001, 0, 0.001, 0.2, 0.2 }, { 0, 0, 0, 0, 0, 0, 1 }, { 0, 0, 0, 0, 1, 0, 0 }, { 0.6, 0.6, 0, 0, 0, 0, 0 } },
        { "7.1", "FL FR FC LFE BL BR SL SR", { 0.6, 0.6, 0.001, 0, 0.2, 0.2, 0.001, 0.001 }, { 0, 0, 0, 0, 0, 0, 0, 1 }, { 0, 0, 0, 0, h, h, 0, 0 }, { 0.6, 0.6, 0, 0, 0, 0, 0, 0 } },
        { "7.1 with a second front pair", "FL FR FC LFE BL BR x x", { 0.6, 0.6, 0.001, 0, 0.2, 0.2, 0, 0 }, { 0, c675, 0, 0, 0, s675, 0, 0 }, { 0, 0, 0, 0, h, h, 0, 0 }, { 0.6, 0.6, 0, 0, 0, 0, 0, 0 } },
        { "2.1", "FL FR LFE", { 0.6, 0.6, 0 }, { 0, 1, 0 }, { h, h, 0 }, { 0.6, 0.6, 0 } },
        { "two speakers", "FL FR", { 0.6, 0.6 }, { 0, 1 }, { h, h }, { 0.6, 0.6 } },
        { "one speaker", "M", { 0.6 }, { h }, { h }, { 0.6 } },
    };
    for (const Case& c : cases) {
        const std::string name = c.name;
        const auto n = static_cast<uint32_t>(c.flat.size());
        auto scaled = [unit](std::vector<double> values) {
            for (double& value : values) {
                value *= unit;
            }
            return values;
        };
        auto engine = makeEngineFor(c.speakers);
        check(engine->channels() == n, (name + ": channels").c_str(), engine->channels(), n);
        engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
        const audio::SoundId tone = load(*engine, makeWav(sine(48000, 48000, 440.0, amplitude), 1, 48000));
        audio::VoiceParams flat;
        flat.looping = true;
        flat.reverb = false;
        audio::VoiceId voice = engine->createVoice(tone, flat);
        engine->setPaused(voice, false);
        std::vector<float> out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.flat), 0.0005, name + ", without a place");
        engine->stop(voice);
        renderAll(*engine, 1024);

        audio::VoiceParams front = flat;
        front.frontOnly = true;
        voice = engine->createVoice(tone, front);
        engine->setPaused(voice, false);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.front), 0.00005, name + ", kept to the front");
        engine->stop(voice);
        renderAll(*engine, 1024);

        audio::VoiceParams placed = flat;
        placed.spatial = true;
        placed.minDistance = 10.0f;
        placed.maxDistance = 100.0f;
        placed.position = { 0, -5, 0 };
        voice = engine->createVoice(tone, placed);
        engine->setPaused(voice, false);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.right), 0.0005, name + ", to the right");
        engine->setPosition(voice, { -5, 0, 0 });
        renderAll(*engine, 4800);
        out = renderAll(*engine, 9600);
        checkLevels(levels(out, n, 0, 9600), scaled(c.behind), 0.0005, name + ", behind");
    }
}

// A sound that passes over the listener's head, from far ahead to far behind: on more than two speakers it must not
// jump from the front pair to the back pair when it is straight above.
void testOverhead() {
    const double amplitude = 0.5;
    const double unit = amplitude / std::sqrt(2.0);
    for (const char* speakers : { "FL FR BL BR", "FL FR FC LFE SL SR", "FL FR FC LFE BL BR SL SR" }) {
        const std::string name = std::string("over the head on ") + speakers;
        auto engine = makeEngineFor(speakers);
        const uint32_t n = engine->channels();
        engine->setListener({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 });
        const audio::SoundId tone = load(*engine, makeWav(sine(48000, 48000, 440.0, amplitude), 1, 48000));
        audio::VoiceParams placed;
        placed.looping = true;
        placed.reverb = false;
        placed.spatial = true;
        placed.minDistance = 100.0f;
        placed.maxDistance = 1000.0f;
        placed.position = { 0, 0, 5 };
        const audio::VoiceId voice = engine->createVoice(tone, placed);
        engine->setPaused(voice, false);
        std::vector<float> out = renderAll(*engine, 9600);
        std::vector<double> above = levels(out, n, 0, 9600);
        double least = 10.0;
        double most = 0.0;
        int around = 0;
        for (double level : above) {
            if (level > 0.0) {
                least = std::min(least, level / unit);
                most = std::max(most, level / unit);
                around++;
            }
        }
        const double even = 1.0 / std::sqrt(static_cast<double>(std::max(around, 1)));
        check(around >= 4 && near(least, even, 0.01) && near(most, even, 0.01), (name + ", straight above: the same in every speaker around, " + text(above)).c_str(), least, even);

        // Just ahead of that line, then just behind it.
        engine->setPosition(voice, { 0.05f, 0, 5 });
        renderAll(*engine, 4800);
        const std::vector<double> before = levels(renderAll(*engine, 9600), n, 0, 9600);
        engine->setPosition(voice, { -0.05f, 0, 5 });
        renderAll(*engine, 4800);
        const std::vector<double> after = levels(renderAll(*engine, 9600), n, 0, 9600);
        double change = 0.0;
        for (uint32_t c = 0; c < n; c++) {
            change = std::max(change, std::abs(before[c] - after[c]) / unit);
        }
        check(change < 0.03, (name + ", from just ahead of it to just behind: largest change of a speaker").c_str(), change, 0.0);

        // The whole way: the same power everywhere.
        double leastPower = 10.0;
        double mostPower = 0.0;
        for (int step = 0; step <= 200; step++) {
            engine->setPosition(voice, { static_cast<float>(10.0 - step * 0.1), 0.02f, 5.0f });
            out = renderAll(*engine, 960);
            if (step > 0) {
                double power = 0.0;
                for (double level : levels(out, n, 0, 960)) {
                    power += level * level;
                }
                leastPower = std::min(leastPower, power / (unit * unit));
                mostPower = std::max(mostPower, power / (unit * unit));
            }
        }
        check(near(leastPower, 1.0, 0.02) && near(mostPower, 1.0, 0.02), (name + ", the whole way: least and most power").c_str(), leastPower, mostPower);
    }
}

// The place of a sound right after a jump, before anything more is mixed.
void testPlaceAfterJump() {
    const std::vector<int16_t> samples = sine(48000, 48000, 440.0, 0.5);
    for (audio::LoadKind kind : { audio::LoadKind::Decoded, audio::LoadKind::Streamed }) {
        const char* name = kind == audio::LoadKind::Decoded ? "decoded" : "streamed";
        char line[128];
        auto engine = makeEngine();
        const audio::SoundId sound = load(*engine, makeWav(samples, 1, 48000), kind);
        const audio::VoiceId voice = engine->createVoice(sound, {});
        engine->setPaused(voice, false);
        render(*engine, 4800);
        engine->setPaused(voice, true);
        render(*engine, 256);
        const uint64_t before = engine->status(voice).frame;
        engine->seek(voice, 24000);
        if (kind == audio::LoadKind::Streamed) {
            std::snprintf(line, sizeof(line), "%s: the place right after a jump, before the new decoder is taken", name);
            check(engine->status(voice).frame == 24000, line, static_cast<double>(engine->status(voice).frame), 24000);
        }
        render(*engine, 256);
        std::snprintf(line, sizeof(line), "%s: the place after a jump while paused (was %llu)", name, static_cast<unsigned long long>(before));
        check(engine->status(voice).frame == 24000, line, static_cast<double>(engine->status(voice).frame), 24000);
        engine->setPaused(voice, false);
        render(*engine, 4800);
        std::snprintf(line, sizeof(line), "%s: and it goes on from there", name);
        check(engine->status(voice).frame == 28800, line, static_cast<double>(engine->status(voice).frame), 28800);
    }
}

// A streamed sound stopped at once, many times, on an engine with its own threads: the stop comes before, while or
// just after the decoder gives its first frames. A voice that was not heard yet must leave without a sound.
void testStreamStoppedEarly() {
    const char* path = "audio-test-early.wav";
    const int runs = 200;
    {
        audio::Config config;
        config.output = audio::OutputKind::File;
        config.filePath = path;
        auto engine = audio::Engine::create(config);
        const audio::SoundId sound = load(*engine, makeWav(std::vector<int16_t>(48000, int16_t { 16000 }), 1, 48000), audio::LoadKind::Streamed);
        for (int run = 0; run < runs; run++) {
            const audio::VoiceId voice = engine->createVoice(sound, {});
            engine->setPaused(voice, false);
            // A wait too short for the system to sleep: the mixing thread takes the voice before its data is there
            // in a part of the runs.
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds((run % 4) * 30);
            while (std::chrono::steady_clock::now() < until) {
            }
            engine->stop(voice);
            engine->update();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            engine->update();
        }
    }
    // What was heard, as bursts apart by 10 ms of silence. The sound is one steady value: a voice that was really
    // started gives a block at that value, then one that fades; a burst that falls from its first frame on is a
    // voice that was never started and is heard all the same.
    int bursts = 0;
    int alone = 0;
    if (FILE* file = std::fopen(path, "rb")) {
        std::fseek(file, 44, SEEK_SET);
        std::vector<int16_t> samples(1 << 16);
        size_t quiet = 48000;
        size_t length = 0;
        size_t got = 0;
        int16_t first = 0;
        auto close = [&] {
            bursts += length > 0 ? 1 : 0;
            length = 0;
        };
        while ((got = std::fread(samples.data(), sizeof(int16_t), samples.size(), file)) > 0) {
            for (size_t i = 0; i + 1 < got; i += 2) {
                if (samples[i] != 0 || samples[i + 1] != 0) {
                    length += length > 0 ? quiet + 1 : 1;
                    quiet = 0;
                    if (length == 1) {
                        first = samples[i];
                    } else if (length == 2 && samples[i] != first) {
                        alone++;
                    }
                } else if (++quiet == 480) {
                    close();
                }
            }
        }
        close();
        std::fclose(file);
        std::remove(path);
    } else {
        alone = -1;
    }
    char line[160];
    std::snprintf(line, sizeof(line), "a stream stopped at once %d times: %d were heard, as they had started; fades of a voice that had not", runs, bursts);
    check(alone == 0, line, alone, 0);
}

// A device that is listed and does not open is tried again, and the engine tells when it opens.
void testDeviceRetry() {
    audio::Engine::useStandInDevices(true, { "Speakers|0" });
    audio::Config config;
    config.output = audio::OutputKind::Device;
    {
        auto engine = audio::Engine::create(config);
        check(engine->deviceFailed() && engine->output() == audio::OutputKind::Null && audio::Engine::outputDevices().size() == 1, "a listed device that does not open: the engine runs on the null output");
        check(!waitFor(*engine, 4.5, [&] { return engine->devicesChanged(); }), "nothing is told while it still does not open");
        audio::Engine::useStandInDevices(true, { "Speakers" });
        check(waitFor(*engine, 8.0, [&] { return engine->devicesChanged(); }), "it is told once the device opens, though the list is the same");
    }
    {
        auto engine = audio::Engine::create(config);
        check(!engine->deviceFailed() && engine->deviceName() == "Speakers", "an engine made then opens it");
        check(!waitFor(*engine, 4.5, [&] { return engine->devicesChanged(); }), "and an open device is not tried again");
    }
    audio::Engine::useStandInDevices(false);
}

// A device tells its channels, and when they change.
void testDeviceChannels() {
    audio::Config config;
    config.output = audio::OutputKind::Device;
    for (uint32_t channels : { 1u, 2u, 4u, 6u, 8u }) {
        audio::Engine::useStandInDevices(true, { "Speakers|" + std::to_string(channels) });
        auto engine = audio::Engine::create(config);
        const audio::SoundId sound = load(*engine, makeWav(sine(4800, 48000, 440.0, 0.25), 1, 48000));
        const bool ended = endsWithin(*engine, sound, 2.0);
        check(engine->channels() == channels && engine->deviceName() == "Speakers" && ended, "a device's channels are the ones the engine mixes for, and a sound ends on it", engine->channels(), channels);
        if (channels == 6) {
            check(!engine->deviceLayoutChanged(), "its channels did not change yet");
            audio::Engine::useStandInDevices(true, { "Speakers|8" });
            check(waitFor(*engine, 3.0, [&] { return engine->deviceLayoutChanged(); }), "a device whose speakers are set up otherwise tells it");
            check(engine->channels() == 6 && endsWithin(*engine, sound, 2.0), "the engine goes on as it was until it is made again", engine->channels(), 6);
        }
    }
    audio::Engine::useStandInDevices(false);

    // The file output writes as many channels as asked.
    const char* path = "audio-test-channels.wav";
    config = {};
    config.output = audio::OutputKind::File;
    config.filePath = path;
    config.channels = 6;
    {
        auto engine = audio::Engine::create(config);
        waitFor(*engine, 0.3, [] { return false; });
    }
    unsigned channelsInFile = 0;
    long bytes = 0;
    if (std::FILE* file = std::fopen(path, "rb")) {
        unsigned char header[44] = {};
        if (std::fread(header, 1, sizeof(header), file) == sizeof(header)) {
            channelsInFile = header[22] | (static_cast<unsigned>(header[23]) << 8);
        }
        std::fseek(file, 0, SEEK_END);
        bytes = std::ftell(file);
        std::fclose(file);
        std::remove(path);
    }
    check(channelsInFile == 6 && bytes > 44 && (bytes - 44) % 12 == 0, "a recording of six channels has six", channelsInFile, 6);
}

int runTests() {
    testOneShot();
    testLoopPoints();
    testPlace();
    testCone();
    testNotFinite();
    testNoClick();
    testLimiter();
    testPitch();
    testVoiceChoice();
    testLimits();
    testEffects();
    testReverb();
    testStreamEqualsDecoded();
    testStreamSeek();
    testDamaged();
    testDevices();
    testChannels();
    testDeviceChannels();
    testLayouts();
    testOverhead();
    testPlaceAfterJump();
    testStreamStoppedEarly();
    testDeviceRetry();
    std::printf("%d checks, %d failed\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}

std::vector<int16_t> noise(uint32_t samples, uint32_t seed, double tone) {
    std::vector<int16_t> out(samples);
    for (size_t i = 0; i < out.size(); i++) {
        seed = seed * 1664525u + 1013904223u;
        out[i] = static_cast<int16_t>(8000.0 * std::sin(static_cast<double>(i) * tone) + static_cast<double>(static_cast<int16_t>(seed >> 20)) - 2048.0);
    }
    return out;
}

// Ten seconds of everything the mixer does, always the same: voices with and without a place, one and two channels,
// decoded and streamed, a cone, a blend, moves, effects, a reverb, a muting limit, the limiter. Prints a number made
// of every sample, to tell whether a change of the engine changed its output, and the level of each channel.
int runScene(uint32_t channels) {
    audio::Config config;
    config.output = audio::OutputKind::Manual;
    config.channels = channels;
    auto engine = audio::Engine::create(config);
    channels = engine->channels();
    const audio::SoundId mono = load(*engine, makeWav(noise(22050, 12345, 0.05), 1, 22050));
    const audio::SoundId stereo = load(*engine, makeWav(noise(88200, 777, 0.021), 2, 44100));
    const audio::SoundId streamed = load(*engine, makeWav(noise(96000, 4242, 0.013), 2, 48000), audio::LoadKind::Streamed);
    audio::ReverbProperties room;
    room.environment = 8;
    room.environmentSize = 14.6f;
    room.room = -1000;
    room.roomHF = 0;
    room.decayTime = 2.91f;
    room.decayHFRatio = 1.3f;
    room.reflections = -602;
    room.reflectionsDelay = 0.015f;
    room.reverb = -302;
    room.reverbDelay = 0.022f;
    engine->setReverb(room);
    const audio::BusId first = engine->createBus();
    const audio::EffectId lowPass = engine->addEffect(first, audio::EffectKind::LowPass);
    engine->setEffectParameter(lowPass, audio::param::FilterCutoff, 1800.0f);
    const audio::EffectId echo = engine->addEffect(first, audio::EffectKind::Echo);
    engine->setEffectParameter(echo, audio::param::EchoDelay, 130.0f);
    const audio::BusId second = engine->createBus();
    engine->addEffect(second, audio::EffectKind::Chorus);
    const audio::EffectId shift = engine->addEffect(second, audio::EffectKind::PitchShift);
    engine->setEffectParameter(shift, audio::param::PitchShiftPitch, 0.8f);
    engine->addEffect(second, audio::EffectKind::HighPass);
    engine->setBusVolume(second, 0.7f);
    const audio::LimitId limit = engine->createLimit(2);
    engine->setLimitBehavior(limit, audio::LimitBehavior::Mute, 0.2f);

    std::vector<audio::VoiceId> voices;
    auto start = [&](audio::SoundId sound, const audio::VoiceParams& params) {
        voices.push_back(engine->createVoice(sound, params));
        engine->setPaused(voices.back(), false);
    };
    audio::VoiceParams flat;
    flat.looping = true;
    flat.volume = 0.3f;
    start(mono, flat);
    flat.pitch = 1.1f;
    flat.bus = first;
    start(stereo, flat);
    flat.bus = 0;
    flat.pitch = 0.93f;
    start(streamed, flat);
    for (uint32_t i = 0; i < 12; i++) {
        audio::VoiceParams placed;
        placed.spatial = true;
        placed.looping = true;
        placed.volume = 0.25f;
        placed.pitch = 0.85f + 0.03f * static_cast<float>(i);
        const float angle = static_cast<float>(i) * 0.5236f;
        placed.position = { 6.0f * std::cos(angle), 6.0f * std::sin(angle), static_cast<float>(i % 3) - 1.0f };
        placed.minDistance = 2.0f;
        placed.maxDistance = 80.0f;
        placed.bus = i % 4 == 1 ? second : 0;
        placed.limit = i % 4 == 2 ? limit : 0;
        if (i % 5 == 3) {
            placed.coneInsideAngle = 90.0f;
            placed.coneOutsideAngle = 180.0f;
            placed.coneOutsideVolume = 0.2f;
            placed.coneDirection = { -1.0f, 0.5f, 0.0f };
        }
        start(i % 3 == 0 ? stereo : mono, placed);
        if (i % 6 == 4) {
            engine->setSpatialBlend(voices.back(), 0.5f);
        }
    }

    uint64_t hash = 1469598103934665603ull;
    std::vector<double> squares(channels, 0.0);
    std::vector<float> block(static_cast<size_t>(1000) * channels);
    for (int step = 0; step < 480; step++) {
        const float t = static_cast<float>(step) / 48.0f;
        engine->setListener({ std::sin(t) * 2.0f, 0, 0 }, { std::cos(t * 0.7f), std::sin(t * 0.7f), 0 }, { 0, 0, 1 }, { std::cos(t) * 2.0f, 0, 0 });
        for (size_t v = 3; v < voices.size(); v++) {
            const float angle = static_cast<float>(v) * 0.5236f + t * (v % 2 ? 0.4f : -0.3f);
            const float radius = 6.0f + 4.0f * std::sin(t * 0.5f + static_cast<float>(v));
            engine->setPosition(voices[v], { radius * std::cos(angle), radius * std::sin(angle), 0.0f });
        }
        engine->setVolume(voices[0], 0.3f + 0.2f * std::sin(t * 3.0f));
        if (step == 150) {
            engine->stop(voices[5]);
            engine->seek(voices[2], 30000);
        }
        if (step >= 250 && step < 300) {
            // Loud enough for the limiter.
            engine->setVolume(voices[1], 3.5f);
        } else if (step == 300) {
            engine->setVolume(voices[1], 0.3f);
        }
        engine->render(block);
        engine->update();
        for (size_t i = 0; i < block.size(); i++) {
            uint32_t bits = 0;
            std::memcpy(&bits, &block[i], sizeof(bits));
            hash = (hash ^ bits) * 1099511628211ull;
            squares[i % channels] += static_cast<double>(block[i]) * block[i];
        }
    }
    std::printf("scene on %u channels: %016llx, limiter held %llu frames, levels", channels, static_cast<unsigned long long>(hash), static_cast<unsigned long long>(engine->stats().clippedFrames));
    for (uint32_t c = 0; c < channels; c++) {
        std::printf(" %.5f", std::sqrt(squares[c] / 480000.0));
    }
    std::printf("\n");
    return 0;
}

// Keeps every processor busy for a time: the load under which the mixing thread is measured.
int runBurn(double seconds) {
    const unsigned count = std::max(1u, std::thread::hardware_concurrency());
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    std::vector<std::jthread> threads;
    for (unsigned i = 0; i < count; i++) {
        threads.emplace_back([end] {
            volatile double x = 1.0;
            while (std::chrono::steady_clock::now() < end) {
                for (int n = 0; n < 100000; n++) {
                    x = x * 1.0000001 + 0.0000001;
                }
            }
        });
    }
    threads.clear();
    std::printf("burned %u threads for %.0f s\n", count, seconds);
    return 0;
}

// Counts the frames a device lacks while the program has only two processors and all are busy. The device is a
// stand-in that takes ten milliseconds of sound every ten milliseconds.
int runStarve(uint32_t queueMilliseconds, bool raise, double seconds) {
#if defined(_WIN32)
    SetProcessAffinityMask(GetCurrentProcess(), 0x3);
#endif
    const unsigned count = std::max(1u, std::thread::hardware_concurrency());
    std::atomic<bool> stop { false };
    std::vector<std::jthread> threads;
    for (unsigned i = 0; i < count; i++) {
        threads.emplace_back([&stop] {
            volatile double x = 1.0;
            while (!stop.load(std::memory_order_relaxed)) {
                x = x * 1.0000001 + 0.0000001;
            }
        });
    }
    audio::Engine::useStandInDevices(true, { "Stand-in" });
    audio::Config config;
    config.output = audio::OutputKind::Device;
    config.queueMilliseconds = queueMilliseconds;
    config.raiseMixingPriority = raise;
    {
        auto engine = audio::Engine::create(config);
        std::vector<int16_t> samples(22050);
        uint32_t seed = 12345;
        for (size_t i = 0; i < samples.size(); i++) {
            seed = seed * 1664525u + 1013904223u;
            samples[i] = static_cast<int16_t>(8000.0 * std::sin(static_cast<double>(i) * 0.05) + static_cast<double>(static_cast<int16_t>(seed >> 20)) - 2048.0);
        }
        const audio::SoundId sound = load(*engine, makeWav(samples, 1, 22050));
        audio::ReverbProperties room;
        room.environment = 0;
        room.room = -1000;
        room.roomHF = -100;
        room.decayTime = 1.49f;
        engine->setReverb(room);
        for (uint32_t i = 0; i < 32; i++) {
            audio::VoiceParams params;
            params.looping = true;
            params.volume = 0.05f;
            params.pitch = 0.85f + 0.3f * static_cast<float>(i) / 32.0f;
            params.spatial = true;
            params.position = { static_cast<float>(i % 9) - 4.0f, static_cast<float>(i % 5) - 2.0f, static_cast<float>(i % 7) - 3.0f };
            params.minDistance = 1.0f;
            params.maxDistance = 100.0f;
            engine->setPaused(engine->createVoice(sound, params), false);
        }
        // The game's thread: an update sixty times a second, itself one of the busy threads' rivals.
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < end) {
            engine->update();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        const audio::Stats stats = engine->stats();
        std::printf("queue %u ms, %s: %.1f s mixed, %llu frames lacked (%.1f ms), mixing %.2f ms a second\n", queueMilliseconds, engine->mixingPriority(), static_cast<double>(stats.framesMixed) / 48000.0, static_cast<unsigned long long>(stats.starvedFrames), static_cast<double>(stats.starvedFrames) / 48.0, stats.mixSeconds * 1000.0 / (static_cast<double>(stats.framesMixed) / 48000.0));
    }
    stop.store(true);
    threads.clear();
    audio::Engine::useStandInDevices(false);
    return 0;
}

// Time to mix twenty seconds of looping voices of a 22050 Hz mono sound at varied pitches, as the old engine was timed.
int runBench(uint32_t channels) {
    for (int placed = 0; placed < 2; placed++) {
        for (uint32_t voices : { 32u, 128u }) {
            auto engine = makeEngine(voices, channels);
            channels = engine->channels();
            std::vector<int16_t> samples(22050);
            uint32_t seed = 12345;
            for (size_t i = 0; i < samples.size(); i++) {
                seed = seed * 1664525u + 1013904223u;
                samples[i] = static_cast<int16_t>(8000.0 * std::sin(static_cast<double>(i) * 0.05) + static_cast<double>(static_cast<int16_t>(seed >> 20)) - 2048.0);
            }
            const audio::SoundId sound = load(*engine, makeWav(samples, 1, 22050));
            for (uint32_t i = 0; i < voices; i++) {
                audio::VoiceParams params;
                params.looping = true;
                params.volume = 0.05f;
                params.pitch = 0.85f + 0.3f * static_cast<float>(i) / static_cast<float>(voices);
                params.spatial = placed != 0;
                params.position = { static_cast<float>(i % 9) - 4.0f, static_cast<float>(i % 5) - 2.0f, static_cast<float>(i % 7) - 3.0f };
                params.minDistance = 1.0f;
                params.maxDistance = 100.0f;
                engine->setPaused(engine->createVoice(sound, params), false);
            }
            std::vector<float> block(static_cast<size_t>(1024) * channels);
            for (int i = 0; i < 20; i++) {
                engine->render(block);
            }
            const int blocks = 48000 * 20 / 1024;
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < blocks; i++) {
                engine->render(block);
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            const double seconds = blocks * 1024.0 / 48000.0;
            std::printf("channels=%u %s voices=%u playing=%u rate=48000 seconds_of_audio=%.2f wall_ms=%.2f ms_per_second=%.3f\n", channels, placed ? "3d" : "2d", voices, engine->stats().audible, seconds, ms, ms / seconds);
        }
    }
    return 0;
}

std::vector<std::byte> readFile(const char* path) {
    std::vector<std::byte> bytes;
    if (std::FILE* file = std::fopen(path, "rb")) {
        std::fseek(file, 0, SEEK_END);
        const long size = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        bytes.resize(size > 0 ? static_cast<size_t>(size) : 0);
        if (std::fread(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
            bytes.clear();
        }
        std::fclose(file);
    }
    return bytes;
}

// Decodes loose files twice, whole and as a stream that is sought, and says whether both give the same frames.
int runDecode(int count, char** paths) {
    int failed = 0;
    for (int i = 0; i < count; i++) {
        const std::vector<std::byte> bytes = readFile(paths[i]);
        audio::DecodedSound decoded;
        if (bytes.empty() || !audio::decode(bytes, paths[i], decoded)) {
            std::printf("%s\tFAILED\n", paths[i]);
            failed++;
            continue;
        }
        // Played as a stream from the middle, at the file's own rate, the frames must be those of the whole decode.
        audio::Config config;
        config.output = audio::OutputKind::Manual;
        config.sampleRate = decoded.info.sampleRate;
        config.twoDimensionalGain = 1.0f;
        auto engine = audio::Engine::create(config);
        const audio::SoundId sound = engine->loadSound(bytes, audio::LoadKind::Streamed, paths[i]);
        engine->waitForSound(sound);
        const uint64_t middle = decoded.info.frames / 2;
        audio::VoiceParams params;
        params.looping = true;
        params.startFrame = middle;
        params.volume = 0.5f; // under the limiter
        const audio::VoiceId voice = engine->createVoice(sound, params);
        engine->setPaused(voice, false);
        const uint64_t streamFrames = engine->soundInfo(sound).frames;
        // To the end and over the loop into the start again.
        const uint32_t frames = static_cast<uint32_t>(std::min<uint64_t>(decoded.info.frames - middle + 2000, 4000000));
        std::vector<float> out(static_cast<size_t>(frames) * 2);
        engine->render(out);
        uint64_t wrong = 0;
        for (uint32_t n = 0; n < frames; n++) {
            const uint64_t frame = (middle + n) % decoded.info.frames;
            for (uint32_t c = 0; c < 2; c++) {
                const int16_t sample = decoded.samples[frame * decoded.info.channels + (decoded.info.channels == 2 ? c : 0)];
                if (std::abs(out[static_cast<size_t>(n) * 2 + c] - static_cast<float>(sample) / 65536.0f) > 1.0f / 32768.0f) {
                    wrong++;
                }
            }
        }
        std::printf("%s\tOK\tchannels=%u\trate=%u\tframes=%llu\tstream_frames=%llu\tloop=%llu..%llu\tseek_and_loop_samples_wrong=%llu\n", paths[i], decoded.info.channels, decoded.info.sampleRate,
            static_cast<unsigned long long>(decoded.info.frames), static_cast<unsigned long long>(streamFrames), static_cast<unsigned long long>(decoded.info.loopStart),
            static_cast<unsigned long long>(decoded.info.loopEnd), static_cast<unsigned long long>(wrong));
        failed += wrong || streamFrames != decoded.info.frames ? 1 : 0;
    }
    return failed ? 1 : 0;
}

struct Recording {
    uint32_t rate = 0;
    std::vector<int16_t> samples; // stereo
};

bool readRecording(const char* path, Recording& into) {
    const std::vector<std::byte> bytes = readFile(path);
    audio::DecodedSound decoded;
    if (bytes.empty() || !audio::decode(bytes, "recording.wav", decoded) || decoded.info.channels != 2) {
        return false;
    }
    into.rate = decoded.info.sampleRate;
    into.samples = std::move(decoded.samples);
    return true;
}

// Level of each tenth of a second, in decibels, for one channel.
std::vector<double> envelope(const Recording& r, int channel) {
    const size_t window = r.rate / 10;
    std::vector<double> levels;
    for (size_t start = 0; start + window <= r.samples.size() / 2; start += window) {
        double sum = 0.0;
        for (size_t i = start; i < start + window; i++) {
            const double v = r.samples[i * 2 + static_cast<size_t>(channel)] / 32768.0;
            sum += v * v;
        }
        levels.push_back(10.0 * std::log10(std::max(sum / static_cast<double>(window), 1e-10)));
    }
    return levels;
}

// levels file.wav [from seconds] [to seconds]: the level and the peak of each channel of a 16-bit recording of any
// number of channels, as the engine's file output writes them.
int runLevels(int count, char** arguments) {
    const std::vector<std::byte> bytes = readFile(arguments[0]);
    if (bytes.size() < 44) {
        std::printf("levels: not a recording\n");
        return 2;
    }
    auto byteAt = [&bytes](size_t at) { return std::to_integer<uint32_t>(bytes[at]); };
    const uint32_t channels = byteAt(22) | (byteAt(23) << 8);
    const uint32_t rate = byteAt(24) | (byteAt(25) << 8) | (byteAt(26) << 16) | (byteAt(27) << 24);
    if (channels == 0 || channels > 64 || rate == 0) {
        std::printf("levels: not a recording\n");
        return 2;
    }
    const size_t frames = (bytes.size() - 44) / (static_cast<size_t>(channels) * 2);
    const size_t from = std::min(frames, static_cast<size_t>((count > 1 ? std::atof(arguments[1]) : 0.0) * rate));
    const size_t to = std::min(frames, static_cast<size_t>((count > 2 ? std::atof(arguments[2]) : 1e9) * rate));
    std::printf("%u channels, %u Hz, %.2f s; from %.2f s to %.2f s:\n", channels, rate, static_cast<double>(frames) / rate, static_cast<double>(from) / rate, static_cast<double>(to) / rate);
    for (uint32_t c = 0; c < channels; c++) {
        double sum = 0.0;
        int most = 0;
        for (size_t i = from; i < to; i++) {
            const size_t at = 44 + (i * channels + c) * 2;
            const int value = static_cast<int16_t>(static_cast<uint16_t>(byteAt(at) | (byteAt(at + 1) << 8)));
            sum += static_cast<double>(value) * value;
            most = std::max(most, std::abs(value));
        }
        std::printf("  channel %u: level %.5f, peak %.5f\n", c, std::sqrt(sum / static_cast<double>(std::max<size_t>(to - from, 1))) / 32768.0, most / 32768.0);
    }
    return 0;
}

// compare a.wav b.wav [from seconds] [to seconds]: length, peaks, clipping, jumps, then the levels of b against a.
int runCompare(int count, char** arguments) {
    Recording a;
    Recording b;
    if (count < 2 || !readRecording(arguments[0], a) || !readRecording(arguments[1], b)) {
        std::printf("compare: two stereo WAV files are needed\n");
        return 2;
    }
    const double from = count > 2 ? std::atof(arguments[2]) : 0.0;
    const double to = count > 3 ? std::atof(arguments[3]) : 1e9;
    const char* names[2] = { "a", "b" };
    const Recording* both[2] = { &a, &b };
    for (int i = 0; i < 2; i++) {
        const Recording& r = *both[i];
        int peakValue = 0;
        size_t clipped = 0;
        int jump = 0;
        for (size_t n = 0; n < r.samples.size(); n++) {
            const int v = std::abs(static_cast<int>(r.samples[n]));
            peakValue = std::max(peakValue, v);
            clipped += v >= 32767 ? 1 : 0;
            if (n >= 2) {
                jump = std::max(jump, std::abs(static_cast<int>(r.samples[n]) - static_cast<int>(r.samples[n - 2])));
            }
        }
        std::printf("%s: %.2f s at %u Hz, peak %.4f, samples at full scale %zu, largest step between two frames %.4f\n", names[i], static_cast<double>(r.samples.size() / 2) / r.rate, r.rate,
            peakValue / 32768.0, clipped, jump / 32768.0);
    }
    std::vector<double> levels[2][2];
    for (int i = 0; i < 2; i++) {
        for (int channel = 0; channel < 2; channel++) {
            levels[i][channel] = envelope(*both[i], channel);
        }
    }
    const size_t windows = std::min(levels[0][0].size(), levels[1][0].size());
    const size_t first = static_cast<size_t>(std::max(from, 0.0) * 10.0);
    const size_t last = std::min(windows, static_cast<size_t>(std::min(to, 1e8) * 10.0));
    // b may run a little early or late: the shift of up to half a second that fits best is taken.
    int bestShift = 0;
    double bestError = 1e30;
    for (int shift = -5; shift <= 5; shift++) {
        double error = 0.0;
        size_t used = 0;
        for (size_t w = first; w < last; w++) {
            const long other = static_cast<long>(w) + shift;
            if (other < 0 || other >= static_cast<long>(windows)) {
                continue;
            }
            error += std::abs(std::max(levels[0][0][w], -70.0) - std::max(levels[1][0][static_cast<size_t>(other)], -70.0));
            used++;
        }
        if (used && error / static_cast<double>(used) < bestError) {
            bestError = error / static_cast<double>(used);
            bestShift = shift;
        }
    }
    double sum = 0.0;
    double worst = 0.0;
    double balance = 0.0;
    double worstBalance = 0.0;
    size_t used = 0;
    size_t silentBoth = 0;
    size_t onlyOne = 0;
    for (size_t w = first; w < last; w++) {
        const long other = static_cast<long>(w) + bestShift;
        if (other < 0 || other >= static_cast<long>(windows)) {
            continue;
        }
        const size_t o = static_cast<size_t>(other);
        const double la = std::max(levels[0][0][w], levels[0][1][w]);
        const double lb = std::max(levels[1][0][o], levels[1][1][o]);
        if (la < -60.0 && lb < -60.0) {
            silentBoth++;
            continue;
        }
        if (la < -60.0 || lb < -60.0) {
            onlyOne++;
            continue;
        }
        const double difference = std::abs(la - lb);
        sum += difference;
        worst = std::max(worst, difference);
        const double sideA = levels[0][0][w] - levels[0][1][w];
        const double sideB = levels[1][0][o] - levels[1][1][o];
        const double sideDifference = std::abs(std::clamp(sideA, -40.0, 40.0) - std::clamp(sideB, -40.0, 40.0));
        balance += sideDifference;
        worstBalance = std::max(worstBalance, sideDifference);
        used++;
    }
    std::printf("windows of 0.1 s from %.1f s: %zu with sound in both, %zu silent in both, %zu with sound in one only; b is shifted by %+.1f s\n", from, used, silentBoth, onlyOne, bestShift * 0.1);
    if (used) {
        std::printf("level b against a: mean difference %.2f dB, worst %.2f dB\n", sum / static_cast<double>(used), worst);
        std::printf("left minus right, b against a: mean difference %.2f dB, worst %.2f dB\n", balance / static_cast<double>(used), worstBalance);
    }
    if (count > 4) {
        // A table of the levels, for a closer look.
        for (size_t w = first; w < last; w++) {
            const long other = static_cast<long>(w) + bestShift;
            if (other >= 0 && other < static_cast<long>(windows)) {
                const size_t o = static_cast<size_t>(other);
                std::printf("%.1f\t%.1f\t%.1f\t%.1f\t%.1f\n", static_cast<double>(w) * 0.1, levels[0][0][w], levels[0][1][w], levels[1][0][o], levels[1][1][o]);
            }
        }
    }
    return 0;
}

}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "bench") == 0) {
        return runBench(argc > 2 ? static_cast<uint32_t>(std::atoi(argv[2])) : 2);
    }
    if (argc > 1 && std::strcmp(argv[1], "scene") == 0) {
        return runScene(argc > 2 ? static_cast<uint32_t>(std::atoi(argv[2])) : 2);
    }
    if (argc > 2 && std::strcmp(argv[1], "burn") == 0) {
        return runBurn(std::atof(argv[2]));
    }
    if (argc > 4 && std::strcmp(argv[1], "starve") == 0) {
        return runStarve(static_cast<uint32_t>(std::atoi(argv[2])), std::atoi(argv[3]) != 0, std::atof(argv[4]));
    }
    if (argc > 2 && std::strcmp(argv[1], "decode") == 0) {
        return runDecode(argc - 2, argv + 2);
    }
    if (argc > 2 && std::strcmp(argv[1], "levels") == 0) {
        return runLevels(argc - 2, argv + 2);
    }
    if (argc > 2 && std::strcmp(argv[1], "compare") == 0) {
        return runCompare(argc - 2, argv + 2);
    }
    return runTests();
}
