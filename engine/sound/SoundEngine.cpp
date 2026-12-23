#include "engine/sound/SoundEngine.h"
#include "engine/audio/Audio.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "engine/base/Profile.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/event/Event.h"
#include "engine/math/crandom.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/TimeManager.h"
#include "engine/sound/SoundProbe.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "GameVersion.h"

namespace {

// A sound without a place in the world plays at this level on each side.
constexpr float TwoDimensionalGain = 0.6f;
constexpr float NoValue = std::numeric_limits<float>::quiet_NaN();
constexpr int32_t MaxLoggedErrors = 200;

struct ChannelGroup {
    uint32_t hash = 0;
    int32_t parent = -1;
    float volume = 1.0f;
    float muteVolume = 1.0f;
    bool dirty = false;
};

// The decoded data of one file, shared by the sounds that play it.
struct CacheEntry {
    std::string key;
    audio::SoundId sound = 0;
    int32_t references = 0;
    // What the entry counts for in the cache: the file's size while it loads, then the size of its decoded sound.
    int64_t size = 0;
    bool measured = false;
};

enum class SoundKind {
    File,
    Memory,
};

class ArchiveFile final : public audio::FileSource {
    public:
    explicit ArchiveFile(SFileImpl* file) : m_file(file) {}
    ArchiveFile(const ArchiveFile&) = delete;
    ArchiveFile& operator=(const ArchiveFile&) = delete;

    ~ArchiveFile() override { SFileCloseFile(m_file); }

    size_t size() override { return SFileGetFileSize(m_file, nullptr); }

    size_t read(std::span<std::byte> into) override {
        uint32_t read = 0;
        SFile::SetReadFatal(false);
        SFileReadFile(m_file, into.data(), static_cast<uint32_t>(into.size()), &read, nullptr, 0);
        SFile::SetReadFatal(true);
        return read;
    }

    private:
    SFileImpl* m_file;
};

std::unique_ptr<audio::Engine> s_engine;
bool s_initialized;
bool s_reverbEnabled;
HSLOG s_log;
uint32_t s_logFlags;
int32_t s_errorCount;
bool (*s_positionCallback)(uint64_t, C3Vector*);
float (*s_volumeCallback)(SESoundUserData*);
void (*s_deviceChangeCallback)();
std::vector<ChannelGroup> s_channelGroups; // the first one is the master
std::vector<std::unique_ptr<SESoundInternal>> s_sounds; // in the order of their ids
std::vector<std::unique_ptr<CacheEntry>> s_cache; // oldest first
int64_t s_cacheBytes;
std::vector<std::string> s_outputDevices; // the first one is the system's default
std::string s_gameOutputDeviceName;
char s_noDeviceName[1];
uint32_t s_nextSoundId = 1;
uint32_t s_lastDeleteTime;
uint32_t s_lastFadeTime;
uint64_t s_starvedLogged;
uint32_t s_starvedLogTime;
std::vector<uint8_t> s_dirtyGroups;

void WriteLog(const char* text) {
    SLogWrite(s_log, "%s", text);
    DebugLog("%s\n", text);
    SLogFlush(s_log);
}

void LogError(const char* format, ...) __attribute__((format(printf, 1, 2)));

void LogError(const char* format, ...) {
    if (s_errorCount > MaxLoggedErrors) {
        return;
    }
    if (s_errorCount == MaxLoggedErrors) {
        WriteLog(" -######## TOO MANY ERRORS. NO FURTHER ERRORS WILL BE LOGGED.");
        s_errorCount++;
        return;
    }
    char text[512];
    va_list args;
    va_start(args, format);
    SStrVPrintf(text, sizeof(text), format, args);
    va_end(args);
    WriteLog(text);
    s_errorCount++;
}

void LogInitFailed(const char* reason) {
    WriteLog(" -###########################################################################################");
    SE2::Log_Write(" -######## ERROR INITIALIZING (%s). ALL GAME SOUND DISABLED.", reason);
    WriteLog(" -###########################################################################################");
}

audio::Vec3 ToVec3(const C3Vector& v) {
    return { v.x, v.y, v.z };
}

int32_t SettingValue(const char* name, int32_t fallback) {
    const CVar* setting = CVar::Lookup(name);
    return setting ? setting->m_intValue : fallback;
}

bool EndsWith(std::string_view text, std::string_view ending) {
    if (text.size() < ending.size()) {
        return false;
    }
    for (size_t i = 0; i < ending.size(); i++) {
        if (std::tolower(static_cast<unsigned char>(text[text.size() - ending.size() + i])) != ending[i]) {
            return false;
        }
    }
    return true;
}

std::string CacheKey(std::string_view filename) {
    std::string key(filename);
    for (char& c : key) {
        c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return key;
}

ChannelGroup* FindChannelGroup(const char* name, bool create, bool childOfMaster) {
    if (!s_initialized) {
        return nullptr;
    }
    const uint32_t hash = SStrHashHT(name);
    for (size_t i = 1; i < s_channelGroups.size(); i++) {
        if (s_channelGroups[i].hash == hash) {
            return &s_channelGroups[i];
        }
    }
    if (!create) {
        return nullptr;
    }
    ChannelGroup group;
    group.hash = hash;
    group.parent = childOfMaster ? 0 : -1;
    group.dirty = true;
    s_channelGroups.push_back(group);
    return &s_channelGroups.back();
}

void RefreshOutputDevices() {
    s_outputDevices.clear();
    s_outputDevices.emplace_back();
    for (std::string& name : audio::Engine::outputDevices()) {
        s_outputDevices.push_back(std::move(name));
    }
}

// The name the interface shows for a device; the first one is the system's default.
std::string OutputDeviceLabel(int32_t index) {
    if (index == 0) {
        const char* text = FrameScript_GetText("SYSTEM_DEFAULT", -1, GENDER_NOT_APPLICABLE);
        return text && *text ? text : "System Default";
    }
    return s_outputDevices[static_cast<size_t>(index)];
}

int32_t FindOutputDevice(const char* name, int32_t index) {
    const int32_t count = static_cast<int32_t>(s_outputDevices.size());
    if (!name) {
        return 0;
    }
    if (index >= 0 && index < count && OutputDeviceLabel(index) == name) {
        return index;
    }
    for (int32_t i = 0; i < count; i++) {
        if (OutputDeviceLabel(i) == name) {
            return i;
        }
    }
    return 0;
}

}

class SESoundInternal {
    public:
    uint32_t m_id = 0;
    SoundKind m_kind = SoundKind::File;
    SESound* m_handle = nullptr;
    SESoundUserData* m_userData = nullptr;
    audio::SoundId m_sound = 0;
    audio::VoiceId m_voice = 0;
    CacheEntry* m_cacheEntry = nullptr;
    std::string m_name;

    float m_volume = 1.0f;
    float m_level = 1.0f; // multiplies what is sent to the mixer
    float m_sentVolume = 0.0f;
    float m_fadeVolume = 0.0f;
    float m_fadeInTime = 0.0f;
    float m_fadeOutTime = 0.0f;
    bool m_fadingIn = false;
    bool m_fadingOut = false;
    float m_pitch = 1.0f;
    float m_panLevel = 1.0f;
    int32_t m_priority = SE2_PRIORITY_UNSET;
    int32_t m_channelGroup = 0;

    bool m_spatial = false;
    bool m_looping = false;
    bool m_reverb = true;
    bool m_streaming = false; // asked by the caller: never dropped for being inaudible
    bool m_randomStart = false;
    bool m_software = false;
    bool m_play = false;      // Play() was called
    bool m_started = false;   // the voice runs
    bool m_ended = false;     // the voice reached its end or was stopped: no longer playing, whatever was asked
    bool m_stop = false;
    bool m_loadCompleted = false;
    bool m_attachedToObject = false;
    bool m_deleting = false;
    int32_t m_deleteDelay = 500;
    uint32_t m_playTime = 0;

