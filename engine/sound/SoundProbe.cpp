#include "engine/sound/SoundProbe.h"
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <span>
#include <string_view>
#include <vector>
#include "engine/audio/Audio.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/platform/TimeManager.h"
#include "engine/sound/SoundEngine.h"

namespace SoundProbe {

namespace {

struct FileCloser {
    void operator()(std::FILE* file) const { std::fclose(file); }
};
using File = std::unique_ptr<std::FILE, FileCloser>;

bool s_traceChecked;
File s_trace;
uint32_t s_traceStart;
bool s_started;
std::vector<std::string> s_script;
size_t s_scriptLine;
uint32_t s_scriptStart;
std::map<int, std::unique_ptr<SESound>> s_sounds;
std::map<int, int> s_watched; // the ids given to the "finished" function; a map keeps their addresses
std::string s_devicesPath;
std::vector<std::string> s_devices;
uint32_t s_devicesRead;
uint32_t s_watchTraced;

std::string Env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool ReadWhole(const char* name, std::vector<std::byte>& data) {
    SFileImpl* file = nullptr;
    if (!SFile::OpenEx(nullptr, name, 1, &file)) {
        return false;
    }
    const uint32_t size = SFileGetFileSize(file, nullptr);
    data.resize(size);
    uint32_t read = 0;
    SFile::SetReadFatal(false);
    SFileReadFile(file, data.data(), size, &read, nullptr, 0);
    SFile::SetReadFatal(true);
    SFileCloseFile(file);
    return read == size;
}

bool ReadLines(const std::string& path, std::vector<std::string>& lines) {
    File in(std::fopen(path.c_str(), "r"));
    if (!in) {
        return false;
    }
    char line[1024];
    while (std::fgets(line, sizeof(line), in.get())) {
        std::string text(line);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        lines.push_back(std::move(text));
    }
    return true;
}

// One line a file: name, OK, 0, 16, channels, rate, frames, first and last frame of the loop, peak, level, a hash
// of the samples, and the level of each eighth of the file.
void Audit(const std::string& listPath, const std::string& outPath) {
    std::vector<std::string> names;
    File out(std::fopen(outPath.c_str(), "w"));
    if (!ReadLines(listPath, names) || !out) {
        std::_Exit(3);
    }

    const auto start = std::chrono::steady_clock::now();
    std::vector<std::byte> data;
    audio::DecodedSound sound;

    for (const std::string& name : names) {
        if (name.empty()) {
            continue;
        }
        if (!ReadWhole(name.c_str(), data)) {
            std::fprintf(out.get(), "%s\tMISSING\n", name.c_str());
            continue;
        }
        if (!audio::decode(data, name, sound)) {
            std::fprintf(out.get(), "%s\tFAILED\n", name.c_str());
            continue;
        }

        const uint64_t total = sound.samples.size();
        double segments[8] = {};
        double peak = 0.0;
        double sum = 0.0;
        uint64_t hash = 1469598103934665603ull;
        for (uint64_t i = 0; i < total; i++) {
            const int16_t sample = sound.samples[i];
            const double value = sample / 32768.0;
            hash = (hash ^ static_cast<uint16_t>(sample)) * 1099511628211ull;
            peak = std::max(peak, std::fabs(value));
            sum += value * value;
            segments[i * 8 / total] += value * value;
        }
        const double count = total ? static_cast<double>(total) : 1.0;
        std::fprintf(out.get(), "%s\tOK\t0\t16\t%u\t%u\t%llu\t%llu\t%llu\t%.5f\t%.5f\t%016llx", name.c_str(), sound.info.channels, sound.info.sampleRate,
            static_cast<unsigned long long>(sound.info.frames), static_cast<unsigned long long>(sound.info.loopStart),
            static_cast<unsigned long long>(sound.info.loopEnd ? sound.info.loopEnd - 1 : 0), peak, std::sqrt(sum / count), static_cast<unsigned long long>(hash));
        for (double segment : segments) {
            std::fprintf(out.get(), "\t%.5f", std::sqrt(segment / (count / 8.0)));
        }
        std::fputc('\n', out.get());
    }

    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
    std::fprintf(out.get(), "#seconds\t%.2f\n", seconds.count());
}

std::vector<std::string> Split(const std::string& text) {
    std::vector<std::string> words;
    size_t position = 0;
    while (position <= text.size()) {
        size_t end = text.find('\t', position);
        if (end == std::string::npos) {
            end = text.size();
        }
        words.push_back(text.substr(position, end - position));
        position = end + 1;
    }
    return words;
}

float Number(const std::vector<std::string>& words, size_t index, float fallback) {
    return index < words.size() ? static_cast<float>(std::atof(words[index].c_str())) : fallback;
}

int Integer(const std::vector<std::string>& words, size_t index, int fallback) {
    return index < words.size() ? std::atoi(words[index].c_str()) : fallback;
}

// Reads the stand-in devices' file and hands the list to the engine when it changed.
void ReadDevices(bool first) {
    std::vector<std::string> names;
    ReadLines(s_devicesPath, names);
    std::erase_if(names, [](const std::string& name) { return name.empty(); });
    if (first || names != s_devices) {
        s_devices = names;
        audio::Engine::useStandInDevices(true, std::move(names));
        Trace("devices\t%u", static_cast<unsigned>(s_devices.size()));
    }
    s_devicesRead = OsGetAsyncTimeMs();
}

// Says, from inside the "finished" function, what the sound answers there.
void Finished(SESound* sound, void* param) {
    Trace("finished\t%d\t%s", *static_cast<const int*>(param), sound->IsPlaying() ? "still playing" : "not playing");
}

// Each line: a time in milliseconds, a command, its values, separated by tabs.
//   create2d <id> <file> <loop> <stream> <group> <volume> <pitch> <fade in> <reverb>
//   create3d <id> <file> <loop> <stream> <group> <volume> <pitch> <fade in> <x> <y> <z> <min> <max>
//   stop <id> <immediate> <fade out>      volume <id> <v>      pitch <id> <p>      pos <id> <x> <y> <z>
//   groupvol <group> <v>      master <v>      listener <x> <y> <z> <forward x> <forward y> <forward z>
//   reverb [<environment> <room> <room HF> <decay> <decay HF ratio> <reflections> <reflections delay> <reverb>
//          <reverb delay> <size> <diffusion>]      quit
//   memory <id> <file> <volume>   the file's bytes given whole, as the film player gives its sound track
//   watch <id>                    traces what the sound answers to "is it playing" when it is finished, and twice a
//                                 second its position and the same answer, which is what paces a film
void Run(const std::vector<std::string>& w) {
    const std::string& command = w[1];
    const int id = Integer(w, 2, 0);
    SESound* sound = s_sounds.count(id) ? s_sounds[id].get() : nullptr;

    if (command == "create2d" || command == "create3d") {
        if (w.size() < 6) {
            return;
        }
        if (!sound) {
            s_sounds[id] = std::make_unique<SESound>();
            sound = s_sounds[id].get();
        }
        const bool spatial = command == "create3d";
        const int32_t created = spatial
            ? sound->Create3D(w[3].c_str(), Integer(w, 4, 0), 0, 0, false, Integer(w, 5, 0) != 0, SE2_PRIORITY_UNSET, 1, 360.0f, 360.0f, 1.0f, nullptr)
            : sound->Create2D(w[3].c_str(), Integer(w, 4, 0), 0, 0, false, Integer(w, 5, 0) != 0, Integer(w, 10, Integer(w, 4, 0)), SE2_PRIORITY_UNSET, 0);
        if (!created) {
            Trace("createfailed\t%d", id);
            return;
        }
        if (spatial) {
            sound->Set3DPosition(C3Vector(Number(w, 10, 0.0f), Number(w, 11, 0.0f), Number(w, 12, 0.0f)));
            sound->Set3DMinMaxDistance(Number(w, 13, 1.0f), Number(w, 14, 100.0f));
        }
        if (w.size() > 6) {
            sound->SetChannelGroup(w[6].c_str(), true);
        }
        sound->SetVolume(Number(w, 7, 1.0f));
        if (Number(w, 8, 1.0f) != 1.0f) {
            sound->SetPitch(Number(w, 8, 1.0f));
        }
        if (Number(w, 9, 0.0f) > 0.0f) {
            sound->SetFadeInTime(Number(w, 9, 0.0f));
        }
        sound->CompleteNonBlockingLoad();
        sound->Play();
    } else if (command == "memory") {
        std::vector<std::byte> data;
        if (w.size() < 4 || !ReadWhole(w[3].c_str(), data)) {
            Trace("createfailed\t%d", id);
            return;
        }
        if (!sound) {
            s_sounds[id] = std::make_unique<SESound>();
            sound = s_sounds[id].get();
        }
        std::vector<char> bytes(data.size());
        std::memcpy(bytes.data(), data.data(), data.size());
        sound->PlaySoundFromMemory(bytes.data(), static_cast<uint32_t>(bytes.size()), 0);
        sound->SetVolume(Number(w, 4, 1.0f));
        sound->Play();
    } else if (command == "watch") {
        if (sound) {
            s_watched[id] = id;
            sound->SetFinishedCallback(&Finished, &s_watched[id]);
        }
    } else if (command == "stop") {
        if (sound) {
            sound->Stop(Integer(w, 3, 1), Number(w, 4, -1.0f));
        }
    } else if (command == "volume") {
        if (sound) {
            sound->SetVolume(Number(w, 3, 1.0f));
        }
    } else if (command == "pitch") {
        if (sound) {
            sound->SetPitch(Number(w, 3, 1.0f));
        }
    } else if (command == "pos") {
        if (sound) {
            sound->Set3DPosition(C3Vector(Number(w, 3, 0.0f), Number(w, 4, 0.0f), Number(w, 5, 0.0f)));
        }
    } else if (command == "groupvol") {
        if (w.size() > 2) {
            SE2::SetChannelGroupVolume(w[2].c_str(), Number(w, 3, 1.0f));
        }
    } else if (command == "master") {
        SE2::SetMasterVolume(Number(w, 2, 1.0f));
    } else if (command == "listener") {
        const C3Vector position(Number(w, 2, 0.0f), Number(w, 3, 0.0f), Number(w, 4, 0.0f));
        const C3Vector forward(Number(w, 5, 1.0f), Number(w, 6, 0.0f), Number(w, 7, 0.0f));
        const C3Vector up(0.0f, 0.0f, 1.0f);
        const C3Vector velocity(0.0f, 0.0f, 0.0f);
        SE2::SetListenerAttributes(&position, &forward, &up, &velocity);
    } else if (command == "reverb") {
        audio::ReverbProperties reverb;
        if (w.size() > 3) {
            reverb.environment = Integer(w, 2, 0);
            reverb.room = Integer(w, 3, -1000);
            reverb.roomHF = Integer(w, 4, -100);
            reverb.decayTime = Number(w, 5, 1.49f);
            reverb.decayHFRatio = Number(w, 6, 0.83f);
            reverb.reflections = Integer(w, 7, -2602);
            reverb.reflectionsDelay = Number(w, 8, 0.007f);
            reverb.reverb = Integer(w, 9, 200);
            reverb.reverbDelay = Number(w, 10, 0.011f);
            reverb.environmentSize = Number(w, 11, 7.5f);
            reverb.environmentDiffusion = Number(w, 12, 1.0f);
        }
        SE2::EnableReverb(1);
        SE2::SetReverb(reverb);
    } else if (command == "quit") {
        Trace("quit");
        s_sounds.clear();
        SE2::ShutDown(0);
        s_trace.reset();
        std::_Exit(0);
    }
}

void Replay() {
    const uint32_t now = OsGetAsyncTimeMs() - s_scriptStart;
    while (s_scriptLine < s_script.size()) {
        const std::string& text = s_script[s_scriptLine];
        if (text.empty() || text[0] == '#') {
            s_scriptLine++;
            continue;
        }
        const std::vector<std::string> words = Split(text);
        if (static_cast<uint32_t>(std::atoi(words[0].c_str())) > now) {
            break;
        }
        s_scriptLine++;
        if (words.size() >= 2) {
            Run(words);
        }
    }
}

}

OutputChoice Output(std::string& filePath) {
    const std::string value = Env("WOW_SOUND_OUTPUT");
    if (value == "null") {
        return OutputChoice::Null;
    }
    if (value.compare(0, 4, "wav:") == 0 && value.size() > 4) {
        filePath = value.substr(4);
        return OutputChoice::File;
    }
    if (value.compare(0, 8, "devices:") == 0 && value.size() > 8) {
        s_devicesPath = value.substr(8);
        ReadDevices(true);
        return OutputChoice::StandIn;
    }
    return OutputChoice::Device;
}

uint32_t Channels() {
    const int channels = std::atoi(Env("WOW_SOUND_CHANNELS").c_str());
    return channels > 0 ? static_cast<uint32_t>(channels) : 0;
}

void Trace(const char* format, ...) {
    if (!s_traceChecked) {
        s_traceChecked = true;
        s_traceStart = OsGetAsyncTimeMs();
        const std::string path = Env("WOW_SOUND_TRACE");
        if (!path.empty()) {
            s_trace.reset(std::fopen(path.c_str(), "w"));
        }
    }
    if (!s_trace) {
        return;
    }
    va_list args;
    va_start(args, format);
    std::fprintf(s_trace.get(), "%u\t", OsGetAsyncTimeMs() - s_traceStart);
    std::vfprintf(s_trace.get(), format, args);
    std::fputc('\n', s_trace.get());
    std::fflush(s_trace.get());
    va_end(args);
}

void Poll() {
    if (!s_started) {
        s_started = true;
        const std::string audit = Env("WOW_SOUND_AUDIT");
        if (!audit.empty()) {
            Audit(audit, Env("WOW_SOUND_AUDIT_OUT"));
            std::_Exit(0);
        }
        const std::string replay = Env("WOW_SOUND_REPLAY");
        if (!replay.empty() && ReadLines(replay, s_script)) {
            s_scriptStart = OsGetAsyncTimeMs();
            s_traceStart = s_scriptStart;
            Trace("replay\t%s", replay.c_str());
        }
    }
    if (!s_devicesPath.empty() && OsGetAsyncTimeMs() - s_devicesRead >= 500) {
        ReadDevices(false);
    }
    if (!s_watched.empty() && OsGetAsyncTimeMs() - s_watchTraced >= 500) {
        s_watchTraced = OsGetAsyncTimeMs();
        for (const auto& [id, unused] : s_watched) {
            const auto sound = s_sounds.find(id);
            if (sound != s_sounds.end() && sound->second->HasSound()) {
                Trace("position\t%d\t%u\t%s", id, sound->second->GetPosition(), sound->second->IsPlaying() ? "playing" : "not playing");
            }
        }
    }
    if (!s_script.empty()) {
        Replay();
    }
}

}
