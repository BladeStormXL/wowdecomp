#ifndef ENGINE_SOUND_SOUNDENGINE_H
#define ENGINE_SOUND_SOUNDENGINE_H

// The game's sounds: a handle a sound, named volume groups, fades on the game's clock, the cache of decoded files.
// The mixing itself is in engine/audio. Every function is called from the game's thread.

#include <cstddef>
#include <cstdint>
#include "engine/audio/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CRange.h"

class SESound;
class SESoundInternal;

// A limit on the sounds of one kind heard together; 0 is none.
using SESoundGroup = audio::LimitId;
// A named chain of effects; 0 is none.
using SEEffectChain = audio::BusId;
using SEEffect = audio::EffectId;

enum SECHANNELSTATE {
    SECHANNELSTATE_NONE = 0,
    SECHANNELSTATE_LOADING = 1,
    SECHANNELSTATE_PLAYING = 2,
    SECHANNELSTATE_VIRTUAL = 3,
    SECHANNELSTATE_OTHER = 4,
};

enum SE2_MAX_AUDIBLE_BEHAVIOR : int32_t {
    SE2_MAX_AUDIBLE_MUTE = 0,
    SE2_MAX_AUDIBLE_STEAL_LOWEST = 1,
    SE2_MAX_AUDIBLE_FAIL = 2,
};

// Priorities run from 0 (most important) to 256. UNSET leaves the default; PLAYING is what a sound that does not
// loop gets once it is heard.
enum SE2_PRIORITY : int32_t {
    SE2_PRIORITY_UNSET = -1,
    SE2_PRIORITY_PLAYING = 127,
    SE2_PRIORITY_DEFAULT = 128,
    SE2_PRIORITY_MAX = 256,
};

class SESoundUserData {
    public:
    virtual ~SESoundUserData();
    virtual void Release();
};

struct SEChannelInfo {
    SECHANNELSTATE m_state;
    C3Vector m_position;
    CRange m_distanceRange;
    uint8_t m_is3D;
    uint8_t m_looping;
    uint8_t m_fadingIn;
    uint8_t m_fadingOut;
    SESoundUserData* m_userData;
    float m_fadeVolume;
    float m_distanceSquared;
    float m_volume;
    int32_t m_priority;
    float m_audibility;
    float m_channelFadeVolume;
    uint8_t m_hardware;
    int32_t m_cached;
    float m_panLevel;
};

// Voice chat is not carried by this engine. These two interfaces stay for the code that still names them.
class SECaptureCallbacks {
    public:
    virtual ~SECaptureCallbacks();
    virtual void ProcessData(int16_t* data, uint32_t samples) = 0;
};

class SEStreamCallbacks {
    public:
    virtual ~SEStreamCallbacks();
    virtual bool GetSamples(uint32_t position, uint32_t count, float* buffer) = 0;
    virtual void DiscardSamples(uint32_t position, uint32_t count);
    virtual void Delete();
};

class SESound {
    private:
    friend class SE2;
    friend class SESoundInternal;

    SESoundInternal* m_pMySESound;

    public:
    using FinishedCallback = void (*)(SESound*, void*);
    using EffectChainCallback = void (*)(SESound*, const char*);

    bool HasSound() const { return this->m_pMySESound != nullptr; }
    SESound();
    ~SESound();
    void AttachToObject(uint64_t guid);
    void CompleteNonBlockingLoad();
    int32_t Create2D(const char* pszFilename, int32_t looping, SESoundGroup loadSoundGroup, SESoundGroup soundGroup, bool randomStart, bool streaming, int32_t reverb, int32_t priority, uint32_t decodeBufferSize);
    int32_t Create3D(const char* pszFilename, int32_t looping, SESoundGroup loadSoundGroup, SESoundGroup soundGroup, bool randomStart, bool streaming, int32_t priority, int32_t software, float coneInsideAngle, float coneOutsideAngle, float coneOutsideVolume, const C3Vector* coneOrientation);
    void CreateChatSound(SEStreamCallbacks* callbacks, int32_t chatSystem);
    void Detach();
    void FadeInNow();
    void FadeOutNow();
    uint32_t GetID();
    uint32_t GetPosition();
    SESoundUserData* GetUserData();
    bool Is3D();
    bool IsLooping();
    bool IsPlaying();
    void Play();
    void PlaySoundFromMemory(const char* data, uint32_t length, int32_t chatSystem);
    void Set3DMinMaxDistance(float minDistance, float maxDistance);
    void Set3DPanLevel(float level);
    void Set3DPosition(const C3Vector& position);
    void SetAttachCustomDSPChainCallback(EffectChainCallback fpCallback, const char* pszCustomDSPChainName);
    void SetChannelGroup(const char* name, bool childOfMaster);
    void SetFadeInTime(float seconds);
    void SetFadeOutTime(float seconds);
    void SetFinishedCallback(FinishedCallback callback, void* param);
    void SetFinishedCallback2(FinishedCallback callback, void* param);
    void SetPitch(float pitch);
    void SetPosition(uint32_t position);
    void SetUserData(SESoundUserData* pUserData);
    void SetVolume(float volume);
    void Stop(int32_t immediate, float fadeOutTime);
};