    C3Vector m_position { NoValue, NoValue, NoValue };
    CRange m_distanceRange { NoValue, NoValue };
    float m_coneInsideAngle = 360.0f;
    float m_coneOutsideAngle = 360.0f;
    float m_coneOutsideVolume = 1.0f;
    C3Vector m_coneOrientation { 0.0f, 0.0f, 0.0f };
    uint64_t m_objectGUID = 0;

    SESoundGroup m_loadSoundGroup = 0;
    SESoundGroup m_soundGroup = 0;

    SESound::FinishedCallback m_finishedCallback = nullptr;
    void* m_finishedParam = nullptr;
    SESound::FinishedCallback m_finishedCallback2 = nullptr;
    void* m_finishedParam2 = nullptr;
    SESound::EffectChainCallback m_effectChainCallback = nullptr;
    std::string m_effectChainName;

    static SESoundInternal* Create(SoundKind kind);
    ~SESoundInternal();

    void AttachHandle(SESound& handle) {
        this->m_handle = &handle;
        handle.m_pMySESound = this;
    }

    float GetScaledVolume() const;
    void UpdateVolume();
    void ScheduleDelete(int32_t delay);
    void Ended();
    void StopVoice();
    void CompleteLoad();
    void Play();
};

namespace {

SESoundInternal* FindSound(uint32_t id) {
    auto it = std::lower_bound(s_sounds.begin(), s_sounds.end(), id, [](const std::unique_ptr<SESoundInternal>& sound, uint32_t value) { return sound->m_id < value; });
    return it != s_sounds.end() && (*it)->m_id == id ? it->get() : nullptr;
}

void ReleaseCacheEntry(CacheEntry* entry) {
    entry->references--;
    if (entry->references > 0 || !s_engine || s_engine->soundState(entry->sound) != audio::SoundState::Failed) {
        return;
    }
    // A file that could not be read is asked again next time.
    s_engine->releaseSound(entry->sound);
    s_cacheBytes -= entry->size;
    std::erase_if(s_cache, [entry](const std::unique_ptr<CacheEntry>& other) { return other.get() == entry; });
}

// A compressed file decodes to many times its size: the cache counts what it holds, not what was read. For the
// uncompressed files, nearly all of them, the two are the same.
void MeasureCache() {
    for (const std::unique_ptr<CacheEntry>& entry : s_cache) {
        if (entry->measured) {
            continue;
        }
        const audio::SoundState state = s_engine->soundState(entry->sound);
        if (state == audio::SoundState::Loading) {
            continue;
        }
        entry->measured = true;
        if (state == audio::SoundState::Ready) {
            const audio::SoundInfo info = s_engine->soundInfo(entry->sound);
            const int64_t held = static_cast<int64_t>(info.frames) * info.channels * static_cast<int64_t>(sizeof(int16_t));
            s_cacheBytes += held - entry->size;
            entry->size = held;
        }
    }
}

void PurgeCache(bool all) {
    if (s_engine) {
        MeasureCache();
    }
    int64_t maxBytes = std::clamp(SettingValue("Sound_MaxCacheSizeInBytes", 0x1000000), 0x400000, 0x8000000);
    if (all) {
        maxBytes = -1;
    }
    if (s_cacheBytes <= maxBytes) {
        return;
    }
    std::erase_if(s_cache, [maxBytes](const std::unique_ptr<CacheEntry>& entry) {
        if (entry->references > 0 || s_cacheBytes <= maxBytes) {
            return false;
        }
        if (s_engine) {
            s_engine->releaseSound(entry->sound);
        }
        s_cacheBytes -= entry->size;
        return true;
    });
}

}

SESoundInternal* SESoundInternal::Create(SoundKind kind) {
    static CRndSeed s_seed(0xFEAFDADA);

    auto sound = std::make_unique<SESoundInternal>();
    sound->m_id = s_nextSoundId++;
    sound->m_kind = kind;
    if (kind == SoundKind::File) {
        // Sounds that end together do not all go in the same frame.
        sound->m_deleteDelay += static_cast<int32_t>(CRandom::uint32_(s_seed) & 0x1FF);
    }
    s_sounds.push_back(std::move(sound));
    return s_sounds.back().get();
}

SESoundInternal::~SESoundInternal() {
    if (this->m_handle) {
        this->m_handle->Detach();
    }
    if (this->m_voice && s_engine) {
        s_engine->stop(this->m_voice);
    }
    if (this->m_cacheEntry) {
        ReleaseCacheEntry(this->m_cacheEntry);
    } else if (this->m_sound && s_engine) {
        s_engine->releaseSound(this->m_sound);
    }
    if (this->m_userData) {
        this->m_userData->Release();
    }
}

float SESoundInternal::GetScaledVolume() const {
    if (!s_initialized || s_channelGroups.empty()) {
        return 0.0f;
    }
    float volume = this->m_volume;
    if (this->m_fadingIn || this->m_fadingOut) {
        volume *= this->m_fadeVolume;
    }
    for (int32_t group = this->m_channelGroup; group != -1; group = s_channelGroups[static_cast<size_t>(group)].parent) {
        volume *= s_channelGroups[static_cast<size_t>(group)].volume * s_channelGroups[static_cast<size_t>(group)].muteVolume;
    }
    if (s_volumeCallback) {
        volume *= s_volumeCallback(this->m_userData);
    }
    return volume;
}

void SESoundInternal::UpdateVolume() {
    if (this->m_voice) {
        this->m_sentVolume = this->GetScaledVolume();
        s_engine->setVolume(this->m_voice, this->m_sentVolume * this->m_level);
    }
}

void SESoundInternal::ScheduleDelete(int32_t delay) {
    if (delay >= 0) {
        this->m_deleteDelay = delay;
    }
    this->m_deleting = true;
}

// The voice is over: tells who asked, then the sound waits to be deleted.
void SESoundInternal::Ended() {
    SoundProbe::Trace("end\t%u", this->m_id);
    this->m_voice = 0;
    this->m_started = false;
    // Before the callbacks: they ask whether the sound still plays, and the film player waits for "no".
    this->m_ended = true;

    SESound handle;
    if (!this->m_handle) {
        this->AttachHandle(handle);
    }
    if (this->m_finishedCallback) {
        this->m_finishedCallback(this->m_handle, this->m_finishedParam);
    }
    if (this->m_finishedCallback2) {
        this->m_finishedCallback2(this->m_handle, this->m_finishedParam2);
    }
    this->ScheduleDelete(-1);
    if (this->m_handle == &handle) {
        handle.Detach();
    }
}

void SESoundInternal::StopVoice() {
    if (this->m_voice) {
        s_engine->stop(this->m_voice);
        this->Ended();
    }
}

// The data is ready: makes the voice, paused, and starts it when Play() was already called.
void SESoundInternal::CompleteLoad() {
    this->m_loadCompleted = true;

    if (this->m_stop) {
        this->ScheduleDelete(0);
        return;
    }

    audio::VoiceParams params;
    params.spatial = this->m_spatial;
    params.looping = this->m_looping;
    params.reverb = this->m_reverb;
    params.pitch = this->m_pitch;
    if (this->m_priority != SE2_PRIORITY_DEFAULT && this->m_priority >= 0 && this->m_priority <= SE2_PRIORITY_MAX) {
        params.priority = this->m_priority;
    }
    if (!std::isnan(this->m_position.x)) {
        params.position = ToVec3(this->m_position);
    }
    if (!std::isnan(this->m_distanceRange.l) && !std::isnan(this->m_distanceRange.h)) {
        params.minDistance = this->m_distanceRange.l;
        params.maxDistance = this->m_distanceRange.h;
    }
    if (this->m_software && (this->m_coneOrientation.x != 0.0f || this->m_coneOrientation.y != 0.0f || this->m_coneOrientation.z != 0.0f)) {
        params.coneInsideAngle = this->m_coneInsideAngle;
        params.coneOutsideAngle = this->m_coneOutsideAngle;
        params.coneOutsideVolume = this->m_coneOutsideVolume;
        params.coneDirection = ToVec3(this->m_coneOrientation);
    }
    // Until it has played for a moment a sound counts against the limit of the sounds that start, so that a burst
    // of the same sound does not cut the ones already heard.
    params.limit = this->m_loadSoundGroup ? this->m_loadSoundGroup : this->m_soundGroup;
    params.volume = 0.0f;

    this->m_voice = s_engine->createVoice(this->m_sound, params);
    if (!this->m_voice) {
        // No data, or the limit of its kind refused it.
        if (s_engine->soundState(this->m_sound) != audio::SoundState::Ready) {
            LogError("##### ERROR starting a sound! Aborting this sound! %s", this->m_name.c_str());
        }
        this->ScheduleDelete(0);
        return;
    }

    if (this->m_panLevel != 1.0f) {
        s_engine->setSpatialBlend(this->m_voice, this->m_panLevel);
    }
    this->UpdateVolume();

    if (this->m_effectChainCallback) {
        SESound handle;
        const bool temporary = !this->m_handle;
        if (temporary) {
            this->AttachHandle(handle);
        }
        this->m_effectChainCallback(this->m_handle, this->m_effectChainName.c_str());
        if (temporary && this->m_handle == &handle) {
            handle.Detach();
        }
    }

    if (this->m_play) {
        this->Play();
    }
}

void SESoundInternal::Play() {
    if (this->m_kind == SoundKind::File && this->m_randomStart && this->m_looping) {
        // A looping sound starts somewhere in its first half, so that two of them do not beat together.
        const uint64_t half = s_engine->voiceSoundInfo(this->m_voice).frames / 2;
        if (half > 0 && half <= std::numeric_limits<uint32_t>::max()) {
            s_engine->seek(this->m_voice, CRandom::dice_(static_cast<uint32_t>(half), g_rndSeed));
        }
    }

    if (this->m_fadeInTime > 0.0f) {
        this->m_fadingOut = false;
        this->m_fadingIn = true;
    } else {
        this->m_fadeVolume = 1.0f;
    }

    this->UpdateVolume();
    s_engine->setPaused(this->m_voice, false);
    if (!this->m_started) {
        this->m_playTime = OsGetAsyncTimeMs();
    }
    this->m_started = true;
}

namespace {

void ProcessDeleteList(bool force) {
    const uint32_t now = OsGetAsyncTimeMs();
    const int32_t elapsed = static_cast<int32_t>(now - s_lastDeleteTime);
    s_lastDeleteTime = now;

    // A sound's user data may ask for other sounds while it goes: take them out of the list first.
    std::vector<std::unique_ptr<SESoundInternal>> gone;
    for (std::unique_ptr<SESoundInternal>& sound : s_sounds) {
        if (!sound->m_deleting && !force) {
            continue;
        }
        sound->m_deleteDelay -= elapsed;
        if (force || sound->m_deleteDelay <= 0) {
            gone.push_back(std::move(sound));
        }
    }
    if (!gone.empty()) {
        std::erase(s_sounds, nullptr);
    }
}

void ProcessFades() {
    const uint32_t now = OsGetAsyncTimeMs();
    const int32_t elapsed = static_cast<int32_t>(now - s_lastFadeTime);
    s_lastFadeTime = now;
    if (elapsed < 0) {
        return;
    }
    const float seconds = static_cast<float>(elapsed) * 0.001f;

    // A group whose volume changed, and every group under it.
    s_dirtyGroups.assign(s_channelGroups.size(), 0);
    for (size_t i = 0; i < s_channelGroups.size(); i++) {
        if (s_channelGroups[i].dirty) {
            s_channelGroups[i].dirty = false;
            s_dirtyGroups[i] = 1;
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < s_channelGroups.size(); i++) {
            const int32_t parent = s_channelGroups[i].parent;
            if (!s_dirtyGroups[i] && parent >= 0 && s_dirtyGroups[static_cast<size_t>(parent)]) {
                s_dirtyGroups[i] = 1;
                changed = true;
            }
        }
    }

    for (size_t i = 0; i < s_sounds.size(); i++) {
        SESoundInternal* sound = s_sounds[i].get();
        sound->UpdateVolume();

        if (sound->m_fadingOut) {
            if (sound->m_fadeOutTime <= 0.0f || (sound->m_fadeVolume -= seconds / sound->m_fadeOutTime) < 0.0f) {
                sound->m_fadeVolume = 0.0f;
            }
            if (sound->m_fadeVolume == 0.0f) {
                sound->m_fadingOut = false;
                SESound handle;
                if (!sound->m_handle) {
                    sound->AttachHandle(handle);
                }
                sound->m_handle->Stop(1, -1.0f);
            }
        } else if (sound->m_fadingIn) {
            sound->m_fadeVolume = std::min(sound->m_fadeVolume + seconds / sound->m_fadeInTime, 1.0f);
            sound->UpdateVolume();
            if (sound->m_fadeVolume == 1.0f) {
                sound->m_fadingIn = false;
            }
        } else if (static_cast<size_t>(sound->m_channelGroup) < s_dirtyGroups.size() && s_dirtyGroups[static_cast<size_t>(sound->m_channelGroup)]) {
            sound->UpdateVolume();
        }
    }
}

void UpdateObjectPositions() {
    if (!s_positionCallback) {
        return;
    }
    for (size_t i = 0; i < s_sounds.size(); i++) {
        SESoundInternal* sound = s_sounds[i].get();
        if (!sound->m_attachedToObject) {
            continue;
        }
        C3Vector position;
        if (s_positionCallback(sound->m_objectGUID, &position)) {
            sound->m_position = position;
            if (sound->m_voice) {
                s_engine->setPosition(sound->m_voice, ToVec3(position));
            }
        } else {
            sound->m_attachedToObject = false;
        }
    }
}

// Starts the sounds whose data arrived, drops those whose data could not be read.
void ProcessLoads() {
    for (size_t i = 0; i < s_sounds.size(); i++) {
        SESoundInternal* sound = s_sounds[i].get();
        if (sound->m_loadCompleted || sound->m_deleting || sound->m_kind != SoundKind::File) {
            continue;
        }
        switch (s_engine->soundState(sound->m_sound)) {
            case audio::SoundState::Ready:
                sound->CompleteLoad();
                break;
            case audio::SoundState::Failed:
                sound->m_loadCompleted = true;
                LogError("##### ERROR reading a sound! Aborting this sound! %s", sound->m_name.c_str());
                sound->ScheduleDelete(0);
                break;
            case audio::SoundState::Loading:
                break;
        }
    }
}

void ProcessEndedVoices() {
    s_engine->update();
    // Copied: a callback may start sounds, which may ask the engine again.
    const std::span<const audio::Event> events = s_engine->events();
    const std::vector<audio::Event> ended(events.begin(), events.end());
    for (const audio::Event& event : ended) {
        if (event.kind != audio::EventKind::VoiceEnded) {
            continue;
        }
        for (size_t i = 0; i < s_sounds.size(); i++) {
            if (s_sounds[i]->m_voice == event.voice) {
                s_sounds[i]->Ended();
                break;
            }
        }
    }
}

// A short sound nobody can hear is not worth a voice: once its first moments are over it is dropped.
void DropInaudibleSounds() {
    const uint32_t now = OsGetAsyncTimeMs();
    const uint32_t window = static_cast<uint32_t>(SettingValue("Sound_VirtualPlayWindow", 400));

    for (size_t i = 0; i < s_sounds.size(); i++) {
        SESoundInternal* sound = s_sounds[i].get();
        if (sound->m_kind != SoundKind::File || !sound->m_loadCompleted || !sound->m_voice) {
            continue;
        }
        const audio::VoiceStatus status = s_engine->status(sound->m_voice);
        // Not heard yet is not unheard: the mixer must have taken the voice once.
        const bool inaudible = sound->m_started && status.mixed && !status.audible;

        if ((sound->m_priority == SE2_PRIORITY_DEFAULT || sound->m_priority == SE2_PRIORITY_UNSET) && sound->m_started && status.audible && !sound->m_looping) {
            // What is heard now is kept before what starts.
            sound->m_priority = SE2_PRIORITY_PLAYING;
            s_engine->setPriority(sound->m_voice, SE2_PRIORITY_PLAYING);
        }

        // The window runs from the start of the voice, not from the arrival of its data.
        if (!sound->m_streaming && sound->m_started && now - sound->m_playTime > window) {
            if (sound->m_loadSoundGroup) {
                s_engine->setLimit(sound->m_voice, sound->m_soundGroup);
                sound->m_loadSoundGroup = 0;
            }
            if (inaudible) {
                sound->StopVoice();
            }
        }
    }
}

int32_t CreateFileSound(SESound* handle, const char* filename, bool spatial, bool looping, SESoundGroup loadSoundGroup, SESoundGroup soundGroup, bool randomStart, int32_t priority, bool reverb, bool streaming, bool software, float coneInsideAngle, float coneOutsideAngle, float coneOutsideVolume, const C3Vector* coneOrientation) {
    if (!handle || !filename || !*filename) {
        return 0;
    }

    handle->Stop(1, -1.0f);

    SESoundInternal* sound = SESoundInternal::Create(SoundKind::File);
    sound->m_name = filename;
    sound->m_spatial = spatial;
    sound->m_looping = looping;
    sound->m_reverb = reverb;
    sound->m_streaming = streaming;
    sound->m_randomStart = randomStart;
    sound->m_software = software;
    sound->m_priority = priority;
    sound->m_coneInsideAngle = coneInsideAngle;
    sound->m_coneOutsideAngle = coneOutsideAngle;
    sound->m_coneOutsideVolume = coneOutsideVolume;
    if (coneOrientation) {
        sound->m_coneOrientation = *coneOrientation;
    }
    sound->m_soundGroup = soundGroup;
    sound->m_loadSoundGroup = streaming ? 0 : loadSoundGroup;
    sound->AttachHandle(*handle);

    // MP3 files are music: always decoded while they play.
    bool whole = !EndsWith(filename, ".mp3");
    const std::string key = CacheKey(filename);

    if (whole) {
        for (const std::unique_ptr<CacheEntry>& entry : s_cache) {
            if (entry->key == key) {
                entry->references++;
                sound->m_cacheEntry = entry.get();
                sound->m_sound = entry->sound;
                SoundProbe::Trace("create\t%u\t%s\t%s\t%s\tsample", sound->m_id, filename, spatial ? "3d" : "2d", looping ? "loop" : "once");
                return 1;
            }
        }
    }

    SFileImpl* file = nullptr;
    if (!SFile::OpenEx(nullptr, filename, 1, &file)) {
        DebugLog("Sound file not found: %s\n", filename);
        sound->ScheduleDelete(0);
        return 0;
    }

    const uint32_t fileSize = SFileGetFileSize(file, nullptr);
    const uint32_t maxWholeSize = static_cast<uint32_t>(std::clamp(SettingValue("Sound_MaxCacheableSizeInBytes", 0x100000), 0, 0x200000));
    if (fileSize > maxWholeSize) {
        whole = false;
    }

    sound->m_sound = s_engine->loadSound(std::make_unique<ArchiveFile>(file), whole ? audio::LoadKind::Decoded : audio::LoadKind::Streamed, filename);

    if (whole) {
        auto entry = std::make_unique<CacheEntry>();
        entry->key = key;
        entry->sound = sound->m_sound;
        entry->references = 1;
        entry->size = fileSize;
        s_cacheBytes += entry->size;
        sound->m_cacheEntry = entry.get();
        s_cache.push_back(std::move(entry));
    }

    SoundProbe::Trace("create\t%u\t%s\t%s\t%s\t%s", sound->m_id, filename, spatial ? "3d" : "2d", looping ? "loop" : "once", whole ? "sample" : "stream");
    return 1;
}

}

void SE2::Log_Write(const char* format, ...) {
    char text[512] = "";
    va_list args;
    va_start(args, format);
    SStrVPrintf(text, sizeof(text), format, args);
    va_end(args);
    WriteLog(text);
}

SESoundUserData::~SESoundUserData() = default;

void SESoundUserData::Release() {
}

SECaptureCallbacks::~SECaptureCallbacks() = default;

SEStreamCallbacks::~SEStreamCallbacks() = default;

void SEStreamCallbacks::Delete() {
}

void SEStreamCallbacks::DiscardSamples(uint32_t position, uint32_t count) {
    float buffer[1024];
    while (count > 0) {
        const uint32_t samples = std::min<uint32_t>(count, 1024);
        this->GetSamples(position, samples, buffer);
        position += samples;
        count -= samples;
    }
}

SESound::SESound() : m_pMySESound(nullptr) {
}

SESound::~SESound() {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_handle = nullptr;
        // A loop nobody holds any more would play for ever.
        if (this->IsLooping()) {
            this->Stop(0, 0.5f);
        }
    }
    this->m_pMySESound = nullptr;
}

void SESound::Detach() {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_handle = nullptr;
        this->m_pMySESound = nullptr;
    }
}

void SESound::SetUserData(SESoundUserData* pUserData) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_userData = pUserData;
    }
}

SESoundUserData* SESound::GetUserData() {
    return this->m_pMySESound ? this->m_pMySESound->m_userData : nullptr;
}

uint32_t SESound::GetID() {
    return this->m_pMySESound ? this->m_pMySESound->m_id : 0;
}

void SESound::SetFadeInTime(float seconds) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_fadeInTime = seconds;
    }
}

void SESound::SetFadeOutTime(float seconds) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_fadeOutTime = seconds;
    }
}

// In milliseconds.
uint32_t SESound::GetPosition() {
    if (!this->m_pMySESound || !this->m_pMySESound->m_voice) {
        return 0;
    }
    const uint32_t rate = s_engine->voiceSoundInfo(this->m_pMySESound->m_voice).sampleRate;
    return rate ? static_cast<uint32_t>(s_engine->status(this->m_pMySESound->m_voice).frame * 1000 / rate) : 0;
}

void SESound::SetPosition(uint32_t position) {
    if (this->m_pMySESound && this->m_pMySESound->m_voice) {
        const uint64_t rate = s_engine->voiceSoundInfo(this->m_pMySESound->m_voice).sampleRate;
        s_engine->seek(this->m_pMySESound->m_voice, position * rate / 1000);
    }
}