class SE2 {
    public:
    // Effect chains.
    static SEEffectChain CreateChannelGroup(const char* name);
    static void DestroyChannelGroup(SEEffectChain chain);
    static void SetEffectChainVolume(SEEffectChain chain, float volume);
    static int32_t GetChannelGroupNumChannels(SEEffectChain chain);
    static void AddSoundToEffectChain(SESound* sound, SEEffectChain chain);
    // The effect added last is the first the sound goes through.
    static SEEffect CreateEffect(SEEffectChain chain, audio::EffectKind kind);
    static void SetDspParam(SEEffect effect, int32_t index, float value);
    static void BypassDsp(SEEffect effect, bool bypass);
    static void EnableDSP(SEEffect effect, bool active);
    static void DspDestroy(SEEffect effect);

    static SESoundGroup CreateSoundGroup(const char* name, int32_t maxAudible);
    static void ReleaseSoundGroup(SESoundGroup soundGroup);
    static void SetSoundGroupMaxAudibleBehavior(SESoundGroup soundGroup, SE2_MAX_AUDIBLE_BEHAVIOR behavior, float muteFadeSpeed);

    static void EnableReverb(int32_t enable);
    static int32_t IsReverbEnabled();
    static void SetReverb(const audio::ReverbProperties& properties);

    static float GetChannelGroupVolume(const char* name);
    static void SetChannelGroupVolume(const char* name, float volume);
    static void MuteChannelGroup(const char* name, bool mute);
    static void SetMasterVolume(float volume);
    static void MuteAllSound(bool mute);

    static int32_t GetChannelInfo(bool fadingOnly, SEChannelInfo* info, int32_t maxCount, int32_t playing, int32_t isVirtual, int32_t loading, int32_t other, uint32_t* hardwareCount, uint32_t* softwareCount, uint32_t* virtualCount, uint32_t* loadingCount, uint32_t* otherCount);
    static int32_t GetChannelInfo(SEChannelInfo* info, int32_t maxCount, int32_t playing, int32_t isVirtual, int32_t loading, int32_t other, uint32_t* hardwareCount, uint32_t* softwareCount, uint32_t* virtualCount, uint32_t* loadingCount, uint32_t* otherCount);
    static SESound* GetSoundFromID(uint32_t id, int32_t* created);

    static char* GetCurrentChatInputDeviceName();
    static char* GetCurrentChatOutputDeviceName();
    static char* GetCurrentGameOutputDeviceName();
    static bool GetInputDriverName(int32_t index, char* name, int32_t nameLength, int32_t chatSystem);
    static bool GetInputDriverName_Cached(int32_t index, char* name, int32_t nameLength, int32_t chatSystem);
    static int32_t GetNumInputDrivers(int32_t chatSystem);
    static int32_t GetNumInputDrivers_Cached(int32_t chatSystem);
    static int32_t GetNumOutputDrivers(int32_t chatSystem);
    static int32_t GetNumOutputDrivers_Cached(int32_t chatSystem);
    static bool GetOutputDriverName(int32_t index, char* name, int32_t nameLength, int32_t chatSystem);
    static bool GetOutputDriverName_Cached(int32_t index, char* name, int32_t nameLength, int32_t chatSystem);
    static void SetDeviceChangeCallback(void (*callback)());

    static bool GetListenerPosition(C3Vector* position);
    static void SetListenerAttributes(const C3Vector* position, const C3Vector* forward, const C3Vector* up, const C3Vector* velocity);

    static int32_t HeartBeat(const void* data, void* param);
    static int32_t Init(int32_t maxChannels, bool (*positionCallback)(uint64_t, C3Vector*), int32_t enableReverb, int32_t enableSoftwareHRTF, int32_t* numChannels, int32_t* outputDriverIndex, const char* outputDriverName, float (*volumeCallback)(SESoundUserData*), int32_t restart);
    static int32_t IsInitialized();
    static void ShutDown(int32_t restart);
    static void StopAllSounds(int32_t restart);
    static void StopAllSounds(const char* channelGroup, float fadeOutTime);
    static void UnregisterHeartBeat();
    static void LockSoundList();
    static void UnlockSoundList();
    static void Log_Write(const char* format, ...) __attribute__((format(printf, 1, 2)));

    // Voice chat: nothing is captured and no chat sound plays.
    static void ActivateAlternateCaptureCallback();
    static void ActivatePrimaryCaptureCallback();
    static bool AlternateCaptureCallbackIsActive();
    static void AttachMonitorDSP(SESound* sound);
    static void CaptureWork();
    static void DestroyChatSystem();
    static void InitCapture(int32_t* outputDriverIndex, const char* outputDriverName, int32_t* inputDriverIndex, const char* inputDriverName, float sampleRate);
    static bool IsCapturing();
    static int32_t IsChatSoundInitialized();
    static void SetAlternateCaptureCallback(SECaptureCallbacks* callbacks);
    static void SetPrimaryCaptureCallback(SECaptureCallbacks* callbacks);
    static void SetUserMonitorDSPCallback(void (*callback)(float*, uint32_t));
    static void ShutDownCapture();
    static void StartCapture();
    static void StopCapture();
};

#endif