void SESound::SetFinishedCallback(FinishedCallback callback, void* param) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_finishedCallback = callback;
        this->m_pMySESound->m_finishedParam = param;
    }
}

void SESound::SetFinishedCallback2(FinishedCallback callback, void* param) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_finishedCallback2 = callback;
        this->m_pMySESound->m_finishedParam2 = param;
    }
}

void SESound::SetAttachCustomDSPChainCallback(EffectChainCallback fpCallback, const char* pszCustomDSPChainName) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_effectChainCallback = fpCallback;
        this->m_pMySESound->m_effectChainName = pszCustomDSPChainName ? pszCustomDSPChainName : "";
    }
}

bool SESound::IsPlaying() {
    if (!this->m_pMySESound) {
        return false;
    }
    // Asked to play and not over: also true while the data loads. False from the moment the voice ended, inside
    // the "finished" functions too.
    return !this->m_pMySESound->m_ended && (this->m_pMySESound->m_voice || this->m_pMySESound->m_play);
}

void SESound::SetPitch(float pitch) {
    if (!this->m_pMySESound) {
        return;
    }
    this->m_pMySESound->m_pitch = pitch;
    if (this->m_pMySESound->m_voice) {
        s_engine->setPitch(this->m_pMySESound->m_voice, pitch);
    }
}

void SESound::Set3DPanLevel(float level) {
    if (this->m_pMySESound && this->m_pMySESound->m_voice) {
        this->m_pMySESound->m_panLevel = level;
        s_engine->setSpatialBlend(this->m_pMySESound->m_voice, level);
    }
}

void SESound::Set3DMinMaxDistance(float minDistance, float maxDistance) {
    if (!this->m_pMySESound) {
        return;
    }
    this->m_pMySESound->m_distanceRange.l = minDistance;
    this->m_pMySESound->m_distanceRange.h = maxDistance;
    if (this->m_pMySESound->m_voice) {
        s_engine->setDistances(this->m_pMySESound->m_voice, minDistance, maxDistance);
    }
}

void SESound::Set3DPosition(const C3Vector& position) {
    if (!this->m_pMySESound) {
        return;
    }
    this->m_pMySESound->m_position = position;
    if (this->m_pMySESound->m_voice) {
        s_engine->setPosition(this->m_pMySESound->m_voice, ToVec3(position));
    }
}

void SESound::FadeInNow() {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_fadingOut = false;
        this->m_pMySESound->m_fadingIn = true;
    }
}

void SESound::FadeOutNow() {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_fadingIn = false;
        this->m_pMySESound->m_fadingOut = true;
    }
}

bool SESound::Is3D() {
    return this->m_pMySESound && this->m_pMySESound->m_spatial;
}

bool SESound::IsLooping() {
    return this->m_pMySESound && this->m_pMySESound->m_looping;
}

void SESound::SetVolume(float volume) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_volume = std::clamp(volume, 0.0f, 1.0f);
        this->m_pMySESound->UpdateVolume();
    }
}

// Stops at once, or with the fade out when there is one and immediate is not asked. A negative fadeOutTime keeps
// the one set before. The handle no longer names the sound afterwards.
void SESound::Stop(int32_t immediate, float fadeOutTime) {
    SESoundInternal* sound = this->m_pMySESound;
    if (!sound) {
        return;
    }
    if (fadeOutTime >= 0.0f) {
        sound->m_fadeOutTime = fadeOutTime;
    }
    SoundProbe::Trace("stop\t%u\t%d\t%.3f", sound->m_id, immediate, sound->m_fadeOutTime);

    if (immediate || !(sound->m_fadeOutTime > 0.0f)) {
        sound->m_stop = true;
        sound->StopVoice();
    } else {
        this->FadeOutNow();
    }
    this->Detach();
}

void SESound::Play() {
    SESoundInternal* sound = this->m_pMySESound;
    if (!sound) {
        return;
    }
    SoundProbe::Trace("play\t%u\t%.3f", sound->m_id, sound->m_volume);
    sound->UpdateVolume();
    sound->m_play = true;
    if (sound->m_voice) {
        sound->Play();
    }
}

void SESound::AttachToObject(uint64_t guid) {
    if (this->m_pMySESound) {
        this->m_pMySESound->m_objectGUID = guid;
        this->m_pMySESound->m_attachedToObject = true;
    }
}

void SESound::SetChannelGroup(const char* name, bool childOfMaster) {
    if (s_initialized && this->m_pMySESound && name) {
        const ChannelGroup* group = FindChannelGroup(name, true, childOfMaster);
        this->m_pMySESound->m_channelGroup = static_cast<int32_t>(group - s_channelGroups.data());
        this->m_pMySESound->UpdateVolume();
    }
}

// Starts the sound now when its data is already there, without waiting for the next frame.
void SESound::CompleteNonBlockingLoad() {
    SESoundInternal* sound = this->m_pMySESound;
    if (sound && sound->m_kind == SoundKind::File && !sound->m_loadCompleted && !sound->m_deleting && s_engine->soundState(sound->m_sound) == audio::SoundState::Ready) {
        sound->CompleteLoad();
    }
}

int32_t SESound::Create2D(const char* pszFilename, int32_t looping, SESoundGroup loadSoundGroup, SESoundGroup soundGroup, bool randomStart, bool streaming, int32_t reverb, int32_t priority, uint32_t decodeBufferSize) {
    static_cast<void>(decodeBufferSize);
    if (!s_initialized) {
        return 0;
    }
    return CreateFileSound(this, pszFilename, false, looping != 0, loadSoundGroup, soundGroup, randomStart, priority, reverb != 0, streaming, false, 360.0f, 360.0f, 1.0f, nullptr);
}

int32_t SESound::Create3D(const char* pszFilename, int32_t looping, SESoundGroup loadSoundGroup, SESoundGroup soundGroup, bool randomStart, bool streaming, int32_t priority, int32_t software, float coneInsideAngle, float coneOutsideAngle, float coneOutsideVolume, const C3Vector* coneOrientation) {
    if (!s_initialized) {
        return 0;
    }
    return CreateFileSound(this, pszFilename, true, looping != 0, loadSoundGroup, soundGroup, randomStart, priority, true, streaming, software != 0, coneInsideAngle, coneOutsideAngle, coneOutsideVolume, coneOrientation);
}

// The sound of a film: the bytes of its sound track, played at full level. The voice exists at once, paused, so
// that the caller can place it before it starts.
void SESound::PlaySoundFromMemory(const char* data, uint32_t length, int32_t chatSystem) {
    if (!s_initialized || chatSystem || !data || !length) {
        return;
    }
    this->Stop(1, -1.0f);

    std::vector<std::byte> bytes(length);
    std::memcpy(bytes.data(), data, length);
    const audio::SoundId loaded = s_engine->loadSound(std::move(bytes), audio::LoadKind::Streamed, "");
    // The caller wants a sound it can start now: this waits for the file's header to be read, and for a format that
    // does not tell its length, for the whole of it to be counted.
    s_engine->waitForSound(loaded);

    audio::VoiceParams params;
    params.volume = 0.0f;
    // As films always played: in the front left and right speakers only, also when the device has others.
    params.frontOnly = true;
    const audio::VoiceId voice = s_engine->createVoice(loaded, params);
    if (!voice) {
        LogError("##### ERROR reading a sound from memory (%u bytes)", length);
        s_engine->releaseSound(loaded);
        return;
    }

    SESoundInternal* sound = SESoundInternal::Create(SoundKind::Memory);
    sound->m_name = "<memory>";
    sound->m_sound = loaded;
    sound->m_voice = voice;
    sound->m_level = 1.0f / TwoDimensionalGain;
    sound->m_loadCompleted = true;
    sound->AttachHandle(*this);
    SoundProbe::Trace("create\t%u\t<memory %u bytes>\t2d\tonce\tstream", sound->m_id, length);
}

void SESound::CreateChatSound(SEStreamCallbacks* callbacks, int32_t chatSystem) {
    static_cast<void>(callbacks);
    static_cast<void>(chatSystem);
}

SESound* SE2::GetSoundFromID(uint32_t id, int32_t* created) {
    *created = 0;
    SESoundInternal* sound = FindSound(id);
    if (!sound) {
        return nullptr;
    }
    if (!sound->m_handle) {
        // The caller owns this handle and deletes it.
        SESound* handle = new (SMemAlloc(sizeof(SESound), __FILE__, __LINE__, 0)) SESound();
        sound->AttachHandle(*handle);
        *created = 1;
    }
    return sound->m_handle;
}

int32_t SE2::GetChannelInfo(bool fadingOnly, SEChannelInfo* info, int32_t maxCount, int32_t playing, int32_t isVirtual, int32_t loading, int32_t other, uint32_t* hardwareCount, uint32_t* softwareCount, uint32_t* virtualCount, uint32_t* loadingCount, uint32_t* otherCount) {
    static_cast<void>(other);
    if (!info || maxCount <= 0) {
        return 0;
    }

    *hardwareCount = 0;
    *softwareCount = 0;
    *virtualCount = 0;
    *loadingCount = 0;
    *otherCount = 0;

    const audio::Vec3 listener = s_initialized ? s_engine->listenerPosition() : audio::Vec3 {};
    int32_t count = 0;

    for (const std::unique_ptr<SESoundInternal>& sound : s_sounds) {
        *info = SEChannelInfo {};
        info->m_looping = sound->m_looping;
        info->m_userData = sound->m_userData;
        info->m_fadingIn = sound->m_fadingIn;
        info->m_fadingOut = sound->m_fadingOut;
        info->m_fadeVolume = sound->m_fadeVolume;
        info->m_is3D = sound->m_spatial;

        int32_t include;
        if (sound->m_voice && s_engine) {
            const audio::VoiceStatus status = s_engine->status(sound->m_voice);
            info->m_audibility = status.audibility;
            info->m_channelFadeVolume = 1.0f;
            if (sound->m_spatial) {
                info->m_panLevel = sound->m_panLevel;
                if (!std::isnan(sound->m_position.x)) {
                    info->m_position = sound->m_position;
                }
                const float dx = listener.x - info->m_position.x;
                const float dy = listener.y - info->m_position.y;
                const float dz = listener.z - info->m_position.z;
                info->m_distanceSquared = dx * dx + dy * dy + dz * dz;
                if (!std::isnan(sound->m_distanceRange.l) && !std::isnan(sound->m_distanceRange.h)) {
                    info->m_distanceRange = sound->m_distanceRange;
                } else {
                    info->m_distanceRange.l = 1.0f;
                    info->m_distanceRange.h = 10000.0f;
                }
            }
            info->m_volume = sound->m_sentVolume;
            info->m_priority = sound->m_priority == SE2_PRIORITY_UNSET ? SE2_PRIORITY_DEFAULT : sound->m_priority;
            info->m_cached = sound->m_cacheEntry != nullptr;

            if (sound->m_started && !status.audible) {
                (*virtualCount)++;
                info->m_state = SECHANNELSTATE_VIRTUAL;
                include = isVirtual;
            } else {
                (*softwareCount)++;
                info->m_state = SECHANNELSTATE_PLAYING;
                include = playing;
            }
        } else {
            (*loadingCount)++;
            info->m_state = SECHANNELSTATE_LOADING;
            include = loading;
        }

        if (!include) {
            continue;
        }
        if (sound->m_voice && fadingOnly && !info->m_fadingIn && !info->m_fadingOut) {
            continue;
        }

        count++;
        info++;
        if (count == maxCount) {
            break;
        }
    }

    return count;
}

int32_t SE2::GetChannelInfo(SEChannelInfo* info, int32_t maxCount, int32_t playing, int32_t isVirtual, int32_t loading, int32_t other, uint32_t* hardwareCount, uint32_t* softwareCount, uint32_t* virtualCount, uint32_t* loadingCount, uint32_t* otherCount) {
    return SE2::GetChannelInfo(false, info, maxCount, playing, isVirtual, loading, other, hardwareCount, softwareCount, virtualCount, loadingCount, otherCount);
}

namespace {

// A gap in what the device was given is heard as a crackle. Said in the log when it happens, at most every ten
// seconds, with the way the mixing thread runs.
void LogStarvation() {
    const uint32_t now = OsGetAsyncTimeMs();
    if (now - s_starvedLogTime < 10000) {
        return;
    }
    s_starvedLogTime = now;
    const uint64_t starved = s_engine->stats().starvedFrames;
    if (starved != s_starvedLogged) {
        const uint64_t recent = starved - s_starvedLogged;
        s_starvedLogged = starved;
        SE2::Log_Write(" - The output device lacked %u frames (%u ms) in the last ten seconds, %u since the start; mixing thread: %s", static_cast<uint32_t>(recent), static_cast<uint32_t>(recent * 1000 / s_engine->sampleRate()), static_cast<uint32_t>(starved), s_engine->mixingPriority());
    }
}

}

int32_t SE2::HeartBeat(const void* data, void* param) {
    PROFILE_ZONE_N("Sound heartbeat");
    static_cast<void>(data);
    static_cast<void>(param);

    if (!s_initialized) {
        return 1;
    }

    ProcessDeleteList(false);
    PurgeCache(false);
    ProcessFades();
    UpdateObjectPositions();
    ProcessLoads();
    ProcessEndedVoices();
    DropInaudibleSounds();

    LogStarvation();

    const bool layoutChanged = s_engine->deviceLayoutChanged();
    if (layoutChanged) {
        // The device has other speakers than the ones mixed for. The sound is started again as for a device that
        // went away: the handler does that for a device whose name it does not find.
        WriteLog(" - The output device changed its channels");
        s_gameOutputDeviceName.clear();
    }
    if (s_engine->devicesChanged() || layoutChanged) {
        RefreshOutputDevices();
        SE2::Log_Write(" - The output devices changed: %d now", static_cast<int32_t>(s_outputDevices.size()) - 1);
        if (s_deviceChangeCallback) {
            // May shut the sound down and start it again before it returns.
            s_deviceChangeCallback();
        }
        if (!s_initialized) {
            return 1;
        }
    }

    SoundProbe::Poll();
    return 1;
}

void SE2::UnregisterHeartBeat() {
    EventUnregister(EVENT_ID_POLL, SE2::HeartBeat);
}

void SE2::LockSoundList() {
}

void SE2::UnlockSoundList() {
}

void SE2::StopAllSounds(int32_t restart) {
    static_cast<void>(restart);
    if (!s_engine) {
        return;
    }
    for (size_t i = 0; i < s_sounds.size(); i++) {
        s_sounds[i]->m_stop = true;
        s_sounds[i]->StopVoice();
    }
    ProcessDeleteList(true);
    SE2::HeartBeat(nullptr, nullptr);
}

void SE2::StopAllSounds(const char* channelGroup, float fadeOutTime) {
    if (!s_initialized || !channelGroup) {
        return;
    }
    const ChannelGroup* group = FindChannelGroup(channelGroup, false, false);
    if (!group) {
        return;
    }
    const int32_t index = static_cast<int32_t>(group - s_channelGroups.data());
    for (const std::unique_ptr<SESoundInternal>& sound : s_sounds) {
        if (sound->m_channelGroup == index) {
            sound->m_fadeOutTime = fadeOutTime;
            sound->m_fadingIn = false;
            sound->m_fadingOut = true;
        }
    }
}

int32_t SE2::Init(int32_t maxChannels, bool (*positionCallback)(uint64_t, C3Vector*), int32_t enableReverb, int32_t enableSoftwareHRTF, int32_t* numChannels, int32_t* outputDriverIndex, const char* outputDriverName, float (*volumeCallback)(SESoundUserData*), int32_t restart) {
    // Every sound is mixed by the engine itself, the same way: the old library's choice of a mixer for the sounds
    // behind the listener has nothing to choose between.
    static_cast<void>(maxChannels);
    static_cast<void>(enableSoftwareHRTF);

    s_initialized = false;
    s_cacheBytes = 0;
    s_gameOutputDeviceName.clear();

    OsCreateDirectory("Logs", 0);
    SLogCreate("Logs\\SESound.log", s_logFlags, &s_log);
    s_logFlags |= SLOG_FLAG_APPEND;

    if (!restart) {
        SE2::Log_Write("=> Version %s (%s) %s", GAME_VERSION, GAME_BUILD_STRING, GAME_BUILD_DATE);
    }
    WriteLog(" ");
    WriteLog("=> Setting up Game Sound:");

    s_reverbEnabled = enableReverb != 0;
    SE2::Log_Write(" - Reverb is %s", enableReverb ? "ENABLED" : "DISABLED");

    // First: it may replace the computer's devices by a list of its own.
    std::string outputPath;
    const SoundProbe::OutputChoice choice = SoundProbe::Output(outputPath);

    RefreshOutputDevices();
    SE2::Log_Write(" - %d Output drivers detected", static_cast<int32_t>(s_outputDevices.size()) - 1);
    for (size_t i = 1; i < s_outputDevices.size(); i++) {
        SE2::Log_Write(" --- [%d] %s", static_cast<int32_t>(i), s_outputDevices[i].c_str());
    }

    audio::Config config;
    config.twoDimensionalGain = TwoDimensionalGain;
    config.rolloffScale = 4.0f;

    switch (choice) {
        case SoundProbe::OutputChoice::Null:
            config.output = audio::OutputKind::Null;
            config.channels = SoundProbe::Channels();
            WriteLog(" - Output: none (asked by the environment)");
            break;
        case SoundProbe::OutputChoice::File:
            config.output = audio::OutputKind::File;
            config.filePath = outputPath;
            config.channels = SoundProbe::Channels();
            SE2::Log_Write(" - Output: file %s (asked by the environment)", outputPath.c_str());
            break;
        case SoundProbe::OutputChoice::StandIn:
            WriteLog(" - Output: stand-in devices that drop the sound (asked by the environment)");
            break;
        case SoundProbe::OutputChoice::Device:
            break;
    }

    *outputDriverIndex = FindOutputDevice(outputDriverName, *outputDriverIndex);
    if (*outputDriverIndex > 0) {
        config.deviceName = s_outputDevices[static_cast<size_t>(*outputDriverIndex)];
    }

    *numChannels = std::clamp(*numChannels, 12, 128);
    config.audibleVoices = static_cast<uint32_t>(*numChannels);
    SE2::Log_Write(" - Using %d channels.", *numChannels);

    // 0 lets the engine choose how much sound it keeps ready ahead of the device; 4 to 10 ask for that many blocks
    // of 1,024 frames at 48,000 Hz, as the setting always meant.
    const int32_t bufferBlocks = SettingValue("Sound_DSPBufferSize", 0);
    if (bufferBlocks >= 4 && bufferBlocks <= 10) {
        config.queueMilliseconds = static_cast<uint32_t>(bufferBlocks) * 1024 * 1000 / 48000;
        SE2::Log_Write(" - DSPBufferSize = %d (%u ms)", bufferBlocks, config.queueMilliseconds);
    } else {
        WriteLog(" - DSPBufferSize = AUTO DETECT");
    }

    s_engine = audio::Engine::create(config);
    s_starvedLogged = 0;
    s_starvedLogTime = OsGetAsyncTimeMs();
    if (s_engine->deviceFailed()) {
        // The game's sound goes on without an output: sounds are made, play and end at the pace of the clock, so
        // nothing that waits for a sound waits for ever, and the engine watches for a device. When one appears the
        // device change handler starts the sound again on it.
        WriteLog(" -###########################################################################################");
        SE2::Log_Write(" -######## %s. GAME SOUND IS NOT HEARD UNTIL A DEVICE APPEARS.", s_outputDevices.size() < 2 ? "NO OUTPUT DEVICE" : "THE OUTPUT DEVICE COULD NOT BE OPENED");
        WriteLog(" -###########################################################################################");
    } else {
        s_gameOutputDeviceName = s_engine->deviceName();
        SE2::Log_Write(" - Using [%d] %s for Game Output, %u Hz, %u channels", *outputDriverIndex, s_gameOutputDeviceName.c_str(), s_engine->sampleRate(), s_engine->channels());
    }

    s_positionCallback = positionCallback;
    s_volumeCallback = volumeCallback;

    if (s_channelGroups.empty()) {
        ChannelGroup master;
        master.hash = SStrHashHT("<master>");
        s_channelGroups.push_back(master);
    }

    s_lastDeleteTime = OsGetAsyncTimeMs();
    s_lastFadeTime = s_lastDeleteTime;
    s_initialized = true;
    EventRegister(EVENT_ID_POLL, SE2::HeartBeat);

    WriteLog("=> Game Sound is ready.");
    WriteLog(" ");
    return 1;
}

int32_t SE2::IsInitialized() {
    return s_initialized;
}

void SE2::ShutDown(int32_t restart) {
    WriteLog(" ");
    WriteLog("=> Shutting Down Game Sound");

    s_initialized = false;
    s_sounds.clear();
    PurgeCache(true);
    s_cache.clear();
    s_cacheBytes = 0;
    if (!restart) {
        s_channelGroups.clear();
    }
    s_engine.reset();

    WriteLog("=> Done Shutting Down Game Sound");
    SLogFlush(s_log);
    SLogClose(s_log);
}

SEEffectChain SE2::CreateChannelGroup(const char* name) {
    static_cast<void>(name);
    return s_engine ? s_engine->createBus() : 0;
}

void SE2::DestroyChannelGroup(SEEffectChain chain) {
    if (s_engine && chain) {
        s_engine->destroyBus(chain);
    }
}

void SE2::SetEffectChainVolume(SEEffectChain chain, float volume) {
    if (s_engine && chain) {
        s_engine->setBusVolume(chain, volume);
    }
}

int32_t SE2::GetChannelGroupNumChannels(SEEffectChain chain) {
    return s_engine && chain ? static_cast<int32_t>(s_engine->busVoiceCount(chain)) : 0;
}

void SE2::AddSoundToEffectChain(SESound* sound, SEEffectChain chain) {
    if (s_engine && sound && sound->m_pMySESound && sound->m_pMySESound->m_voice) {
        s_engine->setBus(sound->m_pMySESound->m_voice, chain);
    }
}

SEEffect SE2::CreateEffect(SEEffectChain chain, audio::EffectKind kind) {
    return s_engine && chain ? s_engine->addEffect(chain, kind) : 0;
}

void SE2::SetDspParam(SEEffect effect, int32_t index, float value) {
    if (s_engine && effect) {
        s_engine->setEffectParameter(effect, index, value);
    }
}

void SE2::BypassDsp(SEEffect effect, bool bypass) {
    if (s_engine && effect) {
        s_engine->setEffectBypass(effect, bypass);
    }
}

void SE2::EnableDSP(SEEffect effect, bool active) {
    if (s_engine && effect) {
        s_engine->setEffectActive(effect, active);
    }
}

void SE2::DspDestroy(SEEffect effect) {
    if (s_engine && effect) {
        s_engine->removeEffect(effect);
    }
}

SESoundGroup SE2::CreateSoundGroup(const char* name, int32_t maxAudible) {
    static_cast<void>(name);
    return s_engine ? s_engine->createLimit(static_cast<uint32_t>(std::max(maxAudible, 0))) : 0;
}

void SE2::ReleaseSoundGroup(SESoundGroup soundGroup) {
    if (s_engine && soundGroup) {
        s_engine->destroyLimit(soundGroup);
    }
}

void SE2::SetSoundGroupMaxAudibleBehavior(SESoundGroup soundGroup, SE2_MAX_AUDIBLE_BEHAVIOR behavior, float muteFadeSpeed) {
    if (!s_engine || !soundGroup) {
        return;
    }
    switch (behavior) {
        case SE2_MAX_AUDIBLE_MUTE:
            s_engine->setLimitBehavior(soundGroup, audio::LimitBehavior::Mute, muteFadeSpeed);
            break;
        case SE2_MAX_AUDIBLE_STEAL_LOWEST:
            s_engine->setLimitBehavior(soundGroup, audio::LimitBehavior::StealLowest, 0.0f);
            break;
        case SE2_MAX_AUDIBLE_FAIL:
            s_engine->setLimitBehavior(soundGroup, audio::LimitBehavior::Fail, 0.0f);
            break;
    }
}

void SE2::EnableReverb(int32_t enable) {
    s_reverbEnabled = enable != 0;
}

int32_t SE2::IsReverbEnabled() {
    return s_reverbEnabled;
}

void SE2::SetReverb(const audio::ReverbProperties& properties) {
    if (s_initialized) {
        s_engine->setReverb(properties);
    }
}

float SE2::GetChannelGroupVolume(const char* name) {
    if (!s_initialized) {
        return 0.0f;
    }
    if (name) {
        if (const ChannelGroup* group = FindChannelGroup(name, false, false)) {
            return group->muteVolume * group->volume;
        }
    }
    return 1.0f;
}

void SE2::SetChannelGroupVolume(const char* name, float volume) {
    if (s_initialized && volume >= 0.0f && volume <= 1.0f && name) {
        ChannelGroup* group = FindChannelGroup(name, true, true);
        group->volume = volume;
        group->dirty = true;
    }
}

void SE2::MuteChannelGroup(const char* name, bool mute) {
    if (s_initialized && name) {
        if (ChannelGroup* group = FindChannelGroup(name, false, false)) {
            group->muteVolume = mute ? 0.0f : 1.0f;
            group->dirty = true;
        }
    }
}

void SE2::SetMasterVolume(float volume) {
    if (s_initialized && volume >= 0.0f && volume <= 1.0f) {
        s_channelGroups[0].volume = volume;
        s_channelGroups[0].dirty = true;
    }
}

void SE2::MuteAllSound(bool mute) {
    if (s_initialized) {
        s_channelGroups[0].muteVolume = mute ? 0.0f : 1.0f;
        s_channelGroups[0].dirty = true;
    }
}

char* SE2::GetCurrentGameOutputDeviceName() {
    return s_gameOutputDeviceName.data();
}

char* SE2::GetCurrentChatOutputDeviceName() {
    return s_noDeviceName;
}

char* SE2::GetCurrentChatInputDeviceName() {
    return s_noDeviceName;
}

int32_t SE2::GetNumOutputDrivers(int32_t chatSystem) {
    if (chatSystem) {
        return 0;
    }
    RefreshOutputDevices();
    return static_cast<int32_t>(s_outputDevices.size());
}

int32_t SE2::GetNumOutputDrivers_Cached(int32_t chatSystem) {
    return chatSystem ? 0 : static_cast<int32_t>(s_outputDevices.size());
}

bool SE2::GetOutputDriverName(int32_t index, char* name, int32_t nameLength, int32_t chatSystem) {
    return SE2::GetOutputDriverName_Cached(index, name, nameLength, chatSystem);
}

bool SE2::GetOutputDriverName_Cached(int32_t index, char* name, int32_t nameLength, int32_t chatSystem) {
    if (chatSystem || index < 0 || index >= static_cast<int32_t>(s_outputDevices.size()) || !name || nameLength <= 0) {
        return false;
    }
    SStrCopy(name, OutputDeviceLabel(index).c_str(), static_cast<size_t>(nameLength));
    return true;
}

int32_t SE2::GetNumInputDrivers(int32_t chatSystem) {
    static_cast<void>(chatSystem);
    return 0;
}

int32_t SE2::GetNumInputDrivers_Cached(int32_t chatSystem) {
    static_cast<void>(chatSystem);
    return 0;
}

bool SE2::GetInputDriverName(int32_t index, char* name, int32_t nameLength, int32_t chatSystem) {
    static_cast<void>(index);
    static_cast<void>(chatSystem);
    if (name && nameLength > 0) {
        name[0] = '\0';
    }
    return false;
}

bool SE2::GetInputDriverName_Cached(int32_t index, char* name, int32_t nameLength, int32_t chatSystem) {
    return SE2::GetInputDriverName(index, name, nameLength, chatSystem);
}

void SE2::SetDeviceChangeCallback(void (*callback)()) {
    s_deviceChangeCallback = callback;
}

bool SE2::GetListenerPosition(C3Vector* position) {
    if (!s_initialized || !position) {
        return false;
    }
    const audio::Vec3 listener = s_engine->listenerPosition();
    position->x = listener.x;
    position->y = listener.y;
    position->z = listener.z;
    return true;
}

void SE2::SetListenerAttributes(const C3Vector* position, const C3Vector* forward, const C3Vector* up, const C3Vector* velocity) {
    if (s_initialized) {
        s_engine->setListener(ToVec3(*position), ToVec3(*forward), ToVec3(*up), velocity ? ToVec3(*velocity) : audio::Vec3 {});
    }
}

void SE2::ActivateAlternateCaptureCallback() {
}

void SE2::ActivatePrimaryCaptureCallback() {
}

bool SE2::AlternateCaptureCallbackIsActive() {
    return false;
}

void SE2::AttachMonitorDSP(SESound* sound) {
    static_cast<void>(sound);
}

void SE2::CaptureWork() {
}

void SE2::DestroyChatSystem() {
}

void SE2::InitCapture(int32_t* outputDriverIndex, const char* outputDriverName, int32_t* inputDriverIndex, const char* inputDriverName, float sampleRate) {
    static_cast<void>(outputDriverName);
    static_cast<void>(inputDriverName);
    static_cast<void>(sampleRate);
    if (outputDriverIndex) {
        *outputDriverIndex = 0;
    }
    if (inputDriverIndex) {
        *inputDriverIndex = 0;
    }
}

bool SE2::IsCapturing() {
    return false;
}

int32_t SE2::IsChatSoundInitialized() {
    return 0;
}

void SE2::SetAlternateCaptureCallback(SECaptureCallbacks* callbacks) {
    static_cast<void>(callbacks);
}

void SE2::SetPrimaryCaptureCallback(SECaptureCallbacks* callbacks) {
    static_cast<void>(callbacks);
}

void SE2::SetUserMonitorDSPCallback(void (*callback)(float*, uint32_t)) {
    static_cast<void>(callback);
}

void SE2::ShutDownCapture() {
}

void SE2::StartCapture() {
}

void SE2::StopCapture() {
}
